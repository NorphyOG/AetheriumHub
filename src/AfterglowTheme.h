#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace hub
{
	struct ThemeConfig
	{
		int presetIndex = 2;
		bool applyGlobally = true;
		float windowRounding = 4.0f;
		float frameRounding = 4.0f;
		float windowAlpha = 0.98f;
		float accentColor[4] = { 0.655f, 0.847f, 0.973f, 1.00f };
		int uiDensity = 1;  // 0 = Compact, 1 = Balanced, 2 = Spacious
		bool enableRaceMenuHook = true;
		bool sendAnonymousErrorReports = false;
		std::string errorReportEndpoint;
		std::vector<std::string> favorites;
		std::string language;
	};

	inline constexpr int kThemePresetCount = 5;

	const char* ThemePresetName(int a_presetIndex) noexcept;
	void ApplyPresetDefaults(ThemeConfig& a_cfg, int a_presetIndex) noexcept;

	bool IsFavorite(const ThemeConfig& a_cfg, std::string_view a_modId) noexcept;
	bool ToggleFavorite(ThemeConfig& a_cfg, std::string_view a_modId);

	ThemeConfig& GetThemeConfig() noexcept;
	void SetThemeIniPath(const std::filesystem::path& a_path);
	const std::filesystem::path& GetThemeIniPath() noexcept;

	std::string BuildDefaultThemeIni();
	bool LoadThemeConfig(const std::filesystem::path& a_path, ThemeConfig& a_out);
	bool SaveThemeConfig(const std::filesystem::path& a_path, const ThemeConfig& a_cfg);

	// Snapshots SMF's original ImGuiStyle on first call so Vanilla SMF can restore cleanly.
	void CaptureOriginalStyleIfNeeded();
	void RestoreOriginalStyle();
	void ApplyAfterglowStyle(const ThemeConfig& a_cfg);
	void ApplyAfterglowStyleIfGlobal();
}  // namespace hub
