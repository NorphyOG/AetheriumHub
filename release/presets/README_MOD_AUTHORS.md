# Aetherium Hub — Mod-Author Auto-Configuration Guide

Drop a single `*.aetherium.json` file into:

```text
Data/SKSE/Plugins/AetheriumHub/presets/<your-mod>.aetherium.json
```

When a player launches Skyrim with **Aetherium Hub v3.1+**, your preset is:
1. Automatically discovered on `kDataLoaded`.
2. Evaluated against your `conditions` (`requiresFiles`, `conflictsWithFiles`, `requiresMods`).
3. Applied **once** atomically if `autoApplyOnStartup` is `true` — recorded in `applied_presets.json` so player tweaks are never overwritten later!
4. Full **Before -> After** preview and **1-Click Time-Machine Rollback** are built in automatically.

## Minimal Example (10 Lines)

```json
{
  "id": "my-mod-default-synergy",
  "name": "My Mod - Dynamic Synergy",
  "author": "YourName",
  "priority": 50,
  "autoApplyOnStartup": true,
  "conditions": {
    "requiresFiles": ["SKSE/Plugins/MyMod.dll"],
    "conflictsWithFiles": []
  },
  "settings": [
    { "modId": "ini:MyMod.ini", "section": "General", "key": "bEnabled", "value": true },
    { "modId": "ini:MyMod.ini", "section": "Logging", "key": "bDebugLog", "value": false }
  ]
}
```

## 1-Click Generator (No Hand-Editing!)
Configure your mod in-game inside **Aetherium Hub -> Mod Hub**, then click **`Export Author Preset`** to write a ready-to-ship `.aetherium.json` straight into `SKSE/Plugins/AetheriumHub/presets/`.
