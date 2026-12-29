# Aetherium Hub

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
