from pathlib import Path
import sys
import struct
import unittest
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/DialogBridge"))
import compose


def run(code, root, messages):
    stack = []
    fields = {"_root": root, "this": root, "skse": {"Log": messages.append}}
    i = 0
    while i < len(code):
        op = code[i]
        i += 1
        if not op:
            break
        if op >= 128:
            n = int.from_bytes(code[i:i+2], "little")
            i += 2
            data = code[i:i+n]
            i += n
        if op == 150:
            stack.append(data[1:-1].decode() if not data[0] else int.from_bytes(data[1:], "little", signed=True))
        elif op == 155:
            length = int.from_bytes(data[-2:], "little")
            stack.append(code[i:i+length])
            i += length
        elif op == 28:
            stack.append(fields.get(stack.pop()))
        elif op == 29:
            value = stack.pop()
            fields[stack.pop()] = value
        elif op == 78:
            key, obj = stack.pop(), stack.pop()
            if key == "length":
                stack.append(len(obj) if obj is not None else 0)
            elif isinstance(obj, list):
                stack.append(obj[int(key)] if obj else None)
            else:
                stack.append(obj.get(key) if isinstance(obj, dict) else None)
        elif op == 67:
            count = stack.pop()
            result = {}
            for _ in range(count):
                value = stack.pop()
                result[stack.pop()] = value
            stack.append(result)
        elif op == 79:
            value, name, obj = stack.pop(), stack.pop(), stack.pop()
            obj[name] = value
        elif op == 58:
            name, obj = stack.pop(), stack.pop()
            del obj[name]
            stack.append(True)
        elif op == 82:
            name, obj, count = stack.pop(), stack.pop(), stack.pop()
            args = [stack.pop() for _ in range(count)]
            stack.append(obj.find(*args) if name == "indexOf" else obj[name](*args))
        elif op == 157:
            if stack.pop():
                i += int.from_bytes(data, "little", signed=True)
        elif op == 18:
            stack.append(not stack.pop())
        elif op == 23:
            stack.pop()
        else:
            right, left = stack.pop(), stack.pop()
            stack.append({17: lambda: bool(left or right), 16: lambda: bool(left and right), 73: lambda: left == right, 33: lambda: str(left)+str(right)}[op]())
    if stack or i != len(code):
        raise AssertionError((i, len(code), stack))


class DialogTests(unittest.TestCase):
    def test_wait_for_buttons_and_emit_once(self):
        for text, count, kind in [("THE FIRST BINDINGS", 1, "bindings"), ("SkyrimNet", 2, "skyrimnet"), ("Arcane Bonds", 3, "arcane"), ("Äther ❄", 1, "standard")]:
            root = {"MessageMenu": {"MessageText": {"text": text}, "MessageButtons": []}}
            messages = []
            run(compose.monitor(), root, messages)
            run(root["onEnterFrame"], root, messages)
            self.assertEqual(messages, [])
            root["MessageMenu"]["MessageButtons"] = list(range(count))
            run(root["onEnterFrame"], root, messages)
            run(root["onEnterFrame"], root, messages)
            run(root["onEnterFrame"], root, messages)
            self.assertEqual(messages, [f"AetheriumHub:dialog:{kind}:{count}"])

    def test_reused_movie(self):
        menu = {"MessageText": {"text": ""}, "MessageButtons": []}
        root = {"MessageMenu": menu}
        messages = []
        run(compose.monitor(), root, messages)
        for text, count in [("SkyrimNet voice", 2), ("Welcome to SkyrimNet", 2), ("Arcane Bonds", 1), ("How will you take the Weave?", 2), ("THE FIRST BINDINGS", 1)]:
            menu["MessageText"]["text"] = text
            run(root["onEnterFrame"], root, messages)
            menu["MessageButtons"] = list(range(count))
            for _ in range(4):
                run(root["onEnterFrame"], root, messages)
        self.assertEqual(messages, ["AetheriumHub:dialog:" + name for name in ["skyrimnet:2", "skyrimnet:2", "arcane:1", "arcane:2", "bindings:1"]])

    def test_optional_notice(self):
        for text, label, name, count, enabled, expected in [
            ("intro", "OK", "Button0", 1, True, 1),
            ("intro", "OK", "Button0", 1, False, 0),
            ("intro", "OK", "Button0", 2, True, 0),
            ("intro", "No", "Button0", 1, True, 0),
            ("intro", "OK", "Button1", 1, True, 0),
            ("intro warning", "OK", "Button0", 1, True, 0),
        ]:
            clicks = []
            btn = {"_name": name, "ButtonText": {"text": label}}
            root = {"MessageMenu": {"MessageText": {"text": text}, "MessageButtons": [btn]*count, "ClickCallback": clicks.append}}
            run(compose.monitor("intro" if enabled else ""), root, [])
            for _ in range(5):
                run(root["onEnterFrame"], root, [])
            self.assertEqual(clicks, [{"target": btn}]*expected)

    def test_preserve_existing_handler(self):
        root = {"onEnterFrame": True}
        run(compose.monitor(), root, [])
        self.assertIs(root["onEnterFrame"], True)

    def test_reject_unknown_input(self):
        for digest in (compose.MENU, compose.BG):
            with self.assertRaises(ValueError):
                compose.build(b"unsupported", digest)

    @unittest.skipUnless(Path("base.swf").is_file() and Path("bg.swf").is_file(), "Local Vel'dun files required")
    def test_local_movies(self):
        for name, digest in [("base.swf", compose.MENU), ("bg.swf", compose.BG)]:
            source = Path(name).read_bytes()
            result = compose.build(source, digest)
            body = zlib.decompress(result[8:])
            self.assertEqual(int.from_bytes(result[4:8], "little"), 8+len(body))
            if digest == compose.MENU:
                self.assertIn(compose.monitor(), body)
                self.assertEqual(body.count(b"buttonPress"), zlib.decompress(source[8:]).count(b"buttonPress"))
                at = body.index(b"MessageMenu\x00\x00", body.index(b"\x26\x02\x01\x00\x0f\x00"))
                x = (int.from_bytes(body[at-5:at], "big") >> 17 & 65535) / 20
                self.assertEqual(x, 1444)
                self.assertGreater((x-640)*1.5-375, 700)
                self.assertLess((x-640)*1.5+375, 1920)


if __name__ == "__main__":
    unittest.main()
