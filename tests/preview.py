from pathlib import Path
import shutil

root = Path(__file__).resolve().parents[1]
dest = root / "build/abi/Data/SKSE/Plugins"
folder = dest / "AetheriumHub"
folder.mkdir(exist_ok=True, parents=True)
shutil.copytree(root / "release/translations", folder / "translations", dirs_exist_ok=True)
shutil.copyfile(root / "release/options/theme_nordic/SKSE/Plugins/AetheriumHub.ini", dest / "AetheriumHub.ini")
mods = ("CompassHUD CombatTiming FrostWeather LanternLighting WaterShader WorldMap CompassUI "
        "EngineFixes ForestWeather SnowShader ClothPhysics DynamicHUD CombatFocus TravelMap "
        "CameraTools FieldLighting Campfire TravelNotes FieldJournal GearWheel StaminaHUD "
        "SkyWeather FrostEffects CombatCamera").split()
for i, stem in enumerate(mods):
    key = [59, 60, 65, 66, 67, 68][i % 6]
    settings = f"[Display]\nbEnabled = true\niScale = 100\nfOpacity = 0.9\n[Controls]\niToggleKey = {key}\n"
    (dest / (stem + ".ini")).write_text(settings, encoding="utf-8")
print("Standalone preview fixtures ready")

import json
for mod in ("Alpine Compass","Cold Front","Northern Lights"):
    base = root / "build/abi/Data/MCM/Config" / mod
    base.mkdir(exist_ok=True,parents=True)
    (base / "settings.ini").write_text("[Display]\nbVisible = 1\nfScale = 1.0\niAnchor = 1\n")
    controls = [
        dict(type="toggle",id="bVisible:Display",text="Show on screen",valueOptions=dict(sourceType="ModSettingBool")),
        dict(type="slider",id="fScale:Display",text="Interface scale",valueOptions=dict(sourceType="ModSettingFloat",min=0.5,max=2,step=0.1)),
        dict(type="menu",id="iAnchor:Display",text="Alignment",valueOptions=dict(sourceType="ModSettingInt",options=["Left","Center","Right"])),
        dict(type="button",text="Reset position",action=dict(type="CallFunction"))]
    (base / "config.json").write_text(json.dumps(dict(modName=mod,displayName=mod,pages=[dict(pageDisplayName="Display",content=controls)])))
