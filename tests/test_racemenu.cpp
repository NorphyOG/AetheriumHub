#include "RaceMenuStudio.h"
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

	// 5. AnalyzeRaceMenuSetup & ApplyNextGenRaceMenuPreset (incl. NOGGIN.ini conflict)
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
		"[General]\n"
		"bEnabled = 1\n"), "Write conflicting NOGGIN.ini");

	const auto reportBefore = hub::AnalyzeRaceMenuSetup(dataDir);
	Require(reportBefore.skeeFound && reportBefore.nogginConflict, "Detected skee64.ini & NOGGIN conflict");
	Require(reportBefore.pendingFixes == 6, "Expected 5 skee64 fixes + 1 NOGGIN conflict");

	std::string summary;
	Require(hub::ApplyNextGenRaceMenuPreset(dataDir, summary) && !summary.empty(), "ApplyNextGenRaceMenuPreset succeeds");

	const auto reportAfter = hub::AnalyzeRaceMenuSetup(dataDir);
	Require(!reportAfter.nogginConflict && reportAfter.pendingFixes == 0, "Zero pending fixes after NextGen preset");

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

	fs::remove_all(root, ec);
	std::cout << "[PASS] TestRaceMenuStudio (categories, parse, badges, filter, round-trip save, health & NOGGIN fix, v3.6.0 blender/scale/reset/rgb)\n";
}
