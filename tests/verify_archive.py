from pathlib import Path
from configparser import ConfigParser
from itertools import product
import argparse
import ctypes
import hashlib
import json
import subprocess
import tempfile
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
release = root / "release"
seven_zip = Path(r"C:\Program Files\7-Zip\7z.exe")
plugins = "SKSE/Plugins/"
hub = plugins + "AetheriumHub/"
ini = plugins + "AetheriumHub.ini"
language = hub + "language.txt"
hook = hub + "global_hook.txt"
themes = {"afterglow": 0, "obsidian": 1, "nordic": 2, "vanilla": 3, "dwemer": 4}


def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


def manifest(folder):
    return {f.relative_to(folder).as_posix(): digest(f) for f in folder.rglob("*") if f.is_file()}


def mappings(unpacked, regular):
    info = ET.parse(unpacked / "fomod/info.xml")
    if info.findtext("Version") != "3.0.0" or not info.findtext("Author"):
        raise ValueError("Missing or incorrect FOMOD metadata")
    if regular and info.findtext("Author") != "Norphy":
        raise ValueError("FOMOD author does not match the Nexus identity")
    xml = ET.parse(unpacked / "fomod/ModuleConfig.xml")
    required = xml.findall("requiredInstallFiles/folder")
    pairs = [(node.attrib["source"], node.attrib["destination"].replace("\\", "/")) for node in required]
    if sorted(pairs) != [("core", ""), ("translations", hub + "translations")]:
        raise ValueError(f"Unexpected required mappings: {pairs}")
    base = {}
    for source, target in pairs:
        for path in manifest(unpacked / source):
            dest = target + "/" + path if target else path
            if dest in base:
                raise ValueError("Duplicate required destination " + dest)
            base[dest] = source + "/" + path
    expected = {"LICENSE", "LICENSE-ImGui.txt", "README.md", "CHANGELOG.md", plugins + "AetheriumHub.dll",
                hub + "snapshots/.keep", hub + "translations/de.json", hub + "translations/en.json"}
    if regular:
        expected.add("LICENSE-JSON.txt")
    if set(base) != expected:
        raise ValueError(f"Unexpected or missing payload: {set(base) ^ expected}")
    if (unpacked / base[hub + "snapshots/.keep"]).read_bytes().strip():
        raise ValueError("Snapshot placeholder must be empty")
    options = [
        {"theme_" + key: ini for key in themes},
        {"lang_en": language, "lang_de": language},
        {"global_on": hook, "global_off": hook},
    ]
    defaults = ["theme_nordic" if regular else "theme_dwemer", "lang_en", "global_on"]
    groups = xml.findall("installSteps/installStep/optionalFileGroups/group")
    if len(groups) != len(options):
        raise ValueError("Expected three FOMOD selection groups")
    valid_sources = set(base.values()) | {"fomod/info.xml", "fomod/ModuleConfig.xml"}
    selections = []
    for index, group in enumerate(groups):
        if group.get("type") != "SelectExactlyOne":
            raise ValueError(group.attrib)
        choices = {}
        recommended = []
        for item in group.findall("plugins/plugin"):
            nodes = item.findall("files/file")
            if not nodes and index == 0 and item.get("name", "").startswith("Keep existing configuration"):
                key, source = "keep", None
            else:
                if len(nodes) != 1:
                    raise ValueError(item.attrib)
                source = nodes[0].attrib["source"].replace("\\", "/")
                dest = nodes[0].attrib["destination"].replace("\\", "/")
                key = source.split("/")[1]
                if options[index].get(key) != dest or source != f"options/{key}/{dest}":
                    raise ValueError(nodes[0].attrib)
                valid_sources.add(source)
            if key in choices:
                raise ValueError("Duplicate choice " + key)
            choices[key] = source
            kind = item.find("typeDescriptor/type").attrib["name"]
            if kind == "Recommended":
                recommended.append(key)
            elif kind != "Optional":
                raise ValueError(kind)
        expected_choices = set(options[index])
        if regular and index == 0:
            expected_choices.add("keep")
        if set(choices) != expected_choices or recommended != [defaults[index]]:
            raise ValueError(f"Invalid options or defaults for {group.attrib}: {choices}, {recommended}")
        selections.append(choices)
    if len(xml.findall(".//folder")) != 2 or len(xml.findall(".//file")) != 9:
        raise ValueError("Unaccounted FOMOD mapping")
    if set(manifest(unpacked)) != valid_sources:
        raise ValueError(f"Missing or unreferenced archive files: {set(manifest(unpacked)) ^ valid_sources}")
    return base, selections


