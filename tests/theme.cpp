#include "AfterglowTheme.h"
#include "AtomicWrite.h"
#include "ErrorReporter.h"
#include "SKSEAbi.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace
{
	void TestDwemerAetheriumThemePreset()
	{
		namespace fs = std::filesystem;
		const auto root = fs::current_path();
		const auto folder = root / "build" / ("theme-v3-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
		const auto ini = folder / "AetheriumHub.ini";
		const auto legacy = folder / "UnifiedUIHub.ini";
		const auto marker = folder / "AetheriumHub" / "global_hook.txt";
		const auto require = [](bool ok, const char* message) {
			if (!ok) {
				throw std::runtime_error(message);
			}
		};
		static_assert(hub::kThemePresetCount == 5);
		static_assert(skse::kPluginVersion == 0x030A0000u);
		require(fs::create_directories(marker.parent_path()), "Theme test fixture creation");
		hub::ThemeConfig cfg;
		require(cfg.presetIndex == 2 && std::string_view(hub::ThemePresetName(2)) == "Nordic Frost", "Default preset");
		require(hub::WriteFileAtomic(marker, " false \r\n"), "Write global marker");
		require(!hub::LoadThemeConfig(ini, cfg) && !cfg.applyGlobally, "First install without INI");
		require(hub::WriteFileAtomic(legacy, "[Theme]\nPresetIndex = 0\nApplyGlobally = true\n[General]\nFavorites = ini:Sample.ini\n"), "Write legacy theme");
		require(hub::LoadThemeConfig(ini, cfg) && cfg.presetIndex == 0 && cfg.applyGlobally &&
			cfg.windowRounding == 10.0f && hub::IsFavorite(cfg, "ini:Sample.ini") && !fs::exists(ini), "Legacy theme fallback");
		hub::ApplyPresetDefaults(cfg, 99);
		cfg.language = "de";
		cfg.uiDensity = 2;
		cfg.enableRaceMenuHook = false;
		cfg.sendAnonymousErrorReports = true;
		cfg.errorReportEndpoint = "https://example.invalid/report";
		require(hub::SaveThemeConfig(ini, cfg), "Save migrated theme");
		hub::ThemeConfig loaded;
		require(hub::LoadThemeConfig(ini, loaded) && loaded.presetIndex == 4 && loaded.language == "de" &&
			loaded.applyGlobally && loaded.uiDensity == 2 && !loaded.enableRaceMenuHook &&
			loaded.sendAnonymousErrorReports && loaded.errorReportEndpoint == "https://example.invalid/report" &&
			loaded.favorites == cfg.favorites && loaded.windowRounding == 8.0f &&
			loaded.frameRounding == 5.0f && loaded.windowAlpha == 0.94f && loaded.accentColor[0] == 0.831f &&
			loaded.accentColor[1] == 0.635f && loaded.accentColor[2] == 0.298f, "Dwemer theme round trip and preference precedence");
		require(hub::WriteFileAtomic(ini, "[Diagnostics]\nErrorReportEndpoint = http://insecure.invalid/x\n"), "Write insecure endpoint");
		hub::ThemeConfig rejectHttp;
		require(hub::LoadThemeConfig(ini, rejectHttp) && rejectHttp.errorReportEndpoint.empty(), "Reject non-HTTPS error endpoint");
		// ErrorReporter sanitization, JSON, GitHub URL & local-only export tests
		const std::string sanitized = hub::SanitizeErrorText("Failed at C:\\Users\\Alice\\Documents\\secret.txt and O:\\Games\\Skyrim\\foo");
		require(sanitized.find("Alice") == std::string::npos && sanitized.find("<USER>") != std::string::npos &&
			sanitized.find("<PATH>") != std::string::npos, "SanitizeErrorText strips usernames and drive paths");
		hub::ErrorReportPayload payload{};
		payload.category = "unit_test";
		payload.message = "Err C:\\Users\\Alice\\test.log";
		const std::string rJson = hub::BuildAnonymousReportJson(payload);
		require(rJson.find("\"piiStripped\":true") != std::string::npos && rJson.find("Alice") == std::string::npos,
			"BuildAnonymousReportJson strips PII");
		const std::string ghUrl = hub::BuildGitHubIssueUrl(payload);
		require(ghUrl.starts_with("https://github.com/NorphyOG/AetheriumHub/issues/new?"), "BuildGitHubIssueUrl format");
		require(!hub::IsValidHttpsEndpoint("http://bad.example/hook") && hub::IsValidHttpsEndpoint("https://ok.example/hook"),
			"IsValidHttpsEndpoint enforces HTTPS");
		std::string repStatus;
		require(hub::ExportAnonymousErrorReport(folder / "rep", payload, false, "", repStatus) &&
			fs::exists(folder / "rep" / "last_error_report.json"), "Local-only ExportAnonymousErrorReport writes JSON");
		fs::remove_all(folder / "rep");
		fs::copy_file(root / "release/options/theme_dwemer/SKSE/Plugins/AetheriumHub.ini", ini, fs::copy_options::overwrite_existing);
		require(hub::LoadThemeConfig(ini, loaded) && !loaded.applyGlobally && loaded.language.empty(), "FOMOD marker precedence");
		fs::remove(ini);
		fs::remove(legacy);
		fs::remove(marker);
		fs::remove(marker.parent_path());
		fs::remove(folder);
		std::cout << "[PASS] TestDwemerAetheriumThemePreset\n";
	}
}

void TestThemeV3()
{
	TestDwemerAetheriumThemePreset();
}
