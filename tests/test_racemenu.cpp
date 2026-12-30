#include "RaceMenuStudio.h"
#include "RaceMenuHook.h"
#include "AtomicWrite.h"
#include "TimeMachine.h"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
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

	std::string ReadAll(const std::filesystem::path& p)
	{
		std::ifstream ifs(p, std::ios::binary);
		if (!ifs) {
			throw std::runtime_error("Failed to open file for reading");
		}
		return {std::istreambuf_iterator<char>(ifs), std::istreambuf_iterator<char>()};
	}
}  // namespace

void TestRaceMenuStudio()
{
	namespace fs = std::filesystem;
	const fs::path root = fs::current_path() / "build" /
	                      ("racemenu-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	std::error_code ec;
	fs::remove_all(root, ec);

	const fs::path dataDir = root / "Data";
	const fs::path presetsDir = dataDir / "SKSE" / "Plugins" / "CharGen" / "Presets";
	const fs::path pluginsDir = dataDir / "SKSE" / "Plugins";
	const fs::path snapDir = pluginsDir / "AetheriumHub" / "snapshots";
	fs::create_directories(presetsDir, ec);
	fs::create_directories(snapDir, ec);
	hub::SetSnapshotDirectory(snapDir);

	// 1. Category grouping across all 6 categories + label helper
	Require(hub::CategorizeMorph("Breasts_Perky") == hub::MorphCategory::Body, "Body category (Breasts_Perky)");
	Require(hub::CategorizeMorph("ForearmSize") == hub::MorphCategory::Body, "Body category (ForearmSize not Face/ear)");
	Require(hub::CategorizeMorph("SacralDimples") == hub::MorphCategory::Body, "Body category (SacralDimples)");
	Require(hub::CategorizeMorph("NoseBridgeHeight") == hub::MorphCategory::Face, "Face category (NoseBridgeHeight)");
	Require(hub::CategorizeMorph("JawWidth") == hub::MorphCategory::Face, "Face category (JawWidth)");
	Require(hub::CategorizeMorph("HPOS_Present") == hub::MorphCategory::HairSMP, "HairSMP category (HPOS_Present)");
	Require(hub::CategorizeMorph("BDOR_Hair_Pony") == hub::MorphCategory::HairSMP, "HairSMP category (BDOR_Hair_Pony)");
	Require(hub::CategorizeMorph("EyeSize") == hub::MorphCategory::EyesBrows, "EyesBrows category (EyeSize)");
	Require(hub::CategorizeMorph("ZhizhenBrowArch") == hub::MorphCategory::EyesBrows, "EyesBrows category (BrowArch)");
	Require(hub::CategorizeMorph("EyelashLength") == hub::MorphCategory::EyesBrows, "EyesBrows category (EyelashLength)");
	Require(hub::CategorizeMorph("EyelinerOpacity") == hub::MorphCategory::MakeupOverlays, "MakeupOverlays category (Eyeliner)");
	Require(hub::CategorizeMorph("BlushIntensity") == hub::MorphCategory::MakeupOverlays, "MakeupOverlays category (Blush)");
	Require(hub::CategorizeMorph("LipGloss") == hub::MorphCategory::MakeupOverlays, "MakeupOverlays category (LipGloss)");
	Require(hub::CategorizeMorph("FaceWarpaint_01") == hub::MorphCategory::MakeupOverlays, "MakeupOverlays category (Warpaint)");
	Require(hub::CategorizeMorph("Tattoo_Back") == hub::MorphCategory::MakeupOverlays, "MakeupOverlays category (Tattoo)");
	Require(hub::CategorizeMorph("CustomSlider_XYZ") == hub::MorphCategory::Other, "Other category (CustomSlider_XYZ)");
	Require(std::string(hub::MorphCategoryLabel(hub::MorphCategory::HairSMP, false)) == "Hair & SMP", "EN label");
	Require(std::string(hub::MorphCategoryLabel(hub::MorphCategory::Body, true)) == "K\xC3\xB6rper", "DE label");

	// 2. Synthetic .jslot parsing, badge detection, filtering, and malformed file resilience
	const fs::path ubePath = presetsDir / "TestUBE.jslot";
	const std::string ubeJson =
		"{\n"
		"  \"actor\" : {\n"
		"    \"hairColor\" : 1315864,\n"
		"    \"headTexture\" : \"UBE_AllRace.esp|011D49\",\n"
		"    \"weight\" : 25.5\n"
		"  },\n"
		"  \"bodyMorphs\" : [\n"
		"    { \"keys\" : [ { \"key\" : \"OBody\", \"value\" : 0.25 } ], \"name\" : \"Breasts_Perky\" },\n"
		"    { \"keys\" : [ { \"key\" : \"RaceMenu\", \"value\" : 0.0 } ], \"name\" : \"NoseBridgeHeight\" },\n"
		"    { \"keys\" : [ { \"key\" : \"HairPositioner\", \"value\" : 1.0 } ], \"name\" : \"HPOS_Present\" },\n"
		"    { \"keys\" : [ { \"key\" : \"Tint\", \"value\" : 0.6 } ], \"name\" : \"BlushIntensity\" }\n"
		"  ],\n"
		"  \"headParts\" : [\n"
		"    { \"formId\" : 1, \"formIdentifier\" : \"Tullius Hair 3 SMP.esp|338A5B\", \"type\" : 5 }\n"
		"  ],\n"
		"  \"untouchedSection\" : { \"note\" : \"keep-me-verbatim\", \"values\" : [1, 2, 3] }\n"
		"}\n";
	Require(hub::WriteFileAtomic(ubePath, ubeJson), "Write synthetic UBE jslot");

	const fs::path cbbePath = presetsDir / "Test3BA.JSLOT";
	const std::string cbbeJson =
		R"({
  "actor" : { "hairColor" : 255, "headTexture" : "CBBE_Head.esp|000100", "weight" : 50 },
  "bodyMorphs" : [
    { "keys" : [ { "key" : "CBBE 3BA", "value" : 0.4 } ], "name" : "Waist" }
  ],
  "headParts" : [
    { "formIdentifier" : "KS Hairdos.esp|001234" }
  ]
})";
	Require(hub::WriteFileAtomic(cbbePath, cbbeJson), "Write synthetic 3BA jslot");
	Require(hub::WriteFileAtomic(presetsDir / "Broken.jslot", "{ not valid json "), "Write malformed jslot");

	const auto scanned = hub::ScanRaceMenuPresets(dataDir);
	Require(scanned.size() == 2, "Scanned 2 valid jslot presets and skipped malformed");

	bool sawUbe = false;
	bool saw3ba = false;
	for (const auto& p : scanned) {
		if (p.name == "TestUBE") {
			sawUbe = true;
			Require(p.bodyType == "UBE", "Detected UBE body type");
			Require(p.hasSmpHair && p.hairTypeLabel == "HDT-SMP", "Detected HDT-SMP hair badge");
			Require(std::fabs(p.weight - 25.5) < 1e-6, "Parsed actor.weight");
			Require(p.hairColor == 1315864u, "Parsed actor.hairColor");
			Require(p.totalMorphs == 4 && p.activeMorphs == 3 && p.totalKeyEntries == 4, "Correct morph counts");
			Require(p.headParts.size() == 1 && p.headParts[0] == "Tullius Hair 3 SMP.esp|338A5B", "Parsed headParts");

			const auto allActive = hub::FilterMorphs(p, -1, true, "");
			Require(allActive.size() == 3, "activeOnly filter returns 3 active morphs");
			const auto bodyOnly = hub::FilterMorphs(p, static_cast<int>(hub::MorphCategory::Body), false, "");
			Require(bodyOnly.size() == 1 && p.bodyMorphs[bodyOnly[0]].name == "Breasts_Perky", "Category filter works");
			const auto searchHit = hub::FilterMorphs(p, -1, false, "hpos");
			Require(searchHit.size() == 1 && p.bodyMorphs[searchHit[0]].name == "HPOS_Present", "Search filter works");
		} else if (p.name == "Test3BA") {
			saw3ba = true;
			Require(p.bodyType == "3BA/CBBE", "Detected 3BA/CBBE body type");
			Require(!p.hasSmpHair && p.hairTypeLabel == "Static", "Detected Static hair badge");
		}
	}
	Require(sawUbe && saw3ba, "Saw both UBE and 3BA presets");

	// 3. Atomic round-trip save preserving untouched sections & creating TimeMachine snapshot
	hub::RaceMenuPreset edited = hub::ParsePresetJson(ubeJson, ubePath);
	edited.weight = 77.25;
	edited.hairColor = 0x112233u;
	edited.bodyMorphs[0].keys[0].value = 0.85;
	std::string saveErr;
	Require(hub::SavePresetAtomic(edited, ubePath, saveErr) && saveErr.empty(), "SavePresetAtomic succeeds");
	const std::string savedBytes = ReadAll(ubePath);
	Require(savedBytes.find("\"untouchedSection\" : { \"note\" : \"keep-me-verbatim\", \"values\" : [1, 2, 3] }") != std::string::npos,
	        "Untouched JSON section preserved verbatim");
	const auto reloaded = hub::ParsePresetJson(savedBytes, ubePath);
	Require(std::fabs(reloaded.weight - 77.25) < 1e-6, "Updated weight persisted");
	Require(reloaded.hairColor == 0x112233u, "Updated hairColor persisted");
	Require(std::fabs(reloaded.bodyMorphs[0].PrimaryValue() - 0.85) < 1e-6, "Updated morph value persisted");
	Require(!hub::SnapshotHistory().empty(), "SavePresetAtomic recorded TimeMachine snapshot");

	// 4. Optional real KV-UBE Ari.jslot integration check (skipped cleanly if absent)
	const fs::path realPreset = R"(O:\Games\Skyrim\mods\12.7 KV Ari UBE Preset 200366 [Kirbymadness]\SKSE\Plugins\CharGen\Presets\KV-UBE Ari.jslot)";
	if (fs::exists(realPreset, ec) && !ec) {
		const std::string realBytes = ReadAll(realPreset);
		const auto real = hub::ParsePresetJson(realBytes, realPreset);
		Require(real.bodyType == "UBE", "Real KV-UBE Ari detected as UBE");
		Require(real.hasSmpHair && real.hairTypeLabel == "HDT-SMP", "Real KV-UBE Ari detected as HDT-SMP");
		Require(real.totalMorphs > 50 && real.activeMorphs > 0, "Real KV-UBE Ari parsed bodyMorphs");
		Require(!real.headParts.empty(), "Real KV-UBE Ari parsed headParts");
	}

	// 5. AnalyzeRaceMenuSetup & ApplyNextGenRaceMenuPreset (incl. all 4 NOGGIN.ini head-bug keys + bFaceGuard)
	Require(hub::WriteFileAtomic(pluginsDir / "skee64.ini",
		"[Display]\n"
		"uTintMaskResolution = 512\n"
		"[Overlays]\n"
		"bEnableFaceOverlays = 0\n"
		"bEnableBodyOverlays = 0\n"
		"iNumOverlays = 6\n"
		"[General]\n"
		"bEnableCameraControl = 0\n"), "Write suboptimal skee64.ini");
	Require(hub::WriteFileAtomic(pluginsDir / "NOGGIN.ini",
		"; Preserve this comment\n"
		"[General]\n"
		"bEnabled = 1 ; disable me\n"
		"bRestoreOnLoad = 1\n"
		"bKeepHeadHiddenInMenus = 0\n"
		"bLockTweenMenuCamera = 1\n"
		"bFaceGuard = 1\n"), "Write conflicting NOGGIN.ini");

	const auto reportBefore = hub::AnalyzeRaceMenuSetup(dataDir);
	Require(reportBefore.skeeFound && reportBefore.nogginConflict, "Detected skee64.ini & NOGGIN conflict");
	Require(reportBefore.pendingFixes == 8, "Expected 5 skee64 fixes + 3 non-zero NOGGIN conflicts");

	auto findHealthItem = [](const hub::RaceMenuHealthReport& r, const char* key) -> const hub::RaceMenuHealthItem* {
		for (const auto& item : r.items) {
			if (item.key == key) {
				return &item;
			}
		}
		return nullptr;
	};
	const auto* nEnabled = findHealthItem(reportBefore, "NOGGIN:bEnabled");
	const auto* nRestore = findHealthItem(reportBefore, "NOGGIN:bRestoreOnLoad");
	const auto* nKeep = findHealthItem(reportBefore, "NOGGIN:bKeepHeadHiddenInMenus");
	const auto* nLock = findHealthItem(reportBefore, "NOGGIN:bLockTweenMenuCamera");
	Require(nEnabled && !nEnabled->ok && nEnabled->current == "1", "Reported NOGGIN:bEnabled as conflict");
	Require(nRestore && !nRestore->ok && nRestore->current == "1", "Reported NOGGIN:bRestoreOnLoad as conflict");
	Require(nKeep && nKeep->ok && nKeep->current == "0", "Reported NOGGIN:bKeepHeadHiddenInMenus as ok");
	Require(nLock && !nLock->ok && nLock->current == "1", "Reported NOGGIN:bLockTweenMenuCamera as conflict");

	std::string summary;
	Require(hub::ApplyNextGenRaceMenuPreset(dataDir, summary) && !summary.empty(), "ApplyNextGenRaceMenuPreset succeeds");

	const std::string nogginAfterRaw = ReadAll(pluginsDir / "NOGGIN.ini");
	Require(nogginAfterRaw.find("; Preserve this comment") != std::string::npos, "NOGGIN comment preserved");
	Require(nogginAfterRaw.find("bEnabled = 0 ; disable me") != std::string::npos, "NOGGIN inline comment preserved");
	Require(nogginAfterRaw.find("bFaceGuard = 1") != std::string::npos, "NOGGIN bFaceGuard kept at 1");

	const auto reportAfter = hub::AnalyzeRaceMenuSetup(dataDir);
	Require(!reportAfter.nogginConflict && reportAfter.pendingFixes == 0, "Zero pending fixes after NextGen preset");
	for (const char* k : {"NOGGIN:bEnabled", "NOGGIN:bRestoreOnLoad", "NOGGIN:bKeepHeadHiddenInMenus", "NOGGIN:bLockTweenMenuCamera"}) {
		const auto* it = findHealthItem(reportAfter, k);
		Require(it != nullptr && it->ok && it->current == "0", "All 4 NOGGIN keys reported ok=true after fix");
	}

	// 5b. ComputeViewportMetrics & ClassifyHeadParts (v3.8.0)
	const hub::RaceMenuPreset telemetryPreset = hub::ParsePresetJson(
		R"({
  "actor" : { "hairColor" : 0, "headTexture" : "UBE_AllRace.esp|011D49", "weight" : 75 },
  "bodyMorphs" : [
    { "name" : "ShoulderWidth", "keys" : [ { "key" : "RM", "value" : 0.8 } ] },
    { "name" : "WaistSize", "keys" : [ { "key" : "RM", "value" : -0.6 } ] },
    { "name" : "HipWidth", "keys" : [ { "key" : "RM", "value" : 0.9 } ] },
    { "name" : "JawWidth", "keys" : [ { "key" : "RM", "value" : 0.5 } ] },
    { "name" : "HairVolume", "keys" : [ { "key" : "RM", "value" : 0.6 } ] },
    { "name" : "NoseBridge", "keys" : [ { "key" : "RM", "value" : 0.0 } ] },
    { "name" : "EyeSize", "keys" : [ { "key" : "RM", "value" : 0.25 } ] },
    { "name" : "BlushStrength", "keys" : [ { "key" : "RM", "value" : 0.4 } ] }
  ],
  "headParts" : [
    "Tullius Hair 3 SMP.esp|338A5B",
    "0x0012AB_FemaleHeadNord",
    "000456_FemaleEyesHuman",
    "12345 - FemaleBrows_02",
    "FemaleMouthHumanoidDefault",
    "CustomHorns_01"
  ]
})",
		presetsDir / "telemetry.jslot");

	const auto metrics = hub::ComputeViewportMetrics(telemetryPreset);
	Require(metrics.shoulderScale > 1.0f && metrics.shoulderScale <= 1.35f, "shoulderScale increased by morph+weight");
	Require(metrics.waistScale < 1.0f && metrics.waistScale >= 0.75f, "waistScale decreased by negative morph");
	Require(metrics.hipScale > 1.0f && metrics.hipScale <= 1.35f, "hipScale increased by morph+weight");
	Require(metrics.headScale > 1.0f && metrics.headScale <= 1.35f, "headScale increased by JawWidth morph");
	Require(metrics.hairVolume > 1.0f && metrics.hairVolume <= 1.35f, "hairVolume increased by HairVolume+SMP");
	Require(metrics.primaryHairName == "Tullius Hair 3 SMP", "primaryHairName cleaned cleanly");
	Require(metrics.activeByCategory[static_cast<std::size_t>(hub::MorphCategory::Body)] == 3, "activeByCategory[Body] == 3");
	Require(metrics.activeByCategory[static_cast<std::size_t>(hub::MorphCategory::Face)] == 1, "activeByCategory[Face] == 1 (inactive NoseBridge excluded)");
	Require(metrics.activeByCategory[static_cast<std::size_t>(hub::MorphCategory::HairSMP)] == 1, "activeByCategory[HairSMP] == 1");
	Require(metrics.activeByCategory[static_cast<std::size_t>(hub::MorphCategory::EyesBrows)] == 1, "activeByCategory[EyesBrows] == 1");
	Require(metrics.activeByCategory[static_cast<std::size_t>(hub::MorphCategory::MakeupOverlays)] == 1, "activeByCategory[MakeupOverlays] == 1");
	Require(metrics.activeByCategory[static_cast<std::size_t>(hub::MorphCategory::Other)] == 0, "activeByCategory[Other] == 0");

	// Clamp verification
	const hub::RaceMenuPreset clampPreset = hub::ParsePresetJson(
		R"({
  "actor" : { "weight" : 100 },
  "bodyMorphs" : [
    { "name" : "ShoulderWidth", "keys" : [ { "key" : "RM", "value" : 10.0 } ] },
    { "name" : "Waist", "keys" : [ { "key" : "RM", "value" : -10.0 } ] }
  ],
  "headParts" : []
})",
		presetsDir / "clamp.jslot");
	const auto clampMetrics = hub::ComputeViewportMetrics(clampPreset);
	Require(std::fabs(clampMetrics.shoulderScale - 1.35f) < 1e-5f, "shoulderScale clamped at 1.35f");
	Require(std::fabs(clampMetrics.waistScale - 0.75f) < 1e-5f, "waistScale clamped at 0.75f");
	Require(clampMetrics.primaryHairName.empty(), "primaryHairName empty when no hair headPart");

	// ClassifyHeadParts checks across all 6 kinds + isSmp + displayName cleanup
	const auto parts = hub::ClassifyHeadParts(telemetryPreset);
	Require(parts.size() == 6, "ClassifyHeadParts returned all 6 entries");
	Require(parts[0].kind == "Hair" && parts[0].isSmp && parts[0].displayName == "Tullius Hair 3 SMP" && parts[0].rawName == "Tullius Hair 3 SMP.esp|338A5B", "Classified Hair + SMP");
	Require(parts[1].kind == "Head" && !parts[1].isSmp && parts[1].displayName == "FemaleHeadNord", "Classified Head + stripped 0x prefix");
	Require(parts[2].kind == "Eyes" && !parts[2].isSmp && parts[2].displayName == "FemaleEyesHuman", "Classified Eyes + stripped numeric prefix");
	Require(parts[3].kind == "Brows" && !parts[3].isSmp && parts[3].displayName == "FemaleBrows 02", "Classified Brows + stripped prefix & underscore");
	Require(parts[4].kind == "Mouth" && !parts[4].isSmp && parts[4].displayName == "FemaleMouthHumanoidDefault", "Classified Mouth");
	Require(parts[5].kind == "Other" && !parts[5].isSmp && parts[5].displayName == "CustomHorns 01", "Classified Other");

	// 6. Next-Gen Character Editor ops (v3.6.0): BlendPresets, ApplyArchetypeScale, ResetCategoryMorphs, SetHairColorRgb
	hub::RaceMenuPreset target = hub::ParsePresetJson(
		R"({"actor":{"weight":20,"hairColor":0},"bodyMorphs":[{"name":"Breasts","keys":[{"key":"3BA","value":0.2}]}]})",
		presetsDir / "target.jslot");
	hub::RaceMenuPreset source = hub::ParsePresetJson(
		R"({"actor":{"weight":80,"hairColor":16777215},"bodyMorphs":[{"name":"Breasts","keys":[{"key":"3BA","value":0.8}]},{"name":"JawWidth","keys":[{"key":"RM","value":0.4}]}]})",
		presetsDir / "source.jslot");
	hub::BlendPresets(target, source, 0.5, -1);
	Require(std::fabs(target.weight - 50.0) < 0.01, "BlendPresets interpolates weight");
	Require(target.bodyMorphs.size() == 2 && std::fabs(target.bodyMorphs[0].keys[0].value - 0.5) < 0.01, "BlendPresets blends morphs & merges source-only");
	hub::ApplyArchetypeScale(target, static_cast<int>(hub::MorphCategory::Body), 1.5);
	Require(std::fabs(target.bodyMorphs[0].keys[0].value - 0.75) < 0.01, "ApplyArchetypeScale scales Body category");
	hub::SetHairColorRgb(target, 0xAA, 0x55, 0x33);
	Require((target.hairColor & 0x00FFFFFFu) == 0x00AA5533u, "SetHairColorRgb packs RGB cleanly");
	std::string blendErr;
	const fs::path blendedPath = presetsDir / "blended_out.jslot";
	Require(hub::SavePresetAtomic(target, blendedPath, blendErr), "SavePresetAtomic persists blended preset");
	hub::ResetCategoryMorphs(target, static_cast<int>(hub::MorphCategory::Face));
	Require(target.bodyMorphs[1].keys[0].value == 0.0 && target.bodyMorphs[0].keys[0].value > 0.7, "ResetCategoryMorphs zeros only target category");

	// Missing directory safety check
	const auto missing = hub::ScanRaceMenuPresets(root / "NonExistentData");
	Require(missing.empty(), "Missing CharGen/Presets directory returns empty vector safely");

	// 7. Address Library v2 (1.6.x) & v5 (1.7.x) parser tests for RaceMenuHook
	{
		// Synthetic Format 5 buffer (1.7.104.0 layout: 100-byte header, 1-based uint32 array at offset 96 + id*4)
		std::vector<std::uint8_t> f5(100 + 8 * 4, 0);
		const std::int32_t fmt5 = 5;
		const std::uint64_t ptrSz = 8;
		const std::uint64_t cnt5 = 8;
		std::memcpy(f5.data(), &fmt5, 4);
		std::memcpy(f5.data() + 84, &ptrSz, 8);
		std::memcpy(f5.data() + 92, &cnt5, 8);
		auto setF5 = [&](std::size_t id, std::uint32_t rva) {
			std::memcpy(f5.data() + 96 + id * 4, &rva, 4);
		};
		setF5(2, 0x219E5C0u);
		setF5(5, 0xEB0F90u);
		setF5(7, 0x1169530u);
		hub::RaceMenuHookAddresses out5{};
		Require(hub::ParseAddressLibraryBuffer(f5.data(), f5.size(), 2, 5, 7, out5), "Format 5 parse succeeds");
		Require(out5.uiSingletonRva == 0x219E5C0u && out5.bsFixedStringCtorRva == 0xEB0F90u && out5.uiIsMenuOpenRva == 0x1169530u,
		        "Format 5 resolved exact RVAs");
		Require(!hub::ParseAddressLibraryBuffer(f5.data(), 48, 2, 5, 7, out5), "Truncated Format 5 rejected");
		Require(!hub::ParseAddressLibraryBuffer(f5.data(), f5.size(), 2, 5, 99, out5), "Out-of-bounds Format 5 ID rejected");

		// Synthetic Format 2 buffer (1.6.1170.0 delta-encoded layout)
		std::vector<std::uint8_t> f2;
		auto pushBytes = [&](const void* ptr, std::size_t n) {
			const auto* b = static_cast<const std::uint8_t*>(ptr);
			f2.insert(f2.end(), b, b + n);
		};
		const std::int32_t hdr2[5] = {2, 1, 6, 1170, 0};
		pushBytes(hdr2, sizeof(hdr2));
		const char* modName = "SkyrimSE.exe";
		const std::int32_t nameLen = 12;
		pushBytes(&nameLen, 4);
		pushBytes(modName, 12);
		const std::int32_t ptr2 = 8;
		const std::int32_t cnt2 = 3;
		pushBytes(&ptr2, 4);
		pushBytes(&cnt2, 4);
		// Entry 1: id=100 (low=7 u32), off=0x100000 (high=7 u32)
		const std::uint8_t t1 = 0x77;
		const std::uint32_t id1 = 100, off1 = 0x100000;
		pushBytes(&t1, 1); pushBytes(&id1, 4); pushBytes(&off1, 4);
		// Entry 2: id=101 (low=1 +1), off=0x100010 (high=2 +16)
		const std::uint8_t t2 = 0x21, d2 = 16;
		pushBytes(&t2, 1); pushBytes(&d2, 1);
		// Entry 3: id=200 (low=2 +99), off=0x200000 (high=7 u32)
		const std::uint8_t t3 = 0x72, d3 = 99;
		const std::uint32_t off3 = 0x200000;
		pushBytes(&t3, 1); pushBytes(&d3, 1); pushBytes(&off3, 4);

		hub::RaceMenuHookAddresses out2{};
		Require(hub::ParseAddressLibraryBuffer(f2.data(), f2.size(), 100, 101, 200, out2), "Format 2 parse succeeds");
		Require(out2.uiSingletonRva == 0x100000u && out2.bsFixedStringCtorRva == 0x100010u && out2.uiIsMenuOpenRva == 0x200000u,
		        "Format 2 resolved exact RVAs");

		// Unknown format returns false
		std::vector<std::uint8_t> bad(32, 0);
		const std::int32_t fmt99 = 99;
		std::memcpy(bad.data(), &fmt99, 4);
		Require(!hub::ParseAddressLibraryBuffer(bad.data(), bad.size(), 1, 2, 3, out2), "Unknown AL format rejected");
	}

	fs::remove_all(root, ec);
	std::cout << "[PASS] TestRaceMenuStudio (categories, parse, badges, filter, round-trip save, health & NOGGIN fix, v3.6.0 blender/scale/reset/rgb, v3.9.0 AL v2/v5 parser)\n";
}
