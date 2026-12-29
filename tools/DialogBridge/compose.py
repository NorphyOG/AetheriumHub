import hashlib
import struct
import zlib
from pathlib import Path
import sys

MENU = "cc31848d564d4a530303bd8a731b79f13851baf686055e78d6f16d7fc9ccc27e"
BG = "076a11d87673fd7ceb516de3b1c0b50fd7834ff4c0fc44bd916975742a2b226a"
BACKGROUND = "deardiary_dm/messagebox/messagebox_BG.swf"


def u16(n):
    return struct.pack("<H", n)


def action(op, payload):
    return bytes([op]) + u16(len(payload)) + payload


def push(value):
    if isinstance(value, str):
        return action(150, b"\0" + value.encode() + b"\0")
    return action(150, b"\x07" + struct.pack("<i", value))


def get(path):
    head, *rest = path.split(".")
    return push(head) + b"\x1c" + b"".join(push(key) + b"\x4e" for key in rest)


def call(path, *args):
    obj, method = path.rsplit(".", 1)
    return b"".join(map(push, reversed(args))) + push(len(args)) + get(obj) + push(method) + b"\x52"


def when(cond, body):
    return cond + b"\x12" + action(157, u16(len(body))) + body


def binding_notice(path):
    if path is None:
        return ""
    raw = path.read_bytes()
    if hashlib.sha256(raw).hexdigest() != "23eebad2a917dfba6cd622dc9ed1f935df458b7c9f8add20f6561ec21e17d8a6":
        raise ValueError("Unrecognized Arcane Bonds script")
    line = raw.decode("utf-8-sig").splitlines()[320].strip()
    if not line.startswith('Debug.MessageBox("THE FIRST BINDINGS') or not line.endswith('")'):
        raise ValueError("Missing introduction")
    return line.split('"')[1].replace("\\n", "\n")


def assign(name, value):
    return get("_root") + push(name) + value + b"\x4f"


def acknowledge(text, buttons, notice):
    if not notice:
        return b""
    button = "_root.MessageMenu.MessageButtons.0"
    same = get(text) + push(notice) + b"\x49" + get(text) + push(notice.replace("\n", "\r")) + b"\x49\x11"
    single = get(buttons) + push(1) + b"\x49"
    label = get(button + ".ButtonText.text") + push("OK") + b"\x49"
    target = get(button + "._name") + push("Button0") + b"\x49"
    event = push("target") + get(button) + push(1) + b"\x43"
    respond = event + push(1) + get("_root.MessageMenu") + push("ClickCallback") + b"\x52\x17"
    ready = same + single + b"\x10" + label + b"\x10" + target + b"\x10"
    return when(ready, respond)


def monitor(notice=""):
    text = "_root.MessageMenu.MessageText.text"
    buttons = "_root.MessageMenu.MessageButtons.length"
    marker = "AetheriumHub:dialog:"
    key = "_ahCategory"
    record = assign(key, push(marker + "standard"))
    for phrase, category in [("SkyrimNet", "skyrimnet"), ("Arcane Bonds", "arcane"), ("How will you take the Weave?", "arcane"), ("THE FIRST BINDINGS", "bindings")]:
        record += when(call(text + ".indexOf", phrase) + push(-1) + b"\x49\x12", assign(key, push(marker + category)))
    log = get("_root." + key) + push(":") + b"\x21" + get(buttons) + b"\x21" + push(1) + get("skse") + push("Log") + b"\x52\x17"
    signature = get(text) + push(":") + b"\x21" + get(buttons) + b"\x21"
    fresh = signature + get("_root._ahLast") + b"\x49\x12"
    stable = signature + get("_root._ahCandidate") + b"\x49"
    ready = get(text + ".length") + get(buttons) + b"\x10" + get("skse.Log") + b"\x10"
    save = assign("_ahLast", signature) + record + log + acknowledge(text, buttons, notice)
    observe = when(fresh + stable + b"\x10", save) + assign("_ahCandidate", signature)
    clear = assign("_ahLast", push("")) + assign("_ahCandidate", push(""))
    body = when(ready + b"\x12", clear) + when(ready, observe) + b"\0"
    handler = action(155, b"\0\0\0" + u16(len(body))) + body
    return when(get("_root.onEnterFrame") + b"\x12", assign("onEnterFrame", handler)) + b"\0"


def replace_once(data, before, after):
    if data.count(before) != 1:
        raise ValueError("Unexpected Scaleform content")
    return data.replace(before, after)


def build(raw, expected, notice=''):
    if hashlib.sha256(raw).hexdigest() != expected or expected not in (MENU, BG):
        raise ValueError("Unsupported movie. Keep the original interface.")
    data = zlib.decompress(raw[8:])
    if expected == MENU:
        matrix = bytes.fromhex("20c8003846")
        translated = ((int.from_bytes(matrix, 'big') + (164 * 20 << 17))).to_bytes(5, 'big')
        data = replace_once(data, matrix + b"MessageMenu", translated + b"MessageMenu")
        data = replace_once(data, b'#d3d3d3', b'#e4f3fc')
        data = replace_once(data, bytes.fromhex("a401d3d3d3ff"), bytes.fromhex("a401e4f3fcff"))
        if not data.endswith(b"\x40\0\0\0"):
            raise ValueError("Unexpected frame boundary")
        script = monitor(notice)
        data = data[:-4] + u16(12 << 6 | 63) + struct.pack("<I", len(script)) + script + data[-4:]
    else:
        data = replace_once(data, bytes.fromhex("1d1a17e6"), bytes.fromhex("0a1c2af9"))
    return raw[:4] + struct.pack("<I", len(data) + 8) + zlib.compress(data, 9)


def install(menu, bg, target, script=None):
    assets = [(Path("messagebox.swf"), build(menu.read_bytes(), MENU, binding_notice(script))), (Path(BACKGROUND), build(bg.read_bytes(), BG))]
    target.mkdir(parents=True, exist_ok=False)
    for name, result in assets:
        path = target / name
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("xb") as stream:
            stream.write(result)


if __name__ == "__main__":
    install(*map(Path, sys.argv[1:]))