def verify_installations(unpacked, regular):
    base, selections = mappings(unpacked, regular)
    count = 0
    for theme, lang, global_mode in product(*selections):
        installed = dict(base)
        installed[language] = selections[1][lang]
        installed[hook] = selections[2][global_mode]
        if theme != "keep":
            installed[ini] = selections[0][theme]
        protected = {plugins + "UnifiedUIHub.ini", hub + "snapshots/history.json",
                     plugins + "UnifiedUIHub_Profiles/default_profile.json", plugins + "OtherMod.ini"}
        if theme == "keep":
            protected.add(ini)
        if protected.intersection(installed):
            raise ValueError("Installer would overwrite protected user data")
        if theme != "keep":
            config = ConfigParser(interpolation=None)
            content = (unpacked / installed[ini]).read_text(encoding="utf-8-sig")
            config.read_string(content)
            if config.getint("Theme", "PresetIndex") != themes[theme.removeprefix("theme_")]:
                raise ValueError("Incorrect preset " + theme)
            if not content.startswith("; Aetherium Hub v3.0.0 - Theme, Global Hook & Favorites Configuration") or (
                config.getboolean("Theme", "ApplyGlobally") != (theme != "theme_vanilla")
            ):
                raise ValueError("Cannot recognize installer defaults for " + theme)
            if config.get("General", "Favorites", fallback="") or config.has_option("General", "Language"):
                raise ValueError("Preset contains user data or overrides language")
            if config.getboolean("General", "PreferencesSaved", fallback=False):
                raise ValueError("Preset blocks global marker " + theme)
        for path, value in [(language, lang.removeprefix("lang_")), (hook, "true" if global_mode == "global_on" else "false")]:
            if (unpacked / installed[path]).read_text(encoding="utf-8-sig").strip() != value:
                raise ValueError("Incorrect setting in " + installed[path])
        count += 1
    print("Verified FOMOD mappings and isolated destination sets for", count, "selections")
    return count


parser = argparse.ArgumentParser()
parser.add_argument("--legacy", action="store_true")
parser.add_argument("--check-only", action="store_true")
args = parser.parse_args()
archive = release / "dist" / ("AetheriumHub_v3.0.0_Modathon2026.7z" if args.legacy else "AetheriumHub_v3.0.0.7z")
subprocess.run([seven_zip, "t", archive], check=True)
with tempfile.TemporaryDirectory(dir=root / "build") as directory:
    unpacked = Path(directory)
    subprocess.run([seven_zip, "x", archive, "-o" + directory], check=True)
    files = manifest(unpacked)
    if files != manifest(release / "stage"):
        raise ValueError("Stage and archive differ")
    selections = verify_installations(unpacked, not args.legacy)
    dll = unpacked / "core/SKSE/Plugins/AetheriumHub.dll"
    if digest(dll) != digest(root / "build/Release/AetheriumHub.dll"):
        raise ValueError("DLL hash mismatch")
    plugin = ctypes.WinDLL(str(dll), winmode=0x800)
    version = (ctypes.c_uint32 * 2).in_dll(plugin, "SKSEPlugin_Version")
    name = ctypes.string_at(ctypes.addressof(version) + 8, 256).split(b"\0")[0]
    author = ctypes.string_at(ctypes.addressof(version) + 264, 256).split(b"\0")[0].decode("utf-8")
    if author != ET.parse(unpacked / "fomod/info.xml").findtext("Author"):
        raise ValueError("Installer and SKSE author metadata differ")
    if version[1] != 0x03000000 or name != b"AetheriumHub" or not plugin.SKSEPlugin_Load:
        raise ValueError("Unexpected DLL metadata")
    print("Extracted DLL loaded, version and name verified", name, hex(version[1]))
    ctypes.windll.kernel32.FreeLibrary(ctypes.c_void_p(plugin._handle))
    report = {"archive": archive.name, "bytes": archive.stat().st_size, "sha256": digest(archive), "files": files}
    report["fomod_combinations"] = selections
    if not args.check_only:
        archive.with_suffix(".manifest.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print("Verified", len(files), "files", report["bytes"], report["sha256"])
