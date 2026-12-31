# Aetherium Hub

## [3.10.0] - 2026-12-31

- Added a permanent **`EnableRaceMenuHook`** on/off toggle in `AetheriumHub.ini` (`[General]`) and the `F1 → Theme & Hook` settings panel, allowing players to completely disable the automatic `showracemenu` Next-Gen Character Editor hook at any time (community request from Nexus).
- Added a privacy-first **opt-in anonymized error reporter** (`src/ErrorReporter.h`, `src/ErrorReporter.cpp`, **OFF by default**): strips all usernames and personal file paths (`<USER>`, `<PATH>`), always writes an inspectable `last_error_report.json`, provides a pre-filled GitHub Issue URL builder, and optionally sends JSON to a configured HTTPS endpoint via dynamically loaded `winhttp.dll` (zero static network imports — `KERNEL32.dll` only).
- Added 6 new DE/EN localization keys (`412 / 412` parity) and unit tests for `EnableRaceMenuHook`, HTTPS endpoint validation, PII stripping, and local-only report export.
- Bumped plugin version to `v3.10.0` (`0x030A0000`).

## [3.9.0] - 2026-12-30

- Added a pure-C++ Address Library Format 2 (`1.6.x`) and Format 5 (`1.7.104.0+`) detector (`src/RaceMenuHook.h`, `src/RaceMenuHook.cpp`) that queries `RE::UI::IsMenuOpen("RaceSex Menu")` with zero external DLL dependencies (`KERNEL32.dll` only).
- Moved the Next-Gen Character Editor out of the `F1` (`Mod Config Hub`) sidebar and wired it to open automatically whenever native `showracemenu` (`RaceSex Menu`) opens — docked on the left with 4 tabs (`Presets`, `Morphs & Hair`, `HeadParts`, `Setup`), leaving Skyrim's live 3D character unobstructed in the center, plus a compact summary card on the right and a `Classic UI` toggle.
- Added 8 new DE/EN localization keys (`406 / 406` parity) and Address Library v2/v5 unit tests in `tests/test_racemenu.cpp`.
- Bumped plugin version to `v3.9.0` (`0x03090000`).

## [3.8.0] - 2026-12-30

- Replaced static RaceMenu roadmap text with live preset library telemetry (`Presets | SMP | UBE/3BA`) and added `ClassifyHeadParts` inspector (`Hair`, `Head`, `Eyes`, `Brows`, `Mouth`, `Other` + `SMP` badge).
- Expanded `AnalyzeRaceMenuSetup` and `ApplyNextGenRaceMenuPreset` to inspect and repair all 4 `NOGGIN.ini` head-visibility keys (`bEnabled`, `bRestoreOnLoad`, `bKeepHeadHiddenInMenus`, `bLockTweenMenuCamera` → `0`, preserving `bFaceGuard=1`).
- Added `Save As / Copy` preset creation and fixed `Revert` snapshot initialization (`398 / 398` DE/EN localization keys).
- Bumped plugin version to `v3.8.0` (`0x03080000`).

## [3.7.3] - 2026-12-30

- Expanded the Hotkey Auto-Resolve safe fallback pool from 48 to 64 DXScanCodes by appending `F13`–`F15` (`100`–`102`), `NumLock` (`69`), `RAlt` (`184`), `RCtrl` (`157`), `CapsLock` (`58`), `Backspace` (`14`), `Mouse3`–`Mouse8` (`258`–`263`), `0` (`11`), and `9` (`10`) — keeping the original 48 keys in the exact same priority order — enabling full conflict resolution across 2,600+ mod lists.
- Expanded `TestHotkeyAutoResolver` in `tests/domain.cpp` to stress-test 70 conflicting bindings across all 64 labeled safe keys.
- Bumped plugin version to `v3.7.3` (`0x03070030`).

## [3.7.2] - 2026-12-30

- Hardened the Hotkey Scanner against false positives by rejecting `HotkeyEnabled`, `ComboKey`, `iGamepadWheelBinding`, `iModifierKey`, Bethesda `b*` boolean-prefixed keys, and non-key numeric/UI parameters.
- Expanded the Safe Auto-Resolve key pool from 24 to 48 DXScanCodes for larger load orders with many simultaneous hotkey conflicts.
- Added 11 new `DecodeDXScanCode` labels (`-`, `=`, `[`, `]`, `;`, `'`, `\`, `,`, `.`, `/`, and `Pause`) so every key in the expanded pool displays a clear human-readable name.
- Expanded unit tests in `tests/domain.cpp` to verify the 48-key pool uniqueness/labeling and false-positive rejection rules.
- Bumped plugin version to `v3.7.2` (`0x03070020`).

## 3.0.0 reviewed candidate

- Added the Dwemer Aetherium preset, English and German dictionaries, command palette, conflict preview, key capture and snapshot history.
- Corrected SKSE messaging registration, the SMF 3.8 docking layout and overlay visibility. Style access requires an active compatible context.
- Added checks for stale files, ambiguous keys, interrupted writes, invalid profiles and partial batch failures.
- Replaced machine-specific live scans in the test suite with generated repository fixtures.

## 2.3.0

The previous UnifiedUIHub release supplied the scanner, configuration browser, theme presets, hotkey index and profiles.
