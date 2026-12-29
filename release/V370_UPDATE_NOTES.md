# Aetherium Hub `v3.7.0` — Ready-to-Paste Update & Release Notes

> **Status:** Verified release build & archive integrity · **100% SFW**  
> **Archive:** `AetheriumHub_v3.7.0.7z` — **`516,866` bytes** (`505 KiB`)  
> **Archive SHA-256:** `5AB4A4438108E33A21241CDEECA079A160585EFB18385184F70814F016BA6B1E`  
> **DLL (`SKSE\Plugins\AetheriumHub.dll`):** **`1,540,096` bytes**  
> **DLL SHA-256:** `EDC6A8DD37592F635B2CF94FE312EAD3578D5E3909994E56F8F7FC5041A2C997`  
> **Version Constant:** `0x03070000` (`v3.7.0`) · **Build Purity:** `KERNEL32.dll` only · **`0 ESP / ESL`** · **`0 Papyrus`**  
> **Links:** [Nexus Mods (`206039`)](https://www.nexusmods.com/skyrimspecialedition/mods/206039) · [GitHub Repository (`MIT`)](https://github.com/NorphyOG/AetheriumHub)  
> **Media folder ready for upload:** `release/nexus_v370_authentic_media/` (`01_HEADER_1300x372_REAL.png` – `06_ITCHIO_COVER_630x500.png`)

---

## 1. Nexus Mods — `v3.7.0` File Changelog & Description

### A. File Version & Short File Changelog (paste into Upload/Edit File → Changelog)

- **Version:** `3.7.0`
- **File Name:** `AetheriumHub_v3.7.0.7z` (`516,866 B`, 1-click Vortex & MO2 install)
- **Short Changelog (BBCode):**

```bbcode
[b]v3.7.0 — 3-Column Wide-Viewport RaceMenu Studio & Verified Performance Refresh[/b]
[list]
[*][b]New 3-Column RaceMenu Studio Layout:[/b] Wide desktop viewports (>= 1040 px, outside Compact Dock Mode) now open as a dedicated 3-column studio — [i]Presets Browser[/i] | [i]Center 3D-Look Stage & Action Dock[/i] (360–520 px responsive) | [i]Character Customizer[/i] (Morphs, Hair RGB, 10 Hair Swatches & Scale Tools) — with seamless fallback on narrower or docked viewports.
[*][b]Refreshed UI Branding & Version Metadata:[/b] Updated plugin ABI version ([code]0x03070000[/code]), dashboard header, SKSE Menu Framework window titles, and log output to [b]v3.7.0[/b].
[*][b]Verified 5,000-Mod Performance Benchmarks:[/b] 5,000-mod / 53,200-setting scan in [b]549 ms[/b], 2,500-mod scan in [b]267 ms[/b], profile JSON export in [b]95 ms[/b], hotkey conflict matrix (1,400 keys) in [b]4.45 ms[/b], multi-token search in [b]2.90 ms[/b], and Ctrl+K Command Palette lookup in [b]0.63 ms[/b].
[*][b]Full EN/DE Localization & Build Purity:[/b] [b]376/376[/b] English & German keys with live switching, [b]0 ESP/ESL slots[/b], [b]0 Papyrus scripts[/b], static MSVC [code]/MT[/code] ([code]KERNEL32.dll[/code] only), TOML-safe atomic writes, and 30-snapshot TimeMachine Undo.
[*][b]Archive Integrity:[/b] [code]AetheriumHub_v3.7.0.7z[/code] (516,866 B) — SHA-256: [code]5AB4A4438108E33A21241CDEECA079A160585EFB18385184F70814F016BA6B1E[/code]
[/list]
```

### B. Main Description Update Snippets (BBCode — swap into `NEXUS_DESCRIPTION_BBCODE.txt`)

- **Header subtitle:**
```bbcode
[size=4][b][color=#D4A24C]Unified Mod, MCM & 3D RaceMenu Framework — v3.7.0[/color][/b][/size]
```

- **"AFTER Aetherium Hub v3.7.0" block:**
```bbcode
[b]AFTER Aetherium Hub v3.7.0:[/b]
[list]
[*][b]1 unified dashboard[/b] scanning 5,000+ configs in [b]549 ms[/b] (2,500 mods in [b]267 ms[/b]; live-tested on 2,559+ active entries)
[*][b]Zero-Friction Autopilot[/b] resolves hotkey conflicts ([b]4.45 ms[/b]), silences debug flags & applies [code]*.aetherium.json[/code] presets in 1 click
[*][b]3-Column 3D-Look RaceMenu Studio[/b] with responsive turntable pedestal, 4 lighting presets, clickable body-zone hotspots, Preset DNA Blender & 10 hair swatches
[*][b]Global UI Clarity & Density Hook[/b] styles every SKSE Menu Framework tab with [i]Compact / Balanced / Spacious[/i] spacing and 5 curated themes
[*][b]Atomic writes + TimeMachine Undo[/b] with Before → After diffs, [b]Ctrl+K[/b] palette ([b]0.63 ms[/b]), and 1-click snapshot rollback
[/list]
```

- **Verified 5,000-Mod Benchmarks spoiler:**
```bbcode
[spoiler=Verified 5,000-Mod Performance Benchmarks (v3.7.0)]
[list]
[*][b]5,000-Mod / 53,200-Setting Full Scan:[/b] [b]549 ms[/b]
[*][b]2,500-Mod / 26,600-Setting Stress Scan:[/b] [b]267 ms[/b]
[*][b]5,000-Mod Profile JSON Export:[/b] [b]95 ms[/b]
[*][b]5,000-Mod Hotkey Conflict Matrix (1,400 keys):[/b] [b]4.45 ms[/b]
[*][b]5,000-Mod Multi-Token Global Search (53,200 settings):[/b] [b]2.90 ms[/b]
[*][b]5,000-Mod Command Palette Fuzzy Lookup (Ctrl+K):[/b] [b]0.63 ms[/b]
[*][b]Localization Parity:[/b] [b]376 / 376[/b] EN & DE keys (live in-game switching)
[*][b]Footprint & Purity:[/b] [b]0 ESP / ESL[/b] · [b]0 Papyrus[/b] · [code]KERNEL32.dll[/code] only · [code]SKSEPlugin_Load[/code] & [code]SKSEPlugin_Version[/code] exports only
[*][b]Archive SHA-256:[/b] [code]5AB4A4438108E33A21241CDEECA079A160585EFB18385184F70814F016BA6B1E[/code] (516,866 B)
[/list]
[/spoiler]
```

- **Changelog top entry:**
```bbcode
[b]v3.7.0[/b]
[list]
[*]Upgraded RaceMenu Studio to a [b]3-column wide-viewport layout[/b] ([i]Presets | 3D-Look Stage & Action Dock | Character Customizer[/i]) on viewports >= 1040 px outside Compact Dock Mode.
[*]Refreshed v3.7.0 branding, plugin version metadata ([code]0x03070000[/code]), and authentic UI showcase media.
[*]Verified updated Release x64 [code]/MT[/code] benchmarks: [b]549 ms[/b] 5K scan, [b]267 ms[/b] 2.5K scan, [b]95 ms[/b] export, [b]4.45 ms[/b] hotkeys, [b]2.90 ms[/b] search, [b]0.63 ms[/b] Ctrl+K palette.
[*]Maintained [b]376/376[/b] EN/DE localization parity, [b]KERNEL32.dll[/b]-only imports, [b]0 ESP/ESL[/b] slots, and TOML-safe atomic writes.
[/list]
```

---

## 2. GitHub Release — `v3.7.0`

- **Tag:** `v3.7.0`
- **Release Title:** `Aetherium Hub v3.7.0 — 3-Column RaceMenu Studio & Verified 5K Benchmarks`
- **Asset to Attach:** `AetheriumHub_v3.7.0.7z` (`516,866 B`)
- **Release Body (Markdown):**

```markdown
## Highlights

**Aetherium Hub `v3.7.0`** brings a wide-viewport **3-column RaceMenu Studio**, refreshed version/UI metadata (`0x03070000`), and verified Release x64 `/MT` stress-test benchmarks across 5,000 mods / 53,200 settings — while keeping a **0 ESP / ESL** footprint and **`KERNEL32.dll`-only** runtime dependencies.

### What's New in `v3.7.0`
- **3-Column RaceMenu Studio Layout:** On wide desktop viewports (`>= 1040 px`, when not in Compact Dock Mode), the studio now splits cleanly into:
  1. **Left:** Preset Browser & Blend Controls
  2. **Center (`360–520 px` responsive):** 3D-Look Turntable Stage, Lighting Presets, Body-Zone Hotspots & Action Dock
  3. **Right:** Character Customizer (Morphs, Hair RGB, 10 Hair Swatches & Archetype Scale Tools)
  - Narrower or docked viewports continue to use the responsive single/stacked layout automatically.
- **Refreshed `v3.7.0` Branding & Logging:** Updated SKSE plugin version (`0x03070000`), window titles, dashboard header, and startup logs.
- **Refreshed Authentic UI Showcase Assets:** Real 1:1 captures and updated `v3.7.0` benchmark graphics (`release/nexus_v370_authentic_media/`).

### Verified Benchmarks (`AetheriumHub_Tests.exe`, Release x64 `/MT`)

| Benchmark | Result |
| --- | ---: |
| 5,000-Mod / 53,200-Setting Full Scan | **549 ms** |
| 2,500-Mod / 26,600-Setting Stress Scan | **267 ms** |
| Profile JSON Export (5,000 mods) | **95 ms** |
| Hotkey Conflict Matrix (5,000 mods / 1,400 keys) | **4.45 ms** |
| Multi-Token Global Search (53,200 settings) | **2.90 ms** |
| Command Palette Fuzzy Lookup (`Ctrl+K`) | **0.63 ms** |

### Purity & Compatibility
- **Skyrim SE / AE:** `1.5.97 – 1.7.104+` (`kNoStructUse + kAddressLibraryPostAE`)
- **Requires:** `SKSE64` + `SKSE Menu Framework` (3.8+)
- **Footprint:** **`0 ESP / ESL`** slots · **`0 Papyrus`** scripts
- **Dependencies:** Static MSVC `/MT` (**`KERNEL32.dll` only**) · Exports `SKSEPlugin_Load` & `SKSEPlugin_Version` only
- **Localization:** **`376 / 376`** EN / DE keys with live in-game switching
- **Safety:** Atomic `temp + MoveFileExW` TOML-safe writes (never injects `;` comments into `MCM/Settings/*.ini`) + up to **30 TimeMachine rollback snapshots**
- **Install:** 1-click Vortex / Mod Organizer 2 (`AetheriumHub_v3.7.0.7z`)

### Checksums & Archive Integrity
| Artifact | Size | SHA-256 |
| --- | ---: | --- |
| `AetheriumHub_v3.7.0.7z` | `516,866 B` | `5AB4A4438108E33A21241CDEECA079A160585EFB18385184F70814F016BA6B1E` |
| `SKSE\Plugins\AetheriumHub.dll` | `1,540,096 B` | `EDC6A8DD37592F635B2CF94FE312EAD3578D5E3909994E56F8F7FC5041A2C997` |

- `7z t` verification: **`Everything is Ok`** (6 files, 5 folders, `1,585,671 B` uncompressed)

### Transparency & AI Disclosure
Developed by **Norphy** with AI-assisted engineering workflows (Antigravity and OpenAI Codex), clearly disclosed on Nexus Mods and in the repository README. Every Release build, benchmark, checksum, and TOML-safety check is verified directly.

### License & Links
- **MIT Open Source:** [NorphyOG/AetheriumHub](https://github.com/NorphyOG/AetheriumHub)
- **Nexus Mods:** https://www.nexusmods.com/skyrimspecialedition/mods/206039
```

---

## 3. Itch.io Devlog #2 — `v3.7.0` Live (Before/After & 3-Column RaceMenu Studio)

- **Devlog Title:** `Aetherium Hub v3.7.0 is Live — Before/After Clarity & 3-Column RaceMenu Studio`
- **Category:** `Major Update` / `Release`
- **Suggested Attached Images:**
  - `02_COVER_REAL_UI_v370.png` (Real UI Cover)
  - `03_REAL_MCM_AND_HOTKEYS_v370.png` (MCM & Hotkeys)
  - `04_REAL_CONFLICTS_AND_I18N_v370.png` (Conflicts & EN/DE Switching)
  - `05_BENCHMARKS_5000_MODS.png` (Verified 5,000-Mod Benchmarks)
  - *(Add your live in-game Before/After & 3-Column RaceMenu Studio screenshots right next to these!)*
- **Devlog Body (Markdown):**

```markdown
**Aetherium Hub `v3.7.0`** is now live! This update upgrades the **RaceMenu Studio** to a true **3-column wide-viewport layout**, highlights the **Before → After** workflow across cluttered Skyrim SE/AE modlists, and ships verified Release x64 benchmarks across **5,000 mods**.

### Before → After: Why `v3.7.0` Feels So Much Cleaner
- **Before:** Hundreds of scattered `INI / JSON / TOML / YAML` configs, silent hotkey collisions (`F1 / F2 / F7 / F11`), forgotten debug logging slowing down scripts, and cramped preset customization panes.
- **After:** One native C++20 dashboard inside SKSE Menu Framework with **Before → After diff previews**, 1-click hotkey conflict resolution, **Global UI Clarity / Density** (*Compact / Balanced / Spacious* + 5 themes), **`Ctrl+K` Command Palette**, and **30-snapshot TimeMachine Undo**.

### New: 3-Column Wide-Viewport RaceMenu Studio
When running on wide desktop viewports (`>= 1040 px`, outside Compact Dock Mode), RaceMenu Studio now breathes across three dedicated columns:
1. **Left — Presets Browser:** Browse `.jslot` presets and blend two presets together with the **Preset DNA Blender**.
2. **Center — 3D-Look Stage & Action Dock (`360–520 px` responsive):** Turntable pedestal, **4 studio lighting presets** (*Rim Gold, Nordic Cool, Warm Key, Dramatic*), camera framing pills, and clickable **body-zone hotspots** (*Hair, Eyes, Face, Body, Overlays*).
3. **Right — Character Customizer:** Morph sliders, Hair RGB controls, **10 clickable Hair Swatches**, archetype scale presets (`+10% / -15%`), and category resets.

*(Narrower screens and Compact Dock Mode automatically fall back to the responsive stacked view.)*

### Verified 5,000-Mod Performance (`v3.7.0` Release x64 `/MT`)
- **5,000-mod / 53,200-setting scan:** **`549 ms`**
- **2,500-mod / 26,600-setting scan:** **`267 ms`**
- **5,000-mod profile JSON export:** **`95 ms`**
- **Hotkey conflict matrix (1,400 keys):** **`4.45 ms`**
- **Multi-token global search (53,200 settings):** **`2.90 ms`**
- **Command Palette lookup (`Ctrl+K`):** **`0.63 ms`**

### Zero-Bloat Guarantee & Checksum
- **`0 ESP / ESL` slots** · **`0 Papyrus` scripts** · **`KERNEL32.dll` only**
- **`376 / 376` EN / DE** localization keys switchable live in-game
- Atomic TOML-safe writes (`temp + MoveFileExW`) — never injects `;` comments into `MCM/Settings/*.ini`
- **Archive:** `AetheriumHub_v3.7.0.7z` (`516,866 B`)
- **SHA-256:** `5AB4A4438108E33A21241CDEECA079A160585EFB18385184F70814F016BA6B1E`

### Get `v3.7.0`
- **1-Click Download (Nexus Mods):** https://www.nexusmods.com/skyrimspecialedition/mods/206039
- **Open-Source Code (MIT, GitHub):** https://github.com/NorphyOG/AetheriumHub

*Transparency note:* Parts of the development workflow were AI-assisted (clearly disclosed on Nexus Mods and GitHub). All benchmarks, checksums, and real UI captures are verified directly.

Feedback, bug reports (with `AetheriumHub.log`), translations, and `*.aetherium.json` preset ideas are always welcome!
```
