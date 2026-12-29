# Aetherium Hub

**Unified C++20 SKSE64 control center for Skyrim SE & AE (`1.5.97 – 1.7.104+`)** — manage every SKSE config (`INI / JSON / TOML / YAML`), **MCM Helper** menu, **Classic SkyUI MCM** script, hotkey conflict, global UI theme, and **3D-Look RaceMenu Studio** preset from one blazing-fast hub.

[![Download on Nexus Mods](https://img.shields.io/badge/Nexus%20Mods-Download%20v3.6.1-da8e35?style=for-the-badge)](https://www.nexusmods.com/skyrimspecialedition/mods/206039)
[![Build & Verify](https://github.com/NorphyOG/AetheriumHub/actions/workflows/ci.yml/badge.svg)](https://github.com/NorphyOG/AetheriumHub/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-5CE1E6?style=for-the-badge)](LICENSE)
[![Event: Skyrim Modathon 2026](https://img.shields.io/badge/Skyrim%20Modathon-2026-D4A24C?style=for-the-badge)](https://www.nexusmods.com/featured/skyrim-modathon)

> **Live release on Nexus Mods:** [`v3.6.1`](https://www.nexusmods.com/skyrimspecialedition/mods/206039) · **Current source branch (`main`):** `v3.7.1` (zero-overlap 3-column RaceMenu Studio, dynamic dashboard banner & live in-game captures — 100% SFW archive `AetheriumHub_v3.7.1.7z`, `517,599 B`, SHA-256 `9001451D3C834BB6A3C5C8244CCD86A0DEBF116F6E4FB18EDFD468DBA15D6964`, ready to update Nexus `206039`).

![Aetherium Hub v3.7.1 Live Dashboard](release/nexus_v371_live_media/01_LIVE_V371_DASHBOARD.png)

![Aetherium Hub v3.7.1 3-Column RaceMenu Studio](release/nexus_v371_live_media/02_LIVE_V371_RACEMENU_3COL.png)

---

## Core Features

- **Unified Config & MCM Hub:** Scans and edits SKSE `INI / JSON / TOML / YAML`, **MCM Helper** configs (with Win32 `FindFirstFileW` USVFS fallback for virtual/BSA-packed `MCM/Settings/*.ini` under MO2), **Classic SkyUI MCM** script discovery, and **`MCM Recorder`** profile autorun toggling.
- **Zero-Friction Autopilot & Hotkey Auto-Resolver:** Detects duplicate keybindings (`F1 / F2 / F7 / F11`, etc.), forgotten debug flags slowing down scripts, and overlapping configs — with Before → After diffs and 1-click fixes.
- **3D-Look RaceMenu Studio:** Studio turntable pedestal, 4 lighting presets (*Rim Gold, Nordic Cool, Warm Key, Dramatic*), clickable body-zone hotspots (*Hair, Eyes, Face, Body, Overlays*), **Preset DNA Blender** for merging two `.jslot` presets, archetype scaling (`+10% / -15%`), 10 hair swatches, and **Floating Overlay Mode** (`1380×820`). `v3.7.1` ships the zero-overlap 3-column wide-viewport layout (`Presets | 3D Stage & Hotspots | Character Customizer`).
- **Global UI Clarity & Density Hook:** Applies *Compact / Balanced / Spacious* spacing and **5 themes** (*Dwemer Aetherium, Nordic Frost, Afterglow Rose-Gold, Obsidian Cyan, Vanilla SMF*) across SKSE Menu Framework windows.
- **Command Palette (`Ctrl+K`) & TimeMachine Undo:** Instant fuzzy search across mods, settings, and actions, plus atomic writes (`temp + MoveFileExW`, **100% TOML-safe** — never injects `;` comments into `MCM/Settings/*.ini`) and up to **30 rollback snapshots**.
- **Full EN / DE Localization:** **`377 / 377`** keys switchable live in-game, or drop `<lang>.json` into `translations/` to add your own language.
- **Drop-In Auto-Config API for Mod Authors:** Ship `*.aetherium.json` presets (see below) so your mod configures itself cleanly on first launch without overwriting later user tweaks.

---

## Verified 5,000-Mod Performance Benchmarks

![Aetherium Hub 5,000-Mod Benchmarks](release/nexus_v370_authentic_media/05_BENCHMARKS_5000_MODS.png)

Measured on `AetheriumHub_Tests.exe` (`v3.7.1` Release x64 `/MT`, `verify-v3.cmd`):

| Benchmark | Result |
| --- | ---: |
| Full Load Order Scan (5,000 mods / 53,200 settings) | **549 ms** |
| 2,500-Mod Stress Scan (26,600 settings) | **267 ms** |
| Profile JSON Export (5,000 mods) | **95 ms** |
| Full Hotkey Conflict Matrix (5,000 mods / 1,400 keys) | **4.45 ms** |
| Multi-Token Global Search (53,200 settings) | **2.90 ms** |
| Command Palette Fuzzy Lookup (`Ctrl+K`) | **0.63 ms** |

- **Footprint:** `0 ESP / ESL` slots · `0 Papyrus` scripts · static MSVC `/MT` (`KERNEL32.dll` only)
- **Exports:** `SKSEPlugin_Load` & `SKSEPlugin_Version` only
- **Build Purity:** `0 errors, 0 warnings` · live-tested on `2,689` entries / `32` MCM Helper / `2,380` Classic MCM in `4.08 s` in Skyrim SE `1.7.104` at `57–60 FPS`, zero overlap!

---

## Requirements & Installation

1. **Skyrim Special Edition / Anniversary Edition** (`1.5.97 – 1.7.104+`, `kNoStructUse + kAddressLibraryPostAE`)
2. **SKSE64**
3. **SKSE Menu Framework** (`3.8+`)

Download the 1-click Vortex / MO2 archive from **[Nexus Mods](https://www.nexusmods.com/skyrimspecialedition/mods/206039)**. Existing `UnifiedUIHub.ini` configurations migrate automatically.

---

## For Mod Authors — `*.aetherium.json` Auto-Config API

Ship a drop-in preset at:

```text
Data/SKSE/Plugins/AetheriumHub/presets/<your-mod>.aetherium.json
```

```json
{
  "id": "my-mod-synergy",
  "name": "My Mod — Balanced Preset",
  "author": "YourName",
  "priority": 50,
  "autoApplyOnStartup": true,
  "conditions": { "requiresFiles": ["SKSE/Plugins/MyMod.dll"] },
  "settings": [
    { "modId": "ini:MyMod.ini", "section": "General", "key": "bEnabled", "value": true }
  ]
}
```

Applied startup presets are recorded in `applied_presets.json` so subsequent player tweaks are never overwritten.

---

## Building From Source (Windows / MSVC x64)

```cmd
call "<path-to-vs>\VC\Auxiliary\Build\vcvars64.bat"
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Run the verification suite and check binary purity:

```cmd
build\Release\AetheriumHub_Tests.exe
dumpbin /EXPORTS build\Release\AetheriumHub.dll
dumpbin /DEPENDENTS build\Release\AetheriumHub.dll
```

Package the Nexus FOMOD `.7z` release:

```powershell
powershell -ExecutionPolicy Bypass -File ".\release\Build_Modathon_Release.ps1"
```

---

## Contributing Translations

Copy `release/translations/en.json` (`377` keys) to `<lang>.json`, translate values (keeping keys intact), and place it in:

```text
Data/SKSE/Plugins/AetheriumHub/translations/<lang>.json
```

---

## Transparency & AI Disclosure

Author **Norphy** used AI-assisted development tools (Antigravity and OpenAI Codex) during parts of the C++20 implementation, UI layout, tests, localization, and documentation, and clearly disclosed this on Nexus Mods (`AI Assisted` / `AI Media`). Every release build, benchmark, and TOML-safety check is verified directly, and all showcase graphics in `release/nexus_v371_live_media/` and `release/nexus_v370_authentic_media/` use real 1:1 captures of the plugin UI.

---

## License

Released under the **[MIT License](LICENSE)**. Third-party headers (`Dear ImGui v1.90.8-docking`, `nlohmann/json`) retain their respective permissive licenses. The SKSE Menu Framework bridge layout references `QTR-Modding/SKSE-Menu-Framework-3` (`a63fb6c8e40cd12e9f835c731db8703f84a5c564`).
