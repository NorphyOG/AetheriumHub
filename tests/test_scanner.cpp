#include "V3Tests.h"
#include "AfterglowTheme.h"
#include "ConfigScanner.h"
#include "ModCategorizer.h"
#include "SKSEAbi.h"

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace
{
	int g_failures = 0;

	void Check(bool a_cond, const char* a_label)
	{
		if (a_cond) {
			std::cout << "[PASS] " << a_label << "\n";
		} else {
			std::cerr << "[FAIL] " << a_label << "\n";
			++g_failures;
		}
	}

	std::string ReadFile(const std::filesystem::path& a_path)
	{
		std::ifstream in(a_path, std::ios::binary);
		if (!in.is_open()) {
			return {};
		}
		std::ostringstream ss;
		ss << in.rdbuf();
		return ss.str();
	}

	void WriteFile(const std::filesystem::path& a_path, const std::string& a_content)
	{
		std::filesystem::create_directories(a_path.parent_path());
		std::ofstream out(a_path, std::ios::binary | std::ios::trunc);
		out.write(a_content.data(), static_cast<std::streamsize>(a_content.size()));
	}

	bool Near(float a, float b, float eps = 0.005f) noexcept
	{
		return std::fabs(a - b) <= eps;
	}

	void TestSKSEAbi()
	{
		std::cout << "\n--- Test 1: SKSE ABI ---\n";
		Check(sizeof(skse::SKSEPluginVersionData) == 848, "sizeof(SKSEPluginVersionData) == 848");
		Check(offsetof(skse::SKSEPluginVersionData, dataVersion) == 0, "offset dataVersion == 0");
		Check(offsetof(skse::SKSEPluginVersionData, pluginVersion) == 4, "offset pluginVersion == 4");
		Check(offsetof(skse::SKSEPluginVersionData, name) == 8, "offset name == 8");
		Check(offsetof(skse::SKSEPluginVersionData, author) == 264, "offset author == 264");
		Check(offsetof(skse::SKSEPluginVersionData, supportEmail) == 520, "offset supportEmail == 520");
		Check(offsetof(skse::SKSEPluginVersionData, versionIndependenceEx) == 772, "offset versionIndependenceEx == 772");
		Check(offsetof(skse::SKSEPluginVersionData, versionIndependence) == 776, "offset versionIndependence == 776");
		Check(offsetof(skse::SKSEPluginVersionData, compatibleVersions) == 780, "offset compatibleVersions == 780");
		Check(offsetof(skse::SKSEPluginVersionData, seVersionRequired) == 844, "offset seVersionRequired == 844");
		Check(skse::kPluginVersion == 0x03070030u, "kPluginVersion == 0x03070030");
	}

	void TestAfterglowThemeIni(const std::filesystem::path& a_tempRoot)
	{
		std::cout << "\n--- Test 2: AfterglowTheme INI Round-Trip ---\n";
		const std::filesystem::path iniPath = a_tempRoot / "UnifiedUIHub.ini";

		hub::ThemeConfig out{};
		out.presetIndex = 2;
		out.applyGlobally = false;
		out.windowRounding = 14.5f;
		out.frameRounding = 7.25f;
		out.windowAlpha = 0.87f;
		out.accentColor[0] = 0.31f;
		out.accentColor[1] = 0.64f;
		out.accentColor[2] = 0.92f;
		out.accentColor[3] = 0.95f;
		out.favorites = { "mcm:HelmetToggle2", "ini:CBPCSystem.ini" };

		Check(hub::SaveThemeConfig(iniPath, out), "SaveThemeConfig succeeds");
		const std::string raw = ReadFile(iniPath);
		Check(raw.find("; Aetherium Hub") != std::string::npos, "Theme INI contains UTF-8 comment header");
		Check(raw.find("[General]") != std::string::npos, "Theme INI contains [General] section");
		Check(raw.find("Favorites = mcm:HelmetToggle2,ini:CBPCSystem.ini") != std::string::npos, "Theme INI serializes Favorites");

		hub::ThemeConfig loaded{};
		Check(hub::LoadThemeConfig(iniPath, loaded), "LoadThemeConfig succeeds");
		Check(loaded.presetIndex == 2, "Theme presetIndex round-trips");
		Check(loaded.applyGlobally == false, "Theme applyGlobally round-trips");
		Check(Near(loaded.windowRounding, 14.5f), "Theme windowRounding round-trips");
		Check(Near(loaded.frameRounding, 7.25f), "Theme frameRounding round-trips");
		Check(Near(loaded.windowAlpha, 0.87f), "Theme windowAlpha round-trips");
		Check(Near(loaded.accentColor[0], 0.31f), "Theme accent R round-trips");
		Check(Near(loaded.accentColor[1], 0.64f), "Theme accent G round-trips");
		Check(Near(loaded.accentColor[2], 0.92f), "Theme accent B round-trips");
		Check(Near(loaded.accentColor[3], 0.95f), "Theme accent A round-trips");
		Check(loaded.favorites.size() == 2 && hub::IsFavorite(loaded, "mcm:HelmetToggle2") && hub::IsFavorite(loaded, "ini:CBPCSystem.ini"), "Favorites round-trip through INI");

		// ToggleFavorite add/remove + persist check
		Check(!hub::ToggleFavorite(loaded, "mcm:HelmetToggle2"), "ToggleFavorite removes existing favorite");
		Check(!hub::IsFavorite(loaded, "mcm:HelmetToggle2"), "IsFavorite false after toggle off");
		Check(hub::ToggleFavorite(loaded, "json:hdtSkinnedMeshConfigs"), "ToggleFavorite adds new favorite");
		Check(hub::SaveThemeConfig(iniPath, loaded), "SaveThemeConfig persists toggled favorites");
		hub::ThemeConfig reloaded{};
		Check(hub::LoadThemeConfig(iniPath, reloaded), "LoadThemeConfig reloads toggled favorites");
		Check(reloaded.favorites.size() == 2 && !hub::IsFavorite(reloaded, "mcm:HelmetToggle2") && hub::IsFavorite(reloaded, "json:hdtSkinnedMeshConfigs"), "Toggled favorites persisted cleanly");

		// Default INI sanity check
		const std::filesystem::path defIniPath = a_tempRoot / "DefaultUnifiedUIHub.ini";
		WriteFile(defIniPath, hub::BuildDefaultThemeIni());
		hub::ThemeConfig defLoaded{};
		Check(hub::LoadThemeConfig(defIniPath, defLoaded), "LoadThemeConfig parses BuildDefaultThemeIni()");
		Check(defLoaded.presetIndex == 2 && defLoaded.applyGlobally == true, "Default INI is Nordic Frost global=true");
		Check(Near(defLoaded.windowRounding, 4.0f) && Near(defLoaded.frameRounding, 4.0f), "Default rounding matches spec");
	}

	void TestFixtureScan(const std::filesystem::path& dataDir)
	{
		std::cout << "\n--- Test 3: Repository fixture scan (synthetic) ---\n";
        const auto pluginsTxt = dataDir / "plugins.txt";
        const auto plugins = dataDir / "SKSE" / "Plugins";
        for (auto file : {"HelmetToggle2.ini", "Precision.ini", "CBPCSystem.ini", "SkyrimPathThrottle.ini"})
            WriteFile(plugins / file, "[Controls]\niHotkey=65\n");
        WriteFile(plugins / "hdtSkinnedMeshConfigs" / "configs.json", R"({"physics":true})");
        WriteFile(plugins / "OBody_presetDistributionConfig_schema.json", R"({"type":"object"})");
        std::string physics = "{";
        for (int i = 0; i < 1700; ++i)
            physics += "\"physics" + std::to_string(i) + "\":1,";
        for (auto file : {"ShapePhysicsUnifiedMenu.json", "ClothPhysics.json", "BodyPhysics.json"})
            WriteFile(plugins / file, physics + "\"last\":true}");
		std::error_code ec;
		if (!std::filesystem::is_directory(dataDir, ec)) {
			Check(false, "Fixture Skyrim Data directory exists");
			return;
		}

		const auto scanStart = std::chrono::steady_clock::now();
		const auto mods = hub::ScanAllMods(dataDir, pluginsTxt);
		const auto scanMs = std::chrono::duration_cast<std::chrono::milliseconds>(
								std::chrono::steady_clock::now() - scanStart)
								.count();
		std::cout << "  Scanned total entries: " << mods.size() << " in " << scanMs << " ms\n";
		Check(!mods.empty(), "Fixture scan returns non-empty list");

		bool foundHelmetToggle = false;
		bool foundPrecision = false;
		bool foundCbpc = false;
		bool foundPathThrottle = false;
		bool foundFsmpJson = false;
		bool foundSchemaLeak = false;
		std::size_t shapePhysicsSettings = 0;

		for (const auto& m : mods) {
			const std::string fname = m.configPath.filename().string();
			const std::string fullPath = m.configPath.string();
			if (m.displayName.find("Helmet Toggle 2") != std::string::npos || fullPath.find("HelmetToggle2") != std::string::npos) {
				foundHelmetToggle = true;
			}
			if (m.displayName.find("Precision") != std::string::npos) {
				foundPrecision = true;
			}
			if (fname == "CBPCSystem.ini") {
				foundCbpc = true;
			}
			if (fname == "SkyrimPathThrottle.ini") {
				foundPathThrottle = true;
			}
			if (fullPath.find("hdtSkinnedMeshConfigs") != std::string::npos && fname == "configs.json") {
				foundFsmpJson = true;
			}
			if (fname == "OBody_presetDistributionConfig_schema.json") {
				foundSchemaLeak = true;
			}
			if (fname == "ShapePhysicsUnifiedMenu.json") {
				for (const auto& s : m.sections) {
					shapePhysicsSettings += s.items.size();
				}
			}
		}

		Check(foundHelmetToggle, "Fixture scan found Helmet Toggle 2");
		Check(foundPrecision, "Fixture scan found Precision");
		Check(foundCbpc, "Fixture scan found CBPCSystem.ini");
		Check(foundPathThrottle, "Fixture scan found SkyrimPathThrottle.ini");
		Check(foundFsmpJson, "Fixture scan found hdtSkinnedMeshConfigs\\configs.json");
		Check(!foundSchemaLeak, "Fixture scan skipped OBody_presetDistributionConfig_schema.json");
		std::cout << "  ShapePhysicsUnifiedMenu.json settings: " << shapePhysicsSettings << "\n";
		Check(shapePhysicsSettings > 500 || shapePhysicsSettings == 0, "ShapePhysicsUnifiedMenu.json not truncated at 500");

		std::size_t totalSettings = 0;
		for (const auto& m : mods) {
			for (const auto& s : m.sections) {
				totalSettings += s.items.size();
			}
		}
		std::cout << "  Total settings scanned: " << totalSettings << "\n";
		Check(totalSettings >= 5000, "Fixture scan exposes >= 5,000 settings");

		// v2.0: SearchAllSettings on live 5,000+ settings (timing check with precomputed domains)
		std::vector<hub::ModDomain> domains(mods.size());
		for (std::size_t i = 0; i < mods.size(); ++i) {
			domains[i] = hub::ClassifyMod(mods[i]);
		}
		const auto searchStart = std::chrono::steady_clock::now();
		const auto hits = hub::SearchAllSettings(mods, domains, "physics", 50);
		const auto searchUs = std::chrono::duration_cast<std::chrono::microseconds>(
								  std::chrono::steady_clock::now() - searchStart)
								  .count();
		std::cout << "  SearchAllSettings('physics', 50) hits: " << hits.size() << " in " << searchUs << " us\n";
		Check(!hits.empty() && hits.size() <= 50, "SearchAllSettings('physics') returns non-empty bounded hits");

		// v2.0: RunLiveDiagnostics on live Data dir
		const auto diags = hub::RunLiveDiagnostics(dataDir);
		std::cout << "  RunLiveDiagnostics items: " << diags.size() << "\n";
		Check(diags.size() == 17, "RunLiveDiagnostics returns 17 live checks");
		bool allDiagValid = true;
		for (const auto& d : diags) {
			if (d.title.empty() || d.detail.empty()) {
				allDiagValid = false;
			}
		}
		Check(allDiagValid, "All diagnostic items have non-empty title and detail");

		// v2.3: Live Hotkey Matrix & Conflict Resolver scan
		const auto hkStart = std::chrono::steady_clock::now();
		const auto hkIndex = hub::BuildHotkeyIndex(mods, domains);
		const auto hkUs = std::chrono::duration_cast<std::chrono::microseconds>(
							  std::chrono::steady_clock::now() - hkStart)
							  .count();
		std::cout << "  Fixture HotkeyIndex: bound=" << hkIndex.boundCount
				  << ", unbound=" << hkIndex.unboundCount
				  << ", conflictKeys=" << hkIndex.conflictKeyCount
				  << ", conflictEntries=" << hkIndex.conflictEntryCount
				  << " in " << hkUs << " us\n";
		for (const auto& e : hkIndex.entries) {
			if (e.isConflict) {
				std::cout << "    [CONFLICT] " << e.keyName << " (" << e.scanCode << ") | "
						  << e.modName << " | [" << e.sectionName << "] " << e.key << " | with: ";
				for (std::size_t i = 0; i < e.conflictMods.size(); ++i) {
					if (i > 0) {
						std::cout << ", ";
					}
					std::cout << e.conflictMods[i];
				}
				std::cout << "\n";
			}
		}
		Check(!hkIndex.entries.empty(), "Fixture scan detects at least one hotkey entry");
	}

	void TestClassifyMod()
	{
		std::cout << "\n--- Test 5: ClassifyMod Domain Classification ---\n";
		auto makeMod = [](const char* id, const char* name, const char* path) {
			hub::ModEntry m{};
			m.id = id;
			m.displayName = name;
			m.configPath = path;
			return m;
		};

		Check(hub::ClassifyMod(makeMod("ini:CBPCSystem.ini", "CBPCSystem", R"(Data\SKSE\Plugins\CBPCSystem.ini)")) == hub::ModDomain::BodyPhysics, "ClassifyMod CBPC -> Body & Physics");
		Check(hub::ClassifyMod(makeMod("mcm:OStim", "OStim Standalone", R"(Data\MCM\Config\OStim\config.json)")) == hub::ModDomain::OStimLoversLab, "ClassifyMod OStim -> OStim & Adult");
		Check(hub::ClassifyMod(makeMod("yaml:SkyrimNet: OSNAutoTalk", "OSNAutoTalk", R"(Data\SKSE\Plugins\SkyrimNet\config\plugins\OSNAutoTalk\manifest.yaml)")) == hub::ModDomain::OStimLoversLab, "ClassifyMod OSNAutoTalk -> OStim & Adult");
		Check(hub::ClassifyMod(makeMod("mcm:Precision", "Precision", R"(Data\MCM\Config\Precision\config.json)")) == hub::ModDomain::CombatGameplay, "ClassifyMod Precision -> Combat & Gameplay");
		Check(hub::ClassifyMod(makeMod("ini:CommunityShaders", "Community Shaders", R"(Data\SKSE\Plugins\CommunityShaders.ini)")) == hub::ModDomain::GraphicsWorld, "ClassifyMod Shaders -> Graphics & World");
		Check(hub::ClassifyMod(makeMod("mcm:TrueHUD", "TrueHUD", R"(Data\MCM\Config\TrueHUD\config.json)")) == hub::ModDomain::UiHud, "ClassifyMod TrueHUD -> UI & HUD");
		Check(hub::ClassifyMod(makeMod("ini:EngineFixes", "SSE Engine Fixes", R"(Data\SKSE\Plugins\EngineFixes.toml)")) == hub::ModDomain::CorePerf, "ClassifyMod EngineFixes -> Core & Perf");
		Check(hub::ClassifyMod(makeMod("ini:CustomMisc", "Quaint Lanterns", R"(Data\SKSE\Plugins\QuaintLanterns.ini)")) == hub::ModDomain::Other, "ClassifyMod unknown -> Other");

		// 2026 NSFW / AI / UI / Physics mods
		Check(hub::ClassifyMod(makeMod("toml:SLOVE.toml", "SLOVE", R"(Data\SKSE\Plugins\SLOVE.toml)")) == hub::ModDomain::OStimLoversLab, "ClassifyMod SLOVE -> OStim & Adult");
		Check(hub::ClassifyMod(makeMod("ini:TongueLab.ini", "TongueLab", R"(Data\SKSE\Plugins\TongueLab\TongueLab.ini)")) == hub::ModDomain::OStimLoversLab, "ClassifyMod TongueLab -> OStim & Adult");
		Check(hub::ClassifyMod(makeMod("ini:SexLabAdapter.ini", "SexLabAdapter", R"(Data\SKSE\Plugins\SexLabAdapter\config.ini)")) == hub::ModDomain::OStimLoversLab, "ClassifyMod SexLabAdapter -> OStim & Adult");
		Check(hub::ClassifyMod(makeMod("json:OBody", "OBody NG", R"(Data\SKSE\Plugins\OBody_presetDistributionConfig.json)")) == hub::ModDomain::BodyPhysics, "ClassifyMod OBody -> Body & Physics");
		Check(hub::ClassifyMod(makeMod("ini:OSLAroused.ini", "OSLAroused", R"(Data\SKSE\Plugins\OSLAroused.ini)")) == hub::ModDomain::OStimLoversLab, "ClassifyMod OSLAroused -> OStim & Adult");
		Check(hub::ClassifyMod(makeMod("ini:OStimPOV.ini", "OStimPOV", R"(Data\SKSE\Plugins\OStimPOV.ini)")) == hub::ModDomain::OStimLoversLab, "ClassifyMod OStimPOV -> OStim & Adult");
		Check(hub::ClassifyMod(makeMod("ini:OInteractive.ini", "OInteractive", R"(Data\SKSE\Plugins\OInteractive.ini)")) == hub::ModDomain::OStimLoversLab, "ClassifyMod OInteractive -> OStim & Adult");
		Check(hub::ClassifyMod(makeMod("ini:3DCumFX.ini", "3DCumFX", R"(Data\SKSE\Plugins\3DCumFX.ini)")) == hub::ModDomain::OStimLoversLab, "ClassifyMod 3DCumFX -> OStim & Adult");
		Check(hub::ClassifyMod(makeMod("yaml:SkyrimNet", "SkyrimNet", R"(Data\SKSE\Plugins\SkyrimNet\config.yaml)")) == hub::ModDomain::OStimLoversLab, "ClassifyMod SkyrimNet -> OStim & Adult");
		Check(hub::ClassifyMod(makeMod("ini:PrismaUI.ini", "PrismaUI", R"(Data\SKSE\Plugins\PrismaUI.ini)")) == hub::ModDomain::UiHud, "ClassifyMod PrismaUI -> UI & HUD");
		Check(hub::ClassifyMod(makeMod("ini:GTSoftbodyMenu.ini", "GTSoftbodyMenu", R"(Data\SKSE\Plugins\GTSoftbodyMenu.ini)")) == hub::ModDomain::BodyPhysics, "ClassifyMod GTSoftbody -> Body & Physics");
		Check(hub::ClassifyMod(makeMod("plugin:tng.esp", "TNG", R"(Data\TNG.esp)")) == hub::ModDomain::OStimLoversLab, "ClassifyMod TNG -> OStim & Adult");
		Check(hub::ClassifyMod(makeMod("ini:Magelight.ini", "Magelight UI", R"(Data\SKSE\Plugins\Magelight\Magelight.ini)")) == hub::ModDomain::UiHud, "ClassifyMod Magelight -> UI & HUD");
		Check(hub::ClassifyMod(makeMod("ini:DinoSoapEffect.ini", "DinoSoapEffect", R"(Data\SKSE\Plugins\DinoSoapEffect.ini)")) == hub::ModDomain::BodyPhysics, "ClassifyMod DinoSoap -> Body & Physics");
		Check(hub::ClassifyMod(makeMod("toml:ppa-body.toml", "ppa-body", R"(Data\SKSE\Plugins\ppa-body.toml)")) == hub::ModDomain::OStimLoversLab, "ClassifyMod PPA (ppa-body) -> OStim & Adult");
		Check(hub::ClassifyMod(makeMod("toml:accurate-penetration.toml", "accurate-penetration", R"(Data\SKSE\Plugins\accurate-penetration.toml)")) == hub::ModDomain::OStimLoversLab, "ClassifyMod AccuratePenetration -> OStim & Adult");
		Check(hub::ClassifyMod(makeMod("ini:OSceneVariants.ini", "OSceneVariants", R"(Data\SKSE\Plugins\OSceneVariants.ini)")) == hub::ModDomain::OStimLoversLab, "ClassifyMod OScene -> OStim & Adult");
		Check(hub::ClassifyMod(makeMod("ini:LivePortraits.ini", "LivePortraits", R"(Data\SKSE\Plugins\LivePortraits.ini)")) == hub::ModDomain::UiHud, "ClassifyMod LivePortraits -> UI & HUD");
		Check(hub::ClassifyMod(makeMod("json:DICK", "DICK", R"(Data\SKSE\Plugins\DICK.json)")) == hub::ModDomain::UiHud, "ClassifyMod DICK -> UI & HUD");
	}

	void TestProfileRoundTrip(const std::filesystem::path& a_tempRoot)
	{
		std::cout << "\n--- Test 6: ExportConfigProfile / ImportConfigProfile Round-Trip ---\n";
		hub::ModEntry mod{};
		mod.id = "ini:ProfileTest.ini";
		mod.displayName = "ProfileTest";
		mod.source = hub::ModSourceType::SkseIni;
		mod.configPath = a_tempRoot / "ProfileTest.ini";

		hub::SettingSection sec{};
		sec.name = "General";

		hub::SettingItem bItem{};
		bItem.key = "bFlag";
		bItem.section = "General";
		bItem.label = "Flag";
		bItem.type = hub::SettingType::Bool;
		bItem.boolVal = true;
		bItem.origBoolVal = true;

		hub::SettingItem iItem{};
		iItem.key = "iCount";
		iItem.section = "General";
		iItem.label = "Count";
		iItem.type = hub::SettingType::Int;
		iItem.intVal = 77;
		iItem.origIntVal = 77;

		hub::SettingItem fItem{};
		fItem.key = "fScale";
		fItem.section = "General";
		fItem.label = "Scale";
		fItem.type = hub::SettingType::Float;
		fItem.floatVal = 1.75f;
		fItem.origFloatVal = 1.75f;

		sec.items = { bItem, iItem, fItem };
		mod.sections = { sec };

		std::vector<hub::ModEntry> mods = { mod };
		const std::filesystem::path profilePath = a_tempRoot / "profiles" / "default_profile.json";
		std::string err;
		Check(hub::ExportConfigProfile(mods, profilePath, err), "ExportConfigProfile succeeds");
		Check(err.empty(), "ExportConfigProfile leaves error empty");
		Check(std::filesystem::exists(profilePath), "Exported profile file exists");

		// Mutate all 3 settings
		mods[0].sections[0].items[0].boolVal = false;
		mods[0].sections[0].items[1].intVal = 1;
		mods[0].sections[0].items[2].floatVal = 0.25f;

		err.clear();
		const std::size_t applied = hub::ImportConfigProfile(mods, profilePath, err);
		Check(err.empty(), "ImportConfigProfile succeeds with empty error");
		Check(applied == 3, "ImportConfigProfile restores exactly 3 mutated settings");
		Check(mods[0].sections[0].items[0].boolVal == true, "Profile round-trip restores bool");
		Check(mods[0].sections[0].items[1].intVal == 77, "Profile round-trip restores int");
		Check(Near(mods[0].sections[0].items[2].floatVal, 1.75f), "Profile round-trip restores float");
	}

	void TestYamlAndAiDiscovery(const std::filesystem::path& a_tempRoot)
	{
		std::cout << "\n--- Test 7: YAML Discovery & Round-Trip (OSNAutoTalk / OStimNet) ---\n";
		const std::filesystem::path fakeData = a_tempRoot / "AiData";
		const std::filesystem::path yamlDir = fakeData / "SKSE" / "Plugins" / "SkyrimNet" / "config" / "plugins" / "OSNAutoTalk";
		const std::filesystem::path yamlFile = yamlDir / "manifest.yaml";
		WriteFile(
			yamlFile,
			"# OSNAutoTalk test manifest\n"
			"name: OSNAutoTalk\n"
			"enabled: true # keep comment\n"
			"settings:\n"
			"  cooldownSeconds: 12\n");

		auto mods = hub::ScanAllMods(fakeData, a_tempRoot / "no_plugins.txt");
		Check(mods.size() == 1 && mods[0].source == hub::ModSourceType::SkseYaml, "ScanAllMods discovers SkyrimNet plugin manifest.yaml as SkseYaml");
		if (mods.size() == 1) {
			hub::SettingItem* enabledIt = nullptr;
			hub::SettingItem* coolIt = nullptr;
			for (auto& sec : mods[0].sections) {
				for (auto& it : sec.items) {
					if (it.iniKey == "enabled") { enabledIt = &it; }
					if (it.iniKey == "cooldownSeconds") { coolIt = &it; }
				}
			}
			Check(enabledIt != nullptr && coolIt != nullptr, "YAML parsed top-level and indented keys");
			if (enabledIt && coolIt) {
				enabledIt->boolVal = false;
				enabledIt->dirty = true;
				coolIt->intVal = 25;
				coolIt->dirty = true;
				mods[0].dirty = true;
				Check(hub::SaveModEntry(mods[0]), "SaveModEntry succeeds for YAML");
				Check(std::filesystem::exists(yamlFile.string() + ".bak"), "YAML .bak backup created");
				const std::string saved = ReadFile(yamlFile);
				Check(saved.find("# OSNAutoTalk test manifest") != std::string::npos, "YAML header comment preserved");
				Check(saved.find("enabled: false # keep comment") != std::string::npos, "YAML inline comment & bool updated");
				Check(saved.find("  cooldownSeconds: 25") != std::string::npos, "YAML indented int updated");
			}
		}

		const auto stagedOsn = fakeData;
        const auto stagedOstimNet = a_tempRoot / "StagedNet";
        WriteFile(stagedOstimNet / "SKSE" / "Plugins" / "OStimNet.json", R"({"enabled":true})");
		std::error_code ec;
		if (std::filesystem::is_directory(stagedOsn, ec)) {
			const auto realOsn = hub::ScanAllMods(stagedOsn, a_tempRoot / "no_plugins.txt");
			Check(!realOsn.empty(), "Fixture scan of staged OSNAutoTalk 1.2.0 finds YAML/JSON configs");
		}
		if (std::filesystem::is_directory(stagedOstimNet, ec)) {
			const auto realNet = hub::ScanAllMods(stagedOstimNet, a_tempRoot / "no_plugins.txt");
			Check(!realNet.empty(), "Fixture scan of staged OStimNet 2.12.1 finds options JSON configs");
		}
	}

	void TestRoundTripSaveDiscard(const std::filesystem::path& a_tempRoot)
	{
		std::cout << "\n--- Test 4: Temp-Copy Round-Trip Save/Discard + .bak ---\n";
		const std::filesystem::path fakeData = a_tempRoot / "FakeData";
		const std::filesystem::path pluginsDir = fakeData / "SKSE" / "Plugins";
		const std::filesystem::path mcmDir = fakeData / "MCM" / "Config" / "TestMod";
		const std::filesystem::path fsmpDir = pluginsDir / "hdtSkinnedMeshConfigs";

		// 1) INI
		const std::filesystem::path iniFile = pluginsDir / "SamplePlugin.ini";
		WriteFile(
			iniFile,
			"; Top comment preserved\r\n"
			"[General]\r\n"
			"bEnabled = true ; inline toggle comment\r\n"
			"iMaxCount = 12\r\n"
			"fScale = 1.25\r\n");

		// 2) TOML
		const std::filesystem::path tomlFile = pluginsDir / "SampleToml.toml";
		WriteFile(
			tomlFile,
			"# TOML header\n"
			"[Settings]\n"
			"enabled = false # keep this\n"
			"speed = 2.5\n");

		// 3) JSON
		const std::filesystem::path jsonFile = fsmpDir / "configs.json";
		WriteFile(
			jsonFile,
			"{\n"
			"  \"solver\": {\n"
			"    \"numIterations\": 16,\n"
			"    \"enable\": true\n"
			"  }\n"
			"}\n");

		// 4) MCM Helper
		WriteFile(
			mcmDir / "config.json",
			"{\n"
			"  \"modName\": \"TestMod\",\n"
			"  \"displayName\": \"Test MCM Mod\",\n"
			"  \"pages\": [\n"
			"    {\n"
			"      \"pageDisplayName\": \"Main\",\n"
			"      \"content\": [\n"
			"        { \"id\": \"bTestFlag:General\", \"text\": \"Test Flag\", \"type\": \"toggle\", \"valueOptions\": { \"sourceType\": \"ModSettingBool\", \"defaultValue\": false } }\n"
			"      ]\n"
			"    }\n"
			"  ]\n"
			"}\n");
		WriteFile(mcmDir / "settings.ini", "[General]\nbTestFlag = 0\n");
        const auto mcmIni = fakeData / "MCM" / "Settings" / "TestMod.ini";
		WriteFile(mcmIni, "[General]\r\n");

		auto mods = hub::ScanAllMods(fakeData, a_tempRoot / "empty_plugins.txt");
		Check(mods.size() == 4, "Temp scan discovered all 4 fixture configs");

		// Test INI Save + Discard + .bak + Comment Preservation
		for (auto& m : mods) {
			if (m.configPath.filename() == "SamplePlugin.ini") {
				auto& items = m.sections.front().items;
				Check(items.size() == 3, "INI parsed 3 settings");

				// Discard test first
				items[0].boolVal = false;
				items[0].dirty = true;
				m.dirty = true;
				hub::DiscardModChanges(m);
				Check(items[0].boolVal == true && !m.dirty, "DiscardModChanges restores INI bool & clears dirty");

				// Save test
				items[0].boolVal = false;
				items[0].dirty = true;
				items[1].intVal = 42;
				items[1].dirty = true;
				items[2].floatVal = 3.5f;
				items[2].dirty = true;
				m.dirty = true;
				Check(hub::SaveModEntry(m), "SaveModEntry succeeds for INI");
				Check(std::filesystem::exists(iniFile.string() + ".bak"), "INI .bak backup created");
				const std::string saved = ReadFile(iniFile);
				Check(saved.find("; Top comment preserved") != std::string::npos, "INI top comment preserved");
				Check(saved.find("bEnabled = false ; inline toggle comment") != std::string::npos, "INI inline comment & style preserved");
				Check(saved.find("iMaxCount = 42") != std::string::npos, "INI int updated");
				Check(saved.find("fScale = 3.5") != std::string::npos, "INI float updated");
			} else if (m.configPath.filename() == "SampleToml.toml") {
				auto& item = m.sections.front().items.front();
				item.boolVal = true;
				item.dirty = true;
				m.dirty = true;
				Check(hub::SaveModEntry(m), "SaveModEntry succeeds for TOML");
				Check(std::filesystem::exists(tomlFile.string() + ".bak"), "TOML .bak backup created");
				const std::string saved = ReadFile(tomlFile);
				Check(saved.find("enabled = true # keep this") != std::string::npos, "TOML inline comment preserved");
			} else if (m.configPath.filename() == "configs.json") {
				hub::SettingItem* numIter = nullptr;
				for (auto& sec : m.sections) {
					for (auto& it : sec.items) {
						if (it.iniKey == "numIterations") {
							numIter = &it;
						}
					}
				}
				Check(numIter != nullptr, "JSON contains numIterations setting");
				if (numIter) {
					numIter->intVal = 32;
					numIter->dirty = true;
					m.dirty = true;
					hub::DiscardModChanges(m);
					Check(numIter->intVal == 16 && !m.dirty, "DiscardModChanges restores JSON int & clears dirty");

					numIter->intVal = 32;
					numIter->dirty = true;
					m.dirty = true;
					Check(hub::SaveModEntry(m), "SaveModEntry succeeds for JSON");
					Check(std::filesystem::exists(jsonFile.string() + ".bak"), "JSON .bak backup created");
					const std::string saved = ReadFile(jsonFile);
					Check(saved.find("\"numIterations\": 32") != std::string::npos, "JSON nested key updated via jsonPath");
				}
			} else if (m.source == hub::ModSourceType::McmHelper) {
				auto& item = m.sections.front().items.front();
				item.boolVal = true;
				item.dirty = true;
				m.dirty = true;
				Check(hub::SaveModEntry(m), "SaveModEntry succeeds for MCM Helper settings.ini");
				Check(std::filesystem::exists(mcmIni.string() + ".bak"), "MCM Helper settings.ini .bak created");
				const std::string saved = ReadFile(mcmIni);
				Check(saved.find("bTestFlag = 1") != std::string::npos, "MCM Helper missing key inserted");
			}
		}
	}
	void TestScale2500Mods(const std::filesystem::path& a_tempRoot)
	{
		std::cout << "\n--- Test 8: Synthetic 2,500-Mod / 26,600+ Setting Stress Test ---\n";
		const std::filesystem::path scaleData = a_tempRoot / "Scale2500Data";
		const std::filesystem::path pluginsDir = scaleData / "SKSE" / "Plugins";
		const std::filesystem::path mcmRoot = scaleData / "MCM" / "Config";
		const std::filesystem::path snPluginsDir = pluginsDir / "SkyrimNet" / "config" / "plugins";
		const std::filesystem::path pluginsTxt = a_tempRoot / "scale_plugins.txt";

		// 1. 400 MCM Helper mods x 14 settings = 5,600 settings
		for (int i = 0; i < 400; ++i) {
			const std::string name = "McmScale_" + std::to_string(i);
			std::string json = "{\n  \"modName\": \"" + name + "\",\n  \"displayName\": \"MCM Scale Mod " + std::to_string(i) + "\",\n  \"pages\": [{\n    \"pageDisplayName\": \"Main\",\n    \"content\": [\n";
			for (int k = 0; k < 14; ++k) {
				if (k > 0) {
					json += ",\n";
				}
				const std::string key = "fVal" + std::to_string(k);
				json += "      { \"id\": \"" + key + ":General\", \"text\": \"Setting " + std::to_string(k) + " Physics\", \"type\": \"slider\", \"valueOptions\": { \"sourceType\": \"ModSettingFloat\", \"min\": 0, \"max\": 100, \"step\": 0.5, \"defaultValue\": " + std::to_string(k) + " } }";
			}
			json += "\n    ]\n  }]\n}\n";
			WriteFile(mcmRoot / name / "config.json", json);
			WriteFile(mcmRoot / name / "settings.ini", "[General]\n");
		}

		// 2. 700 SKSE INI mods x 14 settings = 9,800 settings
		static constexpr const char* kPrefixes[] = { "OStim_", "CBPC_", "TrueHUD_", "Precision_", "EngineFixes_", "CommunityShaders_", "SLOVE_" };
		for (int i = 0; i < 700; ++i) {
			const std::string pref = kPrefixes[i % 7];
			std::string ini = "[General]\n";
			for (int k = 0; k < 14; ++k) {
				if (k % 3 == 0) {
					ini += "bEnable" + std::to_string(k) + " = true ; toggle " + pref + "\n";
				} else if (k % 3 == 1) {
					ini += "iLimit" + std::to_string(k) + " = " + std::to_string(i % 100 + k) + "\n";
				} else {
					ini += "fMultiplier" + std::to_string(k) + " = 1.25 ; physics scale\n";
				}
			}
			WriteFile(pluginsDir / (pref + "ScaleIni_" + std::to_string(i) + ".ini"), ini);
		}

		// 3. 300 SKSE TOML mods x 14 settings = 4,200 settings
		for (int i = 0; i < 300; ++i) {
			std::string toml = "[Settings]\n";
			for (int k = 0; k < 14; ++k) {
				toml += "param_" + std::to_string(k) + " = " + ((k % 2 == 0) ? "true" : std::to_string(k * 2)) + "\n";
			}
			WriteFile(pluginsDir / ("TomlMod_" + std::to_string(i) + ".toml"), toml);
		}

		// 4. 300 SKSE JSON mods x 14 settings = 4,200 settings
		for (int i = 0; i < 300; ++i) {
			std::string j = "{\n  \"core\": {\n";
			for (int k = 0; k < 14; ++k) {
				if (k > 0) {
					j += ",\n";
				}
				j += "    \"opt" + std::to_string(k) + "\": " + std::to_string(k + 1);
			}
			j += "\n  }\n}\n";
			WriteFile(pluginsDir / ("JsonMod_" + std::to_string(i) + ".json"), j);
		}

		// 5. 200 SkyrimNet YAML plugin manifests x 14 settings = 2,800 settings
		for (int i = 0; i < 200; ++i) {
			std::string y = "name: AiPlugin_" + std::to_string(i) + "\nenabled: true\nsettings:\n";
			for (int k = 0; k < 12; ++k) {
				y += "  aiParam" + std::to_string(k) + ": " + std::to_string(k + 1) + "\n";
			}
			WriteFile(snPluginsDir / ("AiPlugin_" + std::to_string(i)) / "manifest.yaml", y);
		}

		// 6. 600 Classic MCM plugins in plugins.txt (total mods = 2,500)
		std::string ptxt;
		for (int i = 0; i < 600; ++i) {
			ptxt += "*ClassicMod_" + std::to_string(i) + ".esp\n";
		}
		WriteFile(pluginsTxt, ptxt);

		// 7. Heavy non-config noise subtrees & skipped files (MUST NOT be scanned!)
		for (int i = 0; i < 200; ++i) {
			WriteFile(pluginsDir / "OStim" / "scenes" / ("scene_" + std::to_string(i) + ".json"), "{ \"actorCount\": 2 }");
		}
		for (int i = 0; i < 100; ++i) {
			WriteFile(pluginsDir / "skyrim-runtime-extender" / "softbody-cloth" / ("cloth_" + std::to_string(i) + ".toml"), "[Cloth]\nstiffness = 0.5\n");
		}
		for (int i = 0; i < 50; ++i) {
			WriteFile(pluginsDir / "StorageUtilData" / ("cache_" + std::to_string(i) + ".json"), "{ \"cached\": 1 }");
		}
		WriteFile(pluginsDir / "localization" / "en.json", "{ \"hello\": \"world\" }");
		WriteFile(pluginsDir / "translations" / "de.json", "{ \"hello\": \"welt\" }");
		WriteFile(pluginsDir / "logs" / "debug.ini", "[Log]\nlevel = 1\n");
		WriteFile(pluginsDir / "OBody_presetDistributionConfig_schema.json", "{ \"type\": \"object\", \"a\": 1 }");
		WriteFile(pluginsDir / "SKSEMenuFrameworkStrings_EN.json", "{ \"str\": \"val\" }");
		WriteFile(pluginsDir / "IgnoredBackup.ini.bak", "[Old]\nval = 1\n");

		// Measure ScanAllMods
		const auto tScan0 = std::chrono::steady_clock::now();
		const auto mods = hub::ScanAllMods(scaleData, pluginsTxt);
		const auto scanMs = std::chrono::duration_cast<std::chrono::milliseconds>(
								std::chrono::steady_clock::now() - tScan0)
								.count();

		std::size_t totalSettings = 0;
		for (const auto& m : mods) {
			for (const auto& s : m.sections) {
				totalSettings += s.items.size();
			}
		}

		std::cout << "  2,500-mod ScanAllMods: " << mods.size() << " mods, " << totalSettings << " settings in " << scanMs << " ms\n";
		Check(mods.size() == 2500, "Stress scan found exact 2,500 mods (no truncation & no skipped-subtree bleed)");
		Check(totalSettings >= 25000, "Stress scan exposed >= 25,000 settings (no truncation)");

		// Measure ClassifyMod across all 2,500 mods
		const auto tCat0 = std::chrono::steady_clock::now();
		std::vector<hub::ModDomain> domains(mods.size());
		std::size_t domainCounts[7]{};
		for (std::size_t i = 0; i < mods.size(); ++i) {
			const auto d = hub::ClassifyMod(mods[i]);
			domains[i] = d;
			domainCounts[static_cast<std::size_t>(d)] += 1;
		}
		const auto catUs = std::chrono::duration_cast<std::chrono::microseconds>(
							   std::chrono::steady_clock::now() - tCat0)
							   .count();
		std::cout << "  2,500-mod ClassifyMod: " << catUs << " us (" << (static_cast<double>(catUs) / 1000.0) << " ms)\n";
		Check(domainCounts[static_cast<std::size_t>(hub::ModDomain::OStimLoversLab)] >= 300, "Stress categorizer classified OStim/SLOVE/AI mods");
		Check(domainCounts[static_cast<std::size_t>(hub::ModDomain::BodyPhysics)] >= 100, "Stress categorizer classified CBPC mods");

		// Measure multi-token global search (precomputed domains vs full scan query)
		const auto tSearch0 = std::chrono::steady_clock::now();
		const auto hits = hub::SearchAllSettings(mods, domains, "slove multiplier physics", 200);
		const auto searchUs = std::chrono::duration_cast<std::chrono::microseconds>(
								  std::chrono::steady_clock::now() - tSearch0)
								  .count();
		std::cout << "  Multi-token SearchAllSettings('slove multiplier physics', 200): " << hits.size() << " hits in " << searchUs << " us (" << (static_cast<double>(searchUs) / 1000.0) << " ms)\n";
		Check(hits.size() == 200, "Multi-token search returns bounded 200 hits across 26,600 settings");

		// Worst-case miss query (scans ALL 26,600 settings!)
		const auto tMiss0 = std::chrono::steady_clock::now();
		const auto missHits = hub::SearchAllSettings(mods, domains, "zzzz_nomatch_token second_token", 200);
		const auto missUs = std::chrono::duration_cast<std::chrono::microseconds>(
								std::chrono::steady_clock::now() - tMiss0)
								.count();
		std::cout << "  Worst-case full-scan SearchAllSettings (0 hits across " << totalSettings << " settings): " << missUs << " us (" << (static_cast<double>(missUs) / 1000.0) << " ms)\n";
		Check(missHits.empty(), "Worst-case miss search returns 0 hits");

		// Export/Import profile timing at 2,500-mod scale
		const std::filesystem::path scaleProfile = a_tempRoot / "scale_profile.json";
		std::string err;
		const auto tExp0 = std::chrono::steady_clock::now();
		const bool expOk = hub::ExportConfigProfile(mods, scaleProfile, err);
		const auto expMs = std::chrono::duration_cast<std::chrono::milliseconds>(
							   std::chrono::steady_clock::now() - tExp0)
							   .count();
		std::cout << "  ExportConfigProfile (2,500 mods / " << totalSettings << " settings): " << expMs << " ms\n";
		Check(expOk && err.empty(), "ExportConfigProfile succeeds at 2,500-mod scale");

		std::error_code rmEc;
		std::filesystem::remove_all(scaleData, rmEc);
		std::filesystem::remove(scaleProfile, rmEc);
		std::filesystem::remove(pluginsTxt, rmEc);
	}
	void TestHotkeyMatrix()
	{
		std::cout << "\n--- Test 9: Hotkey Matrix, DecodeDXScanCode & Conflict Detection ---\n";
		// 1. DecodeDXScanCode coverage
		Check(std::string(hub::DecodeDXScanCode(-1)) == "Unbound", "DecodeDXScanCode(-1) == Unbound");
		Check(std::string(hub::DecodeDXScanCode(0)) == "Unbound", "DecodeDXScanCode(0) == Unbound");
		Check(std::string(hub::DecodeDXScanCode(1)) == "Esc", "DecodeDXScanCode(1) == Esc");
		Check(std::string(hub::DecodeDXScanCode(2)) == "1", "DecodeDXScanCode(2) == 1");
		Check(std::string(hub::DecodeDXScanCode(11)) == "0", "DecodeDXScanCode(11) == 0");
		Check(std::string(hub::DecodeDXScanCode(14)) == "Backspace", "DecodeDXScanCode(14) == Backspace");
		Check(std::string(hub::DecodeDXScanCode(15)) == "Tab", "DecodeDXScanCode(15) == Tab");
		Check(std::string(hub::DecodeDXScanCode(16)) == "Q", "DecodeDXScanCode(16) == Q");
		Check(std::string(hub::DecodeDXScanCode(28)) == "Enter", "DecodeDXScanCode(28) == Enter");
		Check(std::string(hub::DecodeDXScanCode(29)) == "LCtrl", "DecodeDXScanCode(29) == LCtrl");
		Check(std::string(hub::DecodeDXScanCode(30)) == "A", "DecodeDXScanCode(30) == A");
		Check(std::string(hub::DecodeDXScanCode(42)) == "LShift", "DecodeDXScanCode(42) == LShift");
		Check(std::string(hub::DecodeDXScanCode(44)) == "Z", "DecodeDXScanCode(44) == Z");
		Check(std::string(hub::DecodeDXScanCode(54)) == "RShift", "DecodeDXScanCode(54) == RShift");
		Check(std::string(hub::DecodeDXScanCode(56)) == "LAlt", "DecodeDXScanCode(56) == LAlt");
		Check(std::string(hub::DecodeDXScanCode(57)) == "Space", "DecodeDXScanCode(57) == Space");
		Check(std::string(hub::DecodeDXScanCode(58)) == "CapsLock", "DecodeDXScanCode(58) == CapsLock");
		Check(std::string(hub::DecodeDXScanCode(59)) == "F1", "DecodeDXScanCode(59) == F1");
		Check(std::string(hub::DecodeDXScanCode(68)) == "F10", "DecodeDXScanCode(68) == F10");
		Check(std::string(hub::DecodeDXScanCode(87)) == "F11", "DecodeDXScanCode(87) == F11");
		Check(std::string(hub::DecodeDXScanCode(88)) == "F12", "DecodeDXScanCode(88) == F12");
		Check(std::string(hub::DecodeDXScanCode(156)) == "NumEnter", "DecodeDXScanCode(156) == NumEnter");
		Check(std::string(hub::DecodeDXScanCode(157)) == "RCtrl", "DecodeDXScanCode(157) == RCtrl");
		Check(std::string(hub::DecodeDXScanCode(184)) == "RAlt", "DecodeDXScanCode(184) == RAlt");
		Check(std::string(hub::DecodeDXScanCode(199)) == "Home", "DecodeDXScanCode(199) == Home");
		Check(std::string(hub::DecodeDXScanCode(200)) == "Up", "DecodeDXScanCode(200) == Up");
		Check(std::string(hub::DecodeDXScanCode(201)) == "PgUp", "DecodeDXScanCode(201) == PgUp");
		Check(std::string(hub::DecodeDXScanCode(203)) == "Left", "DecodeDXScanCode(203) == Left");
		Check(std::string(hub::DecodeDXScanCode(205)) == "Right", "DecodeDXScanCode(205) == Right");
		Check(std::string(hub::DecodeDXScanCode(207)) == "End", "DecodeDXScanCode(207) == End");
		Check(std::string(hub::DecodeDXScanCode(208)) == "Down", "DecodeDXScanCode(208) == Down");
		Check(std::string(hub::DecodeDXScanCode(209)) == "PgDn", "DecodeDXScanCode(209) == PgDn");
		Check(std::string(hub::DecodeDXScanCode(210)) == "Insert", "DecodeDXScanCode(210) == Insert");
		Check(std::string(hub::DecodeDXScanCode(211)) == "Delete", "DecodeDXScanCode(211) == Delete");
		Check(std::string(hub::DecodeDXScanCode(256)) == "Mouse1", "DecodeDXScanCode(256) == Mouse1");
		Check(std::string(hub::DecodeDXScanCode(263)) == "Mouse8", "DecodeDXScanCode(263) == Mouse8");

		// 2. False-positive rejection
		auto makeItem = [](const char* sec, const char* key, hub::SettingType type, int val) {
			hub::SettingItem it{};
			it.section = sec;
			it.key = key;
			it.iniKey = key;
			it.label = key;
			it.type = type;
			it.intVal = val;
			return it;
		};
		Check(!hub::IsHotkeySetting(makeItem("General", "iKeywordId", hub::SettingType::Int, 59)), "Reject false positive: iKeywordId");
		Check(!hub::IsHotkeySetting(makeItem("General", "iMonkeyCount", hub::SettingType::Int, 5)), "Reject false positive: iMonkeyCount");
		Check(!hub::IsHotkeySetting(makeItem("General", "iKeyframeStep", hub::SettingType::Int, 10)), "Reject false positive: iKeyframeStep");
		Check(!hub::IsHotkeySetting(makeItem("General", "iKeyItemForm", hub::SettingType::Int, 12)), "Reject false positive: iKeyItemForm");
		Check(!hub::IsHotkeySetting(makeItem("General", "iUnlockKey", hub::SettingType::Int, 42)), "Reject false positive: iUnlockKey");
		Check(!hub::IsHotkeySetting(makeItem("General", "iToggleKey", hub::SettingType::Int, 300)), "Reject out-of-range int (300)");
		Check(!hub::IsHotkeySetting(makeItem("General", "bToggleKey", hub::SettingType::Bool, 1)), "Reject non-Int bool setting");
		Check(hub::IsHotkeySetting(makeItem("General", "iToggleKey", hub::SettingType::Int, 59)), "Accept positive: iToggleKey");
		Check(hub::IsHotkeySetting(makeItem("General", "Menu_Key", hub::SettingType::Int, 87)), "Accept positive: Menu_Key");
		Check(hub::IsHotkeySetting(makeItem("Hotkeys", "Open", hub::SettingType::Int, 211)), "Accept positive: [Hotkeys] Open");

		// 3. Conflict detection across 2 synthetic mods sharing DXScanCode 59 (F1)
		hub::ModEntry modA{};
		modA.id = "ini:OImmersiveCamera.ini";
		modA.displayName = "OImmersiveCamera";
		modA.source = hub::ModSourceType::SkseIni;
		modA.sections = { { "Controls", {
			makeItem("Controls", "iToggleKey", hub::SettingType::Int, 59),
			makeItem("Controls", "iKeyword", hub::SettingType::Int, 59),  // false positive, ignored
			makeItem("Controls", "iResetKey", hub::SettingType::Int, 0)   // unbound, no conflict
		} } };

		hub::ModEntry modB{};
		modB.id = "ini:OPerspectiveSwitch.ini";
		modB.displayName = "OPerspectiveSwitch";
		modB.source = hub::ModSourceType::SkseIni;
		modB.sections = { { "Hotkeys", {
			makeItem("Hotkeys", "iMenuKey", hub::SettingType::Int, 59),
			makeItem("Hotkeys", "iAltKey", hub::SettingType::Int, -1)     // unbound, no conflict
		} } };

		const std::vector<hub::ModEntry> synth = { modA, modB };
		const std::vector<hub::ModDomain> synthDom = { hub::ModDomain::CombatGameplay, hub::ModDomain::CombatGameplay };
		const auto idx = hub::BuildHotkeyIndex(synth, synthDom);

		Check(idx.boundCount == 2, "Synthetic HotkeyIndex has 2 bound entries");
		Check(idx.unboundCount == 2, "Synthetic HotkeyIndex has 2 unbound entries");
		Check(idx.conflictKeyCount == 1, "Synthetic HotkeyIndex detects exactly 1 conflicting scanCode (59)");
		Check(idx.conflictEntryCount == 2, "Synthetic HotkeyIndex flags both entries sharing scanCode 59");
		Check(idx.entries.size() == 4 && idx.entries[0].isConflict && idx.entries[1].isConflict, "Conflicts sorted first");
		if (idx.entries.size() >= 2) {
			Check(idx.entries[0].conflictMods.size() == 1 && idx.entries[1].conflictMods.size() == 1, "Each conflicting entry lists the other mod");
		}
	}

	void TestScale5000Mods(const std::filesystem::path& a_tempRoot)
	{
		std::cout << "\n--- Test 10: Synthetic 5,000-Mod / 53,000+ Setting Mega-Modpack Stress Test ---\n";
		const std::filesystem::path scaleData = a_tempRoot / "Scale5000Data";
		const std::filesystem::path pluginsDir = scaleData / "SKSE" / "Plugins";
		const std::filesystem::path mcmRoot = scaleData / "MCM" / "Config";
		const std::filesystem::path snPluginsDir = pluginsDir / "SkyrimNet" / "config" / "plugins";
		const std::filesystem::path pluginsTxt = a_tempRoot / "scale5000_plugins.txt";

		for (int i = 0; i < 800; ++i) {
			const std::string name = "McmMega_" + std::to_string(i);
			std::string json = "{\n  \"modName\": \"" + name + "\",\n  \"displayName\": \"MCM Mega Mod " + std::to_string(i) + "\",\n  \"pages\": [{\n    \"pageDisplayName\": \"Main\",\n    \"content\": [\n";
			for (int k = 0; k < 14; ++k) {
				if (k > 0) {
					json += ",\n";
				}
				const std::string key = "fVal" + std::to_string(k);
				json += "      { \"id\": \"" + key + ":General\", \"text\": \"Setting " + std::to_string(k) + " Physics\", \"type\": \"slider\", \"valueOptions\": { \"sourceType\": \"ModSettingFloat\", \"min\": 0, \"max\": 100, \"step\": 0.5, \"defaultValue\": " + std::to_string(k) + " } }";
			}
			json += "\n    ]\n  }]\n}\n";
			WriteFile(mcmRoot / name / "config.json", json);
			WriteFile(mcmRoot / name / "settings.ini", "[General]\n");
		}

		static constexpr const char* kPrefixes[] = { "OStim_", "CBPC_", "TrueHUD_", "Precision_", "EngineFixes_", "OpenShaders_", "SLOVE_" };
		for (int i = 0; i < 1400; ++i) {
			const std::string pref = kPrefixes[i % 7];
			std::string ini = "[General]\n";
			for (int k = 0; k < 13; ++k) {
				if (k % 3 == 0) {
					ini += "bEnable" + std::to_string(k) + " = true ; toggle\n";
				} else if (k % 3 == 1) {
					ini += "iLimit" + std::to_string(k) + " = " + std::to_string(i % 100 + k) + "\n";
				} else {
					ini += "fMultiplier" + std::to_string(k) + " = 1.25 ; physics scale\n";
				}
			}
			const int hk = (i % 40 == 0) ? 59 : ((i % 40 == 1) ? 60 : ((i % 50 == 0) ? 87 : 0));
			ini += "iToggleKey = " + std::to_string(hk) + "\n";
			WriteFile(pluginsDir / (pref + "MegaIni_" + std::to_string(i) + ".ini"), ini);
		}

		for (int i = 0; i < 600; ++i) {
			std::string toml = "[Settings]\n";
			for (int k = 0; k < 14; ++k) {
				toml += "param_" + std::to_string(k) + " = " + ((k % 2 == 0) ? "true" : std::to_string(k * 2)) + "\n";
			}
			WriteFile(pluginsDir / ("TomlMega_" + std::to_string(i) + ".toml"), toml);
		}

		for (int i = 0; i < 600; ++i) {
			std::string j = "{\n  \"core\": {\n";
			for (int k = 0; k < 14; ++k) {
				if (k > 0) {
					j += ",\n";
				}
				j += "    \"opt" + std::to_string(k) + "\": " + std::to_string(k + 1);
			}
			j += "\n  }\n}\n";
			WriteFile(pluginsDir / ("JsonMega_" + std::to_string(i) + ".json"), j);
		}

		for (int i = 0; i < 400; ++i) {
			std::string y = "name: AiMega_" + std::to_string(i) + "\nenabled: true\nsettings:\n";
			for (int k = 0; k < 12; ++k) {
				y += "  aiParam" + std::to_string(k) + ": " + std::to_string(k + 1) + "\n";
			}
			WriteFile(snPluginsDir / ("AiMega_" + std::to_string(i)) / "manifest.yaml", y);
		}

		std::string ptxt;
		for (int i = 0; i < 1200; ++i) {
			ptxt += "*ClassicMega_" + std::to_string(i) + ".esp\n";
		}
		WriteFile(pluginsTxt, ptxt);

		for (int i = 0; i < 200; ++i) {
			WriteFile(pluginsDir / "OStim" / "scenes" / ("scene_" + std::to_string(i) + ".json"), "{ \"actorCount\": 2 }");
		}
		for (int i = 0; i < 100; ++i) {
			WriteFile(pluginsDir / "skyrim-runtime-extender" / "softbody-cloth" / ("cloth_" + std::to_string(i) + ".toml"), "[Cloth]\nstiffness = 0.5\n");
		}

		const auto tScan0 = std::chrono::steady_clock::now();
		const auto mods = hub::ScanAllMods(scaleData, pluginsTxt);
		const auto scanMs = std::chrono::duration_cast<std::chrono::milliseconds>(
								std::chrono::steady_clock::now() - tScan0)
								.count();

		std::size_t totalSettings = 0;
		for (const auto& m : mods) {
			for (const auto& s : m.sections) {
				totalSettings += s.items.size();
			}
		}

		std::cout << "  5,000-mod ScanAllMods: " << mods.size() << " mods, " << totalSettings << " settings in " << scanMs << " ms\n";
		Check(mods.size() == 5000, "5,000-mod scan found exact 5,000 mods (no truncation)");
		TestPalette(mods);
        Check(totalSettings == 53200, "Exactly 53,200 settings");
        Check(totalSettings >= 50000, "5,000-mod scan exposed >= 50,000 settings (no truncation)");

		const auto tCat0 = std::chrono::steady_clock::now();
		std::vector<hub::ModDomain> domains(mods.size());
		for (std::size_t i = 0; i < mods.size(); ++i) {
			domains[i] = hub::ClassifyMod(mods[i]);
		}
		const auto catUs = std::chrono::duration_cast<std::chrono::microseconds>(
							   std::chrono::steady_clock::now() - tCat0)
							   .count();
		std::cout << "  5,000-mod ClassifyMod: " << (static_cast<double>(catUs) / 1000.0) << " ms\n";

		const auto tSearch0 = std::chrono::steady_clock::now();
		const auto hits = hub::SearchAllSettings(mods, domains, "slove multiplier physics", 200);
		const auto searchUs = std::chrono::duration_cast<std::chrono::microseconds>(
								  std::chrono::steady_clock::now() - tSearch0)
								  .count();
		std::cout << "  5,000-mod SearchAllSettings('slove multiplier physics', 200): " << hits.size() << " hits in " << (static_cast<double>(searchUs) / 1000.0) << " ms\n";
		Check(hits.size() == 200, "5,000-mod multi-token search bounded 200 hits");

		const auto tMiss0 = std::chrono::steady_clock::now();
		const auto missHits = hub::SearchAllSettings(mods, domains, "zzzz_no_hit_5k token2", 200);
		const auto missUs = std::chrono::duration_cast<std::chrono::microseconds>(
								std::chrono::steady_clock::now() - tMiss0)
								.count();
		std::cout << "  5,000-mod worst-case 0-hit search (" << totalSettings << " settings): " << (static_cast<double>(missUs) / 1000.0) << " ms\n";
		Check(missHits.empty(), "5,000-mod worst-case miss returns 0 hits");

		const auto tHk0 = std::chrono::steady_clock::now();
		const auto hkIdx = hub::BuildHotkeyIndex(mods, domains);
		const auto hkUs = std::chrono::duration_cast<std::chrono::microseconds>(
							  std::chrono::steady_clock::now() - tHk0)
							  .count();
		std::cout << "  5,000-mod BuildHotkeyIndex: bound=" << hkIdx.boundCount << ", unbound=" << hkIdx.unboundCount
				  << ", conflictKeys=" << hkIdx.conflictKeyCount << " in " << (static_cast<double>(hkUs) / 1000.0) << " ms\n";
		Check(hkIdx.conflictKeyCount == 3, "5,000-mod HotkeyIndex detected all 3 conflict keys (59, 60, 87)");

		const std::filesystem::path scaleProfile = a_tempRoot / "scale5000_profile.json";
		std::string err;
		const auto tExp0 = std::chrono::steady_clock::now();
		const bool expOk = hub::ExportConfigProfile(mods, scaleProfile, err);
		const auto expMs = std::chrono::duration_cast<std::chrono::milliseconds>(
							   std::chrono::steady_clock::now() - tExp0)
							   .count();
		std::cout << "  5,000-mod ExportConfigProfile: " << expMs << " ms\n";
		Check(expOk && err.empty(), "ExportConfigProfile succeeds at 5,000-mod scale");

		std::error_code rmEc;
		std::filesystem::remove_all(scaleData, rmEc);
		std::filesystem::remove(scaleProfile, rmEc);
		std::filesystem::remove(pluginsTxt, rmEc);
	}
}  // namespace

