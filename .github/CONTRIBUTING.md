# Contributing to Aetherium Hub

Thank you for contributing to **Aetherium Hub** (MIT License)!

## Building From Source (Windows / MSVC x64)

Aetherium Hub compiles as a self-contained C++20 SKSE64 plugin using the static MSVC runtime (`/MT`) so it only depends on `KERNEL32.dll`.

```cmd
call "<path-to-vs>\VC\Auxiliary\Build\vcvars64.bat"
cmake -B build -A x64
cmake --build build --config Release
```

## Running Tests & Verifying Binary Purity

Always run the test suite and verify exports/dependencies before opening a pull request:

```cmd
.\build\Release\AetheriumHub_Tests.exe
dumpbin /EXPORTS build\Release\AetheriumHub.dll
dumpbin /DEPENDENTS build\Release\AetheriumHub.dll
```

Expected:
- All tests pass (`0 failures`), `0 errors, 0 warnings`
- Exports: `SKSEPlugin_Load` and `SKSEPlugin_Version` only
- Runtime DLL dependencies: `KERNEL32.dll` only

## Contributing Translations

1. Copy `release/translations/en.json` (`376` keys) to `release/translations/<lang>.json`.
2. Translate the values while keeping every key name unchanged.
3. Verify locally by placing `<lang>.json` in `Data/SKSE/Plugins/AetheriumHub/translations/` and switching languages in-game.
4. Open a pull request or attach it via a **Feature / Preset / Translation Request** issue.

## Authoring `*.aetherium.json` Mod Presets

See [release/presets/README_MOD_AUTHORS.md](../release/presets/README_MOD_AUTHORS.md) for the minimal 10-line drop-in auto-config schema.

## Style & Safety Guidelines

- Keep INI/TOML writes **TOML-safe** (never inject `;` comments into `MCM/Settings/*.ini`).
- Use atomic writes (`AtomicWrite`) for any configuration mutation.
- Keep commits, issues, and preset examples **100% SFW**.
