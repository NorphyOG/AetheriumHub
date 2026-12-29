#include "AutoConfigurator.h"
#include "AtomicWrite.h"
#include "ConfigScanner.h"
#include "ModCategorizer.h"
#include "TimeMachine.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
	void Require(bool a_ok, const char* a_msg)
	{
		if (!a_ok) {
			throw std::runtime_error(a_msg);
		}
	}
}  // namespace

void TestAutoConfigurator()
{
	namespace fs = std::filesystem;
	const fs::path root = fs::current_path() / "build" /
	                      ("autoconfig-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	std::error_code ec;
	fs::remove_all(root, ec);

	const fs::path dataDir = root / "Data";
	const fs::path presetDir = dataDir / "SKSE" / "Plugins" / "AetheriumHub" / "presets";
	const fs::path appliedPath = dataDir / "SKSE" / "Plugins" / "AetheriumHub" / "applied_presets.json";
	const fs::path snapDir = dataDir / "SKSE" / "Plugins" / "AetheriumHub" / "snapshots";
	const fs::path iniDir = dataDir / "SKSE" / "Plugins";
	fs::create_directories(presetDir, ec);
	fs::create_directories(snapDir, ec);
	hub::SetSnapshotDirectory(snapDir);

	// 1. Write 2 synthetic SKSE INI mods with debug logs ON and colliding F7 hotkeys
	const fs::path iniA = iniDir / "AlphaMod.ini";
	const fs::path iniB = iniDir / "BetaMod.ini";
	Require(hub::WriteFileAtomic(iniA,
		"[General]\n"
		"bEnabled = false\n"
		"bDebugLog = true\n"
		"iToggleKey = 65\n"), "Write AlphaMod.ini");
	Require(hub::WriteFileAtomic(iniB,
		"[General]\n"
		"bVerbose = 1\n"
		"iMenuKey = 65\n"), "Write BetaMod.ini");

	// Write marker file required by matching preset
	Require(hub::WriteFileAtomic(iniDir / "3DCumFX.dll", "stub"), "Write 3DCumFX marker");

	// Matching preset (should activate)
	Require(hub::WriteFileAtomic(presetDir / "match.aetherium.json",
		R"({
  "id": "alpha-synergy",
  "name": "Alpha Synergy",
  "author": "Norphy",
  "priority": 50,
  "autoApplyOnStartup": true,
  "conditions": {
    "requiresFiles": ["SKSE/Plugins/3DCumFX.dll"],
    "conflictsWithFiles": ["SKSE/Plugins/ConflictMod.dll"]
  },
  "settings": [
    { "modId": "ini:AlphaMod.ini", "section": "General", "key": "bEnabled", "value": true }
  ]
})"), "Write matching preset");

	// Non-matching preset (conflictsWithFiles exists)
	Require(hub::WriteFileAtomic(presetDir / "skip.aetherium.json",
		R"({
  "id": "skip-conflict",
  "name": "Should Skip",
  "priority": 100,
  "autoApplyOnStartup": true,
  "conditions": {
    "conflictsWithFiles": ["SKSE/Plugins/3DCumFX.dll"]
  },
  "settings": [
    { "modId": "ini:AlphaMod.ini", "section": "General", "key": "bEnabled", "value": false }
  ]
})"), "Write conflicting preset");

	auto mods = hub::ScanAllMods(dataDir, {});
	Require(mods.size() >= 2, "Scanned at least 2 synthetic INI mods");

	// 2. Discover presets and verify condition filtering + priority sorting
	auto presets = hub::DiscoverAuthorPresets(dataDir, mods, appliedPath);
	Require(presets.size() == 2, "Discovered 2 author presets");
	Require(presets[0].id == "skip-conflict" && !presets[0].conditionsMet, "Conflicting preset skipped");
	Require(presets[1].id == "alpha-synergy" && presets[1].conditionsMet && !presets[1].alreadyApplied, "Matching preset ready");

	// 3. ApplyStartupAuthorPresets idempotency test
	std::string err;
	const std::size_t firstApplied = hub::ApplyStartupAuthorPresets(dataDir, mods, appliedPath, err);
	Require(firstApplied == 1 && err.empty(), "First startup run applies 1 preset");
	const std::size_t secondApplied = hub::ApplyStartupAuthorPresets(dataDir, mods, appliedPath, err);
	Require(secondApplied == 0 && err.empty(), "Second startup run is idempotent (0 applied)");

	// Reset AlphaMod bEnabled to false in-memory to verify BuildAutoConfigPlan detects preset + debug + hotkey
	for (auto& m : mods) {
		if (m.id == "ini:AlphaMod.ini") {
			for (auto& sec : m.sections) {
				for (auto& it : sec.items) {
					if (it.key == "bEnabled" || it.key == "General:bEnabled") {
						it.boolVal = false;
						it.origBoolVal = false;
					}
				}
			}
		}
	}

	std::vector<hub::ModDomain> domains(mods.size(), hub::ModDomain::Other);
	const auto hkIdx = hub::BuildHotkeyIndex(mods, domains);
	Require(hkIdx.conflictKeyCount == 1, "Detected 1 colliding hotkey (F7)");

	presets = hub::DiscoverAuthorPresets(dataDir, mods, appliedPath);
	hub::AutoConfigOptions opts;
	opts.applyAuthorPresets = true;
	opts.silenceDebugLogs = true;
	opts.resolveHotkeyConflicts = true;
	const auto plan = hub::BuildAutoConfigPlan(mods, hkIdx, presets, opts);
	Require(plan.size() == 4, "Plan includes 1 preset + 2 debug logs + 1 hotkey conflict");

	Require(hub::ApplyAutoConfigPlan(mods, plan, err) && err.empty(), "ApplyAutoConfigPlan succeeds");
	const auto postHk = hub::BuildHotkeyIndex(mods, domains);
	Require(postHk.conflictKeyCount == 0, "Zero hotkey conflicts after auto-configure");

	// Verify Time-Machine snapshot recorded and rollback works
	const auto hist = hub::SnapshotHistory();
	Require(!hist.empty(), "Auto-configure recorded a Time-Machine snapshot");
	Require(hub::RollbackSnapshot(hist.front(), mods), "Time-Machine rollback succeeds");

	// 4. ExportModAuthorPreset round-trip reload
	const fs::path exported = presetDir / "exported_alpha.aetherium.json";
	Require(hub::ExportModAuthorPreset(mods.front(), exported, err) && err.empty(), "ExportModAuthorPreset succeeds");
	const auto reloaded = hub::DiscoverAuthorPresets(dataDir, mods, appliedPath);
	Require(reloaded.size() == 3, "Exported preset reloads cleanly via DiscoverAuthorPresets");

	// 5. System Overlap & Synergy Arbiter (v3.2.0)
	Require(hub::WriteFileAtomic(iniDir / "OCum.dll", "stub"), "Write OCum marker");
	Require(hub::WriteFileAtomic(iniDir / "OImmersiveCamera.dll", "stub"), "Write OCam marker");
	Require(hub::WriteFileAtomic(iniDir / "SLImmersiveCamera.dll", "stub"), "Write SLCam marker");
	const auto overlaps = hub::DetectSystemOverlaps(dataDir, mods);
	Require(overlaps.size() >= 2, "Detected at least 2 multi-mod overlap categories (Fluid + Camera)");
	bool sawFluid = false;
	bool sawCamera = false;
	for (const auto& ov : overlaps) {
		if (ov.category == "Fluid & Cum Visuals") {
			sawFluid = true;
			Require(!ov.harmonized, "OCum + 3DCumFX unharmonized when OCum decals still active");
		}
		if (ov.category == "Camera & POV") {
			sawCamera = true;
		}
	}
	Require(sawFluid && sawCamera, "Overlap arbiter reports both Fluid and Camera categories");

	// 6. Zero-Friction Autopilot (v3.3.0) — built-in OCum+3DCumFX synergy + idempotency
	const fs::path ocumIni = iniDir / "OCum.ini";
	Require(hub::WriteFileAtomic(ocumIni,
		"[MainSettings]\n"
		"bdisableCumshot = 0\n"
		"bdisableCumDecal = 0\n"
		"bdisableCumMeshes = 0\n"
		"benableVagAnOverlays = 1\n"
		"icheckCumKey = 157\n"), "Write OCum.ini");
	auto apMods = hub::ScanAllMods(dataDir, {});
	std::vector<hub::ModDomain> apDomains(apMods.size(), hub::ModDomain::Other);
	const auto apHk = hub::BuildHotkeyIndex(apMods, apDomains);
	const auto ap1 = hub::RunFullAutopilot(dataDir, apMods, apHk, appliedPath);
	Require(ap1.ok && ap1.changesApplied >= 5 && ap1.synergiesHarmonized >= 5, "Autopilot harmonizes OCum + 3DCumFX without external preset");
	const auto apHk2 = hub::BuildHotkeyIndex(apMods, apDomains);
	const auto ap2 = hub::RunFullAutopilot(dataDir, apMods, apHk2, appliedPath);
	Require(ap2.ok && ap2.changesApplied == 0, "Autopilot is idempotent on second run");

	// 7. AE 1.7+ safety check (v3.3.2): flag Legacy/SeamlessSaving.dll
	const fs::path legacyDir = dataDir / "SKSE" / "Plugins" / "Legacy";
	fs::create_directories(legacyDir, ec);
	Require(hub::WriteFileAtomic(legacyDir / "SeamlessSaving.dll", "stub"), "Write legacy SeamlessSaving.dll fixture");
	const auto safeOverlaps = hub::DetectSystemOverlaps(dataDir, apMods);
	bool sawSaveRisk = false;
	for (const auto& ov : safeOverlaps) {
		if (ov.category == "Save & Stability" && !ov.harmonized) {
			sawSaveRisk = true;
		}
	}
	Require(sawSaveRisk, "Overlap detector flags Legacy/SeamlessSaving.dll save-thread CTD risk");

	// 8. MCM Helper Settings fallback + enableMcmDefaults + safety skip (v3.5.0)
	const fs::path mcmSetDir = dataDir / "MCM" / "Settings";
	fs::create_directories(mcmSetDir, ec);
	Require(hub::WriteFileAtomic(mcmSetDir / "DynamicTestMod.ini",
		"[Maintenance]\n"
		"bEnabled = 0\n"
		"bVerbose = 0\n"), "Write DynamicTestMod.ini");
	Require(hub::WriteFileAtomic(mcmSetDir / "SkyrimStreamerMode.ini",
		"[Link]\n"
		"bOverlayEnabled = 0\n"
		"[General]\n"
		"bEnabled = 0\n"), "Write SkyrimStreamerMode.ini");
	auto mcmMods = hub::ScanAllMods(dataDir, {});
	bool sawDyn = false;
	bool sawStreamer = false;
	for (const auto& m : mcmMods) {
		if (m.source == hub::ModSourceType::McmHelper && m.id == "mcm:DynamicTestMod") sawDyn = true;
		if (m.source == hub::ModSourceType::McmHelper && m.id == "mcm:SkyrimStreamerMode") sawStreamer = true;
	}
	Require(sawDyn && sawStreamer, "ScanMcmHelperMods picks up MCM/Settings/*.ini fallback entries");
	hub::AutoConfigOptions mcmOpts{};
	mcmOpts.applyAuthorPresets = false;
	mcmOpts.silenceDebugLogs = false;
	mcmOpts.resolveHotkeyConflicts = false;
	mcmOpts.harmonizeOverlaps = false;
	mcmOpts.enableMcmDefaults = true;
	hub::HotkeyIndex emptyHk2;
	const auto mcmPlan = hub::BuildAutoConfigPlan(mcmMods, emptyHk2, {}, mcmOpts, dataDir);
	bool flippedDyn = false;
	bool touchedStreamer = false;
	for (const auto& ch : mcmPlan) {
		if (ch.modName == "DynamicTestMod" && (ch.afterStr == "true" || ch.afterStr == "1")) flippedDyn = true;
		if (ch.modName == "SkyrimStreamerMode") touchedStreamer = true;
	}
	Require(flippedDyn && !touchedStreamer, "enableMcmDefaults enables normal MCM Helper mods while skipping streamer/overlay mods");

	// 9. MCM Recorder discovery & autorun toggle (v3.5.0)
	const fs::path recDir = dataDir / "McmRecorder";
	const fs::path recStepDir = recDir / "AetheriumMasterSetup";
	fs::create_directories(recStepDir, ec);
	Require(hub::WriteFileAtomic(recDir / "AetheriumMasterSetup.json",
		R"({"name":"AetheriumMasterSetup","version":"1.0.0","author":"Norphy","autorun":"false"})"), "Write recorder meta");
	Require(hub::WriteFileAtomic(recStepDir / "0001_Test.json", "[]"), "Write recorder step 1");
	const auto recs = hub::DiscoverMcmRecordings(dataDir);
	Require(recs.size() == 1 && recs[0].name == "AetheriumMasterSetup" && recs[0].stepCount == 1 && !recs[0].autorun,
		"DiscoverMcmRecordings reads metadata and step count");
	Require(hub::SetMcmRecordingAutorun(recs[0].metaPath, true, err) && err.empty(), "SetMcmRecordingAutorun succeeds");
	const auto recsAfter = hub::DiscoverMcmRecordings(dataDir);
	Require(recsAfter.size() == 1 && recsAfter[0].autorun, "Autorun persisted true");

	// 10. Classic MCM script discovery (v3.6.0)
	const fs::path scriptsDir = dataDir / "Scripts";
	fs::create_directories(scriptsDir, ec);
	Require(hub::WriteFileAtomic(scriptsDir / "TestModMCM.pex", "stub"), "Write TestModMCM.pex");
	Require(hub::WriteFileAtomic(scriptsDir / "SKI_ConfigBase.pex", "stub"), "Write SKI_ConfigBase.pex framework");
	const auto allWithClassic = hub::ScanAllMods(dataDir, {});
	bool sawClassicTest = false;
	bool sawFrameworkSkip = false;
	for (const auto& m : allWithClassic) {
		if (m.source == hub::ModSourceType::ClassicMcm && m.displayName == "TestModMCM") sawClassicTest = true;
		if (m.source == hub::ModSourceType::ClassicMcm && m.displayName == "SKI_ConfigBase") sawFrameworkSkip = true;
	}
	Require(sawClassicTest && !sawFrameworkSkip, "ScanClassicMcmScripts finds classic MCM scripts and skips SkyUI internals");

	fs::remove_all(root, ec);
	std::cout << "[PASS] TestAutoConfigurator (discovery, startup idempotency, plan/apply, rollback, export, overlaps, autopilot, mcm-defaults, mcm-recorder, classic-mcm)\n";
}