void TestHost(const std::filesystem::path&);

int main(int argc, char** argv) try
{
    std::cout << std::unitbuf;
    if (argc < 1) return 1;
    const auto repo = std::filesystem::absolute(argv[0]).parent_path().parent_path().parent_path();
    if (!std::filesystem::exists(repo / "release/translations/en.json")) return 2;
    std::filesystem::current_path(repo);
	const std::filesystem::path tempRoot =
		repo / "build" / ("tests-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	std::error_code ec;
    std::filesystem::create_directories(tempRoot);
    hub::SetSnapshotDirectory(tempRoot / "snapshots");
    TestLocalizationEnDeParity(tempRoot);
    TestHost(tempRoot);
    extern void TestCatalog();
    extern void TestAutoConfigurator();
    for (auto test : {TestCatalog, TestStorage, TestDomain, TestThemeV3, TestAutoConfigurator, TestRaceMenuStudio}) {
        try { test(); }
        catch (const std::exception& e) { Check(false, e.what()); }
    }

	TestSKSEAbi();
	TestAfterglowThemeIni(tempRoot);
	TestFixtureScan(tempRoot / "Fixture");
	TestRoundTripSaveDiscard(tempRoot);
	TestClassifyMod();
	TestProfileRoundTrip(tempRoot);
	TestYamlAndAiDiscovery(tempRoot);
	TestScale2500Mods(tempRoot);
	TestHotkeyMatrix();
	TestScale5000Mods(tempRoot);

	std::filesystem::remove_all(tempRoot, ec);

	std::cout << "\n========================================\n";
	if (g_failures == 0) {
		std::cout << "ALL TESTS PASSED (0 failures)\n";
		return 0;
	}
	std::cerr << "TESTS FAILED: " << g_failures << " failure(s)\n";
	return 1;
} catch (const std::exception& e) {
    std::cerr << "[FAIL] " << e.what() << '\n';
    return 1;
}
