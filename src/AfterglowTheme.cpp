#include "AfterglowTheme.h"

#include "SMFBridge.h"
#include "AtomicWrite.h"
#include <map>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string_view>
#include <system_error>

namespace hub
{
	namespace
	{
		std::mutex g_themeMutex;
		ThemeConfig g_themeConfig{};
		std::filesystem::path g_themeIniPath;
		ImGuiStyle* g_capturedStyle = nullptr;
		ImGuiContext* g_capturedContext = nullptr;
		// Store raw bytes so we never reference the unlinked ImGuiStyle::ImGuiStyle() constructor.
		alignas(ImGuiStyle) unsigned char g_originalStyleBytes[sizeof(ImGuiStyle)]{};

		float Clamp01(float a_v) noexcept
		{
			if (!std::isfinite(a_v)) {
				return 0.0f;
			}
			return std::clamp(a_v, 0.0f, 1.0f);
		}

		float ClampRange(float a_v, float a_min, float a_max, float a_fallback) noexcept
		{
			if (!std::isfinite(a_v)) {
				return a_fallback;
			}
			return std::clamp(a_v, a_min, a_max);
		}

		std::string ToLower(std::string a_str)
		{
			std::transform(a_str.begin(), a_str.end(), a_str.begin(), [](unsigned char c) {
				return static_cast<char>(std::tolower(c));
			});
			return a_str;
		}

		std::string Trim(std::string_view a_sv)
		{
			std::size_t start = 0;
			while (start < a_sv.size() && std::isspace(static_cast<unsigned char>(a_sv[start]))) {
				++start;
			}
			std::size_t end = a_sv.size();
			while (end > start && std::isspace(static_cast<unsigned char>(a_sv[end - 1]))) {
				--end;
			}
			return std::string(a_sv.substr(start, end - start));
		}

		std::string StripBom(std::string a_text)
		{
			if (a_text.size() >= 3 &&
			    static_cast<unsigned char>(a_text[0]) == 0xEF &&
			    static_cast<unsigned char>(a_text[1]) == 0xBB &&
			    static_cast<unsigned char>(a_text[2]) == 0xBF) {
				a_text.erase(0, 3);
			}
			return a_text;
		}

		bool ParseBool(std::string_view a_raw, bool a_fallback) noexcept
		{
			const std::string s = ToLower(Trim(a_raw));
			if (s == "true" || s == "1" || s == "yes" || s == "on") {
				return true;
			}
			if (s == "false" || s == "0" || s == "no" || s == "off") {
				return false;
			}
			return a_fallback;
		}

		int ParseInt(std::string_view a_raw, int a_fallback) noexcept
		{
			const std::string s = Trim(a_raw);
			if (s.empty()) {
				return a_fallback;
			}
			try {
				std::size_t idx = 0;
				const int v = std::stoi(s, &idx, 10);
				return (idx == s.size()) ? v : a_fallback;
			} catch (...) {
				return a_fallback;
			}
		}

		float ParseFloat(std::string_view a_raw, float a_fallback) noexcept
		{
			const std::string s = Trim(a_raw);
			if (s.empty()) {
				return a_fallback;
			}
			try {
				std::size_t idx = 0;
				const float v = std::stof(s, &idx);
				return (idx == s.size() && std::isfinite(v)) ? v : a_fallback;
			} catch (...) {
				return a_fallback;
			}
		}

		ImVec4 WithAlpha(const float a_rgb[4], float a_alpha) noexcept
		{
			return ImVec4(Clamp01(a_rgb[0]), Clamp01(a_rgb[1]), Clamp01(a_rgb[2]), Clamp01(a_alpha));
		}

		ImVec4 ScaleRgb(const float a_rgb[4], float a_factor, float a_alpha) noexcept
		{
			return ImVec4(
				Clamp01(a_rgb[0] * a_factor),
				Clamp01(a_rgb[1] * a_factor),
				Clamp01(a_rgb[2] * a_factor),
				Clamp01(a_alpha));
		}

		ImVec4 BlendColor(const ImVec4& a_base, const ImVec4& a_accent, float a_t, float a_alpha) noexcept
		{
			const float inv = 1.0f - a_t;
			return ImVec4(
				Clamp01(a_base.x * inv + a_accent.x * a_t),
				Clamp01(a_base.y * inv + a_accent.y * a_t),
				Clamp01(a_base.z * inv + a_accent.z * a_t),
				Clamp01(a_alpha));
		}

		std::vector<std::string> ParseFavoritesList(std::string_view a_raw)
		{
			std::vector<std::string> result;
			std::size_t pos = 0;
			while (pos <= a_raw.size()) {
				const std::size_t comma = a_raw.find(',', pos);
				const std::size_t len = (comma == std::string_view::npos) ? (a_raw.size() - pos) : (comma - pos);
				const std::string token = Trim(a_raw.substr(pos, len));
				if (!token.empty() && std::find(result.begin(), result.end(), token) == result.end()) {
					result.push_back(token);
				}
				if (comma == std::string_view::npos) {
					break;
				}
				pos = comma + 1;
			}
			return result;
		}

		std::string JoinFavoritesList(const std::vector<std::string>& a_favs)
		{
			std::string out;
			for (const auto& id : a_favs) {
				const std::string cleaned = Trim(id);
				if (cleaned.empty()) {
					continue;
				}
				if (!out.empty()) {
					out.push_back(',');
				}
				out.append(cleaned);
			}
			return out;
		}

		std::string SerializeThemeIni(const ThemeConfig& a_cfg)
		{
			char buf[512]{};
			std::snprintf(
				buf,
				sizeof(buf),
				"; Aetherium Hub v3.0.0 - Theme, Global Hook & Favorites Configuration (UTF-8)\r\n"
				"; PresetIndex: 0 = Afterglow Rose-Gold, 1 = Obsidian Cyan, 2 = Nordic Frost, 3 = Vanilla SMF, 4 = Dwemer Aetherium\r\n"
				"\r\n"
				"[Theme]\r\n"
				"PresetIndex = %d\r\n"
				"ApplyGlobally = %s\r\n"
				"WindowRounding = %.2f\r\n"
				"FrameRounding = %.2f\r\n"
				"WindowAlpha = %.2f\r\n"
				"AccentR = %.3f\r\n"
				"AccentG = %.3f\r\n"
				"AccentB = %.3f\r\n"
				"AccentA = %.3f\r\n"
				"UiDensity = %d\r\n",
				std::clamp(a_cfg.presetIndex, 0, kThemePresetCount - 1),
				a_cfg.applyGlobally ? "true" : "false",
				ClampRange(a_cfg.windowRounding, 0.0f, 24.0f, 10.0f),
				ClampRange(a_cfg.frameRounding, 0.0f, 16.0f, 6.0f),
				ClampRange(a_cfg.windowAlpha, 0.35f, 1.0f, 0.94f),
				Clamp01(a_cfg.accentColor[0]),
				Clamp01(a_cfg.accentColor[1]),
				Clamp01(a_cfg.accentColor[2]),
				Clamp01(a_cfg.accentColor[3]),
				std::clamp(a_cfg.uiDensity, 0, 2));

			std::string result(buf);
			result += "\r\n[General]\r\nPreferencesSaved = true\r\n";
			result += "EnableRaceMenuHook = ";
			result += a_cfg.enableRaceMenuHook ? "true" : "false";
			result += "\r\n";
			if (!a_cfg.language.empty() && a_cfg.language.find_first_of("\r\n") == std::string::npos) {
				result += "Language = " + a_cfg.language + "\r\n";
			}
			result += "Favorites = ";
			result += JoinFavoritesList(a_cfg.favorites);
			result += "\r\n";
			result += "\r\n[Diagnostics]\r\nSendAnonymousErrorReports = ";
			result += a_cfg.sendAnonymousErrorReports ? "true" : "false";
			result += "\r\nErrorReportEndpoint = ";
			if (!a_cfg.errorReportEndpoint.empty() && a_cfg.errorReportEndpoint.find_first_of("\r\n") == std::string::npos) {
				result += a_cfg.errorReportEndpoint;
			}
			result += "\r\n";
			return result;
		}
	}  // namespace

	const char* ThemePresetName(int a_presetIndex) noexcept
	{
		switch (a_presetIndex) {
		case 0:
			return "Afterglow Rose-Gold";
		case 1:
			return "Obsidian Cyan";
		case 2:
			return "Nordic Frost";
		case 3:
			return "Vanilla SMF";
		case 4:
			return "Dwemer Aetherium";
		default:
			return "Afterglow Rose-Gold";
		}
	}

	void ApplyPresetDefaults(ThemeConfig& a_cfg, int a_presetIndex) noexcept
	{
		a_cfg.presetIndex = std::clamp(a_presetIndex, 0, kThemePresetCount - 1);
		switch (a_cfg.presetIndex) {
		case 0:  // Afterglow Rose-Gold
			a_cfg.windowRounding = 10.0f;
			a_cfg.frameRounding = 6.0f;
			a_cfg.windowAlpha = 0.94f;
			a_cfg.accentColor[0] = 0.88f;
			a_cfg.accentColor[1] = 0.52f;
			a_cfg.accentColor[2] = 0.58f;
			a_cfg.accentColor[3] = 1.00f;
			break;
		case 1:  // Obsidian Cyan
			a_cfg.windowRounding = 8.0f;
			a_cfg.frameRounding = 5.0f;
			a_cfg.windowAlpha = 0.94f;
			a_cfg.accentColor[0] = 0.18f;
			a_cfg.accentColor[1] = 0.78f;
			a_cfg.accentColor[2] = 0.88f;
			a_cfg.accentColor[3] = 1.00f;
			break;
		case 2: {
			const ThemeConfig frost{};
			a_cfg.windowRounding = frost.windowRounding;
			a_cfg.frameRounding = frost.frameRounding;
			a_cfg.windowAlpha = frost.windowAlpha;
			std::copy_n(frost.accentColor, 4, a_cfg.accentColor);
			break;
		}
		case 4:
			a_cfg.windowRounding = 8.0f;
			a_cfg.frameRounding = 5.0f;
			a_cfg.windowAlpha = 0.94f;
			a_cfg.accentColor[0] = 0.831f;
			a_cfg.accentColor[1] = 0.635f;
			a_cfg.accentColor[2] = 0.298f;
			a_cfg.accentColor[3] = 1.00f;
			break;
		case 3:
		default:
			a_cfg.windowRounding = 0.0f;
			a_cfg.frameRounding = 0.0f;
			a_cfg.windowAlpha = 1.00f;
			a_cfg.accentColor[0] = 0.26f;
			a_cfg.accentColor[1] = 0.59f;
			a_cfg.accentColor[2] = 0.98f;
			a_cfg.accentColor[3] = 1.00f;
			break;
		}
	}

	bool IsFavorite(const ThemeConfig& a_cfg, std::string_view a_modId) noexcept
	{
		if (a_modId.empty()) {
			return false;
		}
		return std::find(a_cfg.favorites.begin(), a_cfg.favorites.end(), a_modId) != a_cfg.favorites.end();
	}

	bool ToggleFavorite(ThemeConfig& a_cfg, std::string_view a_modId)
	{
		const std::string cleaned = Trim(a_modId);
		if (cleaned.empty()) {
			return false;
		}
		auto it = std::find(a_cfg.favorites.begin(), a_cfg.favorites.end(), cleaned);
		if (it != a_cfg.favorites.end()) {
			a_cfg.favorites.erase(it);
			return false;
		}
		a_cfg.favorites.push_back(cleaned);
		return true;
	}

	ThemeConfig& GetThemeConfig() noexcept
	{
		return g_themeConfig;
	}

	void SetThemeIniPath(const std::filesystem::path& a_path)
	{
		std::lock_guard<std::mutex> lock(g_themeMutex);
		g_themeIniPath = a_path;
	}

	const std::filesystem::path& GetThemeIniPath() noexcept
	{
		return g_themeIniPath;
	}

	std::string BuildDefaultThemeIni()
	{
		ThemeConfig defaults{};
		return SerializeThemeIni(defaults);
	}

	bool LoadThemeConfig(const std::filesystem::path& a_path, ThemeConfig& a_out)
	{
		try {
			const bool primary = a_path.filename() == L"AetheriumHub.ini";
			auto source = a_path;
			if (primary && !std::filesystem::exists(source)) {
				const auto legacy = a_path.parent_path() / L"UnifiedUIHub.ini";
				if (std::filesystem::exists(legacy)) {
					source = legacy;
				}
			}
			std::ifstream in(source, std::ios::binary);
			if (!in && (!primary || std::filesystem::exists(source))) {
				return false;
			}
			std::ostringstream ss;
			if (in) {
				ss << in.rdbuf();
			}
			const std::string content = StripBom(ss.str());
			ThemeConfig parsed{};
			bool saved = false;
			std::map<std::string, std::string> fields;
			std::istringstream lines(content);
			std::string line;
			std::string section;
			while (std::getline(lines, line)) {
				if (!line.empty() && line.back() == '\r') {
					line.pop_back();
				}
				const std::string trimmed = Trim(line);
				if (trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#') {
					continue;
				}
				if (trimmed.front() == '[' && trimmed.back() == ']' && trimmed.size() > 2) {
					section = ToLower(Trim(std::string_view(trimmed).substr(1, trimmed.size() - 2)));
					continue;
				}
				if (!section.empty() && section != "theme" && section != "general" && section != "diagnostics") {
					continue;
				}
				const std::size_t eq = trimmed.find('=');
				if (eq == std::string::npos || eq == 0) {
					continue;
				}
				const std::string key = ToLower(Trim(std::string_view(trimmed).substr(0, eq)));
				std::string_view rhs(trimmed.c_str() + eq + 1, trimmed.size() - eq - 1);
				const std::size_t semi = rhs.find(';');
				if (semi != std::string_view::npos) {
					rhs = rhs.substr(0, semi);
				}
				const std::string val = Trim(rhs);

				if (section == "general") {
					if (key == "favorites") {
						parsed.favorites = ParseFavoritesList(val);
					} else if (key == "language") {
						parsed.language = ToLower(val);
					} else if (key == "preferencessaved") {
						saved = ParseBool(val, false);
					} else if (key == "enableracemenuhook") {
						parsed.enableRaceMenuHook = ParseBool(val, parsed.enableRaceMenuHook);
					}
					continue;
				}
				if (section == "diagnostics") {
					if (key == "sendanonymouserrorreports") {
						parsed.sendAnonymousErrorReports = ParseBool(val, false);
					} else if (key == "errorreportendpoint") {
						if (val.empty() || val.starts_with("https://") || val.starts_with("HTTPS://")) {
							parsed.errorReportEndpoint = val;
						}
					}
					continue;
				}

				fields[key] = val;
			}
			if (const auto it = fields.find("presetindex"); it != fields.end()) {
				ApplyPresetDefaults(parsed, ParseInt(it->second, parsed.presetIndex));
			}
			for (const auto& [key, val] : fields) {
				if (key == "applyglobally") {
					parsed.applyGlobally = ParseBool(val, parsed.applyGlobally);
				} else if (key == "windowrounding") {
					parsed.windowRounding = ClampRange(ParseFloat(val, parsed.windowRounding), 0.0f, 24.0f, 10.0f);
				} else if (key == "framerounding") {
					parsed.frameRounding = ClampRange(ParseFloat(val, parsed.frameRounding), 0.0f, 16.0f, 6.0f);
				} else if (key == "windowalpha") {
					parsed.windowAlpha = ClampRange(ParseFloat(val, parsed.windowAlpha), 0.35f, 1.0f, 0.94f);
				} else if (key == "accentr") {
					parsed.accentColor[0] = Clamp01(ParseFloat(val, parsed.accentColor[0]));
				} else if (key == "accentg") {
					parsed.accentColor[1] = Clamp01(ParseFloat(val, parsed.accentColor[1]));
				} else if (key == "accentb") {
					parsed.accentColor[2] = Clamp01(ParseFloat(val, parsed.accentColor[2]));
				} else if (key == "accenta") {
					parsed.accentColor[3] = Clamp01(ParseFloat(val, parsed.accentColor[3]));
				} else if (key == "uidensity") {
					parsed.uiDensity = std::clamp(ParseInt(val, parsed.uiDensity), 0, 2);
				}
			}

			const bool installerDefaults = content.starts_with("; Aetherium Hub v3.0.0 - Theme, Global Hook & Favorites Configuration") &&
				parsed.applyGlobally == (parsed.presetIndex != 3);
			if (primary && source == a_path && !saved && (installerDefaults || !fields.contains("applyglobally"))) {
				std::ifstream marker(a_path.parent_path() / L"AetheriumHub" / L"global_hook.txt", std::ios::binary);
				if (std::getline(marker, line)) {
					parsed.applyGlobally = ParseBool(StripBom(line), parsed.applyGlobally);
				}
			}
			a_out = std::move(parsed);
			return in.is_open();
		} catch (...) {
			return false;
		}
	}

	bool SaveThemeConfig(const std::filesystem::path& a_path, const ThemeConfig& a_cfg)
	{
		try {
			std::error_code ec;
			if (a_path.has_parent_path()) {
				std::filesystem::create_directories(a_path.parent_path(), ec);
				if (ec) {
					return false;
				}
			}

			return WriteFileAtomic(a_path, SerializeThemeIni(a_cfg));
		} catch (...) {
			return false;
		}
	}

	void CaptureOriginalStyleIfNeeded()
	{
		ImGuiStyle* style = smf::GetStyle();
		if (!style) {
			return;
		}
		std::lock_guard<std::mutex> lock(g_themeMutex);
		const auto context = smf::GetAPI().igGetCurrentContext();
		if (g_capturedStyle != style || context != g_capturedContext) {
			std::memcpy(g_originalStyleBytes, style, sizeof(ImGuiStyle));
			g_capturedStyle = style;
			g_capturedContext = context;
		}
	}

	void RestoreOriginalStyle()
	{
		ImGuiStyle* style = smf::GetStyle();
		if (!style) {
			return;
		}
		std::lock_guard<std::mutex> lock(g_themeMutex);
		if (g_capturedStyle == style && g_capturedContext == smf::GetAPI().igGetCurrentContext()) {
			std::memcpy(style, g_originalStyleBytes, sizeof(ImGuiStyle));
			g_capturedStyle = nullptr;
			g_capturedContext = nullptr;
		}
	}

	void ApplyAfterglowStyle(const ThemeConfig& a_cfg)
	{
		ImGuiStyle* style = smf::GetStyle();
		if (!style) {
			return;
		}

		CaptureOriginalStyleIfNeeded();

		if (a_cfg.presetIndex == 3) {
			RestoreOriginalStyle();
			return;
		}

		const float alpha = ClampRange(a_cfg.windowAlpha, 0.35f, 1.0f, 0.94f);
		const float winRound = ClampRange(a_cfg.windowRounding, 0.0f, 24.0f, 10.0f);
		const float frmRound = ClampRange(a_cfg.frameRounding, 0.0f, 16.0f, 6.0f);
		const ImVec4 accent = WithAlpha(a_cfg.accentColor, 1.0f);

		ImVec4 bgBase;
		ImVec4 childBase;
		ImVec4 frameBase;
		ImVec4 titleBase;
		ImVec4 textMain;
		ImVec4 textMuted;

		if (a_cfg.presetIndex == 4) {
			bgBase = ImVec4(0.055f, 0.067f, 0.090f, alpha);
			childBase = ImVec4(0.083f, 0.102f, 0.137f, 0.98f);
			frameBase = ImVec4(0.115f, 0.135f, 0.169f, 0.98f);
			titleBase = ImVec4(0.038f, 0.048f, 0.064f, 1.00f);
			textMain = ImVec4(0.98f, 0.96f, 0.91f, 1.00f);
			textMuted = ImVec4(0.68f, 0.72f, 0.78f, 1.00f);
		} else if (a_cfg.presetIndex == 1) {
			// Obsidian Cyan
			bgBase = ImVec4(0.055f, 0.072f, 0.098f, alpha);
			childBase = ImVec4(0.075f, 0.098f, 0.132f, Clamp01(alpha * 0.94f));
			frameBase = ImVec4(0.115f, 0.148f, 0.195f, 0.92f);
			titleBase = ImVec4(0.042f, 0.056f, 0.078f, 0.98f);
			textMain = ImVec4(0.92f, 0.96f, 0.98f, 1.00f);
			textMuted = ImVec4(0.56f, 0.65f, 0.72f, 1.00f);
		} else if (a_cfg.presetIndex == 2) {
			bgBase = ImVec4(0.037f, 0.060f, 0.091f, alpha);
			childBase = ImVec4(0.064f, 0.095f, 0.133f, 0.98f);
			frameBase = ImVec4(0.107f, 0.154f, 0.205f, 1.00f);
			titleBase = ImVec4(0.052f, 0.080f, 0.117f, 1.00f);
			textMain = ImVec4(0.930f, 0.962f, 0.991f, 1.00f);
			textMuted = ImVec4(0.651f, 0.729f, 0.792f, 1.00f);
		} else {
			bgBase = ImVec4(0.075f, 0.055f, 0.082f, alpha);
			childBase = ImVec4(0.102f, 0.074f, 0.110f, Clamp01(alpha * 0.94f));
			frameBase = ImVec4(0.155f, 0.112f, 0.162f, 0.92f);
			titleBase = ImVec4(0.058f, 0.040f, 0.064f, 0.98f);
			textMain = ImVec4(0.96f, 0.93f, 0.94f, 1.00f);
			textMuted = ImVec4(0.68f, 0.59f, 0.63f, 1.00f);
		}

		const bool frost = a_cfg.presetIndex == 2;
		const int density = std::clamp(a_cfg.uiDensity, 0, 2);
		const float dScale = (density == 0) ? 0.80f : (density == 2 ? 1.22f : 1.00f);
		style->Alpha = 1.0f;
		style->WindowPadding = frost ? ImVec2(16.0f * dScale, 16.0f * dScale) : ImVec2(14.0f * dScale, 12.0f * dScale);
		style->FramePadding = frost ? ImVec2(12.0f * dScale, 8.0f * dScale) : ImVec2(10.0f * dScale, 6.0f * dScale);
		style->ItemSpacing = ImVec2(8.0f * dScale, (frost ? 8.0f : 6.0f) * dScale);
		style->ItemInnerSpacing = ImVec2(6.0f * dScale, 4.0f * dScale);
		style->IndentSpacing = 18.0f * dScale;
		style->ScrollbarSize = (density == 0) ? 10.0f : (density == 2 ? 13.0f : 11.0f);
		style->GrabMinSize = 12.0f;

		style->WindowRounding = winRound;
		style->ChildRounding = frost ? winRound : std::max(0.0f, winRound - 2.0f);
		style->PopupRounding = style->ChildRounding;
		style->FrameRounding = frmRound;
		style->ScrollbarRounding = std::max(frmRound, 6.0f);
		style->GrabRounding = std::max(0.0f, frmRound - 1.0f);
		style->TabRounding = frmRound;

		style->WindowBorderSize = 1.0f;
		style->ChildBorderSize = 1.0f;
		style->PopupBorderSize = 1.0f;
		style->FrameBorderSize = 1.0f;
		style->TabBorderSize = 0.0f;
		style->SeparatorTextBorderSize = frost ? 1.0f : 1.5f;

		ImVec4* c = style->Colors;
		c[ImGuiCol_Text] = textMain;
		c[ImGuiCol_TextDisabled] = textMuted;
		c[ImGuiCol_WindowBg] = bgBase;
		c[ImGuiCol_ChildBg] = childBase;
		c[ImGuiCol_PopupBg] = BlendColor(bgBase, ImVec4(0.0f, 0.0f, 0.0f, 1.0f), 0.12f, Clamp01(alpha + 0.03f));
		c[ImGuiCol_Border] = BlendColor(frameBase, accent, 0.30f, 0.45f);
		c[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.25f);

		c[ImGuiCol_FrameBg] = frameBase;
		c[ImGuiCol_FrameBgHovered] = BlendColor(frameBase, accent, 0.26f, 0.96f);
		c[ImGuiCol_FrameBgActive] = BlendColor(frameBase, accent, 0.40f, 1.00f);

		c[ImGuiCol_TitleBg] = titleBase;
		c[ImGuiCol_TitleBgActive] = BlendColor(titleBase, accent, 0.20f, 0.98f);
		c[ImGuiCol_TitleBgCollapsed] = ImVec4(titleBase.x, titleBase.y, titleBase.z, 0.72f);
		c[ImGuiCol_MenuBarBg] = titleBase;

		c[ImGuiCol_ScrollbarBg] = ImVec4(bgBase.x, bgBase.y, bgBase.z, 0.45f);
		c[ImGuiCol_ScrollbarGrab] = BlendColor(frameBase, accent, 0.32f, 0.78f);
		c[ImGuiCol_ScrollbarGrabHovered] = BlendColor(frameBase, accent, 0.52f, 0.92f);
		c[ImGuiCol_ScrollbarGrabActive] = WithAlpha(a_cfg.accentColor, 0.98f);

		c[ImGuiCol_CheckMark] = accent;
		c[ImGuiCol_SliderGrab] = BlendColor(frameBase, accent, 0.78f, 0.95f);
		c[ImGuiCol_SliderGrabActive] = ScaleRgb(a_cfg.accentColor, 1.12f, 1.00f);

		c[ImGuiCol_Button] = BlendColor(frameBase, accent, 0.20f, 0.92f);
		c[ImGuiCol_ButtonHovered] = BlendColor(frameBase, accent, 0.44f, 0.98f);
		c[ImGuiCol_ButtonActive] = BlendColor(frameBase, accent, 0.65f, 1.00f);

		c[ImGuiCol_Header] = BlendColor(frameBase, accent, 0.24f, 0.88f);
		c[ImGuiCol_HeaderHovered] = BlendColor(frameBase, accent, 0.48f, 0.96f);
		c[ImGuiCol_HeaderActive] = BlendColor(frameBase, accent, 0.66f, 1.00f);

		c[ImGuiCol_Separator] = BlendColor(frameBase, accent, 0.34f, 0.52f);
		c[ImGuiCol_SeparatorHovered] = BlendColor(frameBase, accent, 0.62f, 0.82f);
		c[ImGuiCol_SeparatorActive] = accent;

		c[ImGuiCol_ResizeGrip] = WithAlpha(a_cfg.accentColor, 0.24f);
		c[ImGuiCol_ResizeGripHovered] = WithAlpha(a_cfg.accentColor, 0.60f);
		c[ImGuiCol_ResizeGripActive] = WithAlpha(a_cfg.accentColor, 0.92f);

		c[ImGuiCol_Tab] = BlendColor(childBase, accent, 0.14f, 0.92f);
		c[ImGuiCol_TabHovered] = BlendColor(childBase, accent, 0.46f, 0.98f);
		c[ImGuiCol_TabActive] = BlendColor(childBase, accent, 0.60f, 1.00f);
		c[ImGuiCol_TabUnfocused] = childBase;
		c[ImGuiCol_TabUnfocusedActive] = BlendColor(childBase, accent, 0.30f, 0.96f);

		c[ImGuiCol_PlotLines] = accent;
		c[ImGuiCol_PlotLinesHovered] = ScaleRgb(a_cfg.accentColor, 1.15f, 1.00f);
		c[ImGuiCol_PlotHistogram] = accent;
		c[ImGuiCol_PlotHistogramHovered] = ScaleRgb(a_cfg.accentColor, 1.15f, 1.00f);

		c[ImGuiCol_TextSelectedBg] = WithAlpha(a_cfg.accentColor, 0.35f);
		c[ImGuiCol_DragDropTarget] = accent;
		c[ImGuiCol_NavHighlight] = accent;
		c[ImGuiCol_NavWindowingHighlight] = ImVec4(1.0f, 1.0f, 1.0f, 0.70f);
		c[ImGuiCol_NavWindowingDimBg] = ImVec4(0.05f, 0.04f, 0.06f, 0.30f);
		c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.04f, 0.03f, 0.05f, 0.55f);

		if (frost) {
			const auto wash = [&](float tone) { return BlendColor(frameBase, accent, tone, 1.0f); };
			c[ImGuiCol_PopupBg] = childBase;
			c[ImGuiCol_Border] = ImVec4(0.756f, 0.846f, 0.921f, 0.17f);
			c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
			c[ImGuiCol_Separator] = c[ImGuiCol_Border];
			c[ImGuiCol_TitleBgActive] = wash(0.06f);
			c[ImGuiCol_Button] = wash(0.08f);
			c[ImGuiCol_FrameBgHovered] = c[ImGuiCol_ButtonHovered] = wash(0.18f);
			c[ImGuiCol_FrameBgActive] = c[ImGuiCol_ButtonActive] = wash(0.25f);
			c[ImGuiCol_Header] = c[ImGuiCol_TabActive] = wash(0.21f);
			c[ImGuiCol_HeaderHovered] = c[ImGuiCol_TabHovered] = wash(0.16f);
			c[ImGuiCol_HeaderActive] = wash(0.26f);
			c[ImGuiCol_TextSelectedBg] = WithAlpha(a_cfg.accentColor, 0.24f);
			c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.018f, 0.036f, 0.061f, 0.76f);
			c[ImGuiCol_NavWindowingDimBg] = ImVec4(0.018f, 0.036f, 0.061f, 0.54f);
		} else if (a_cfg.presetIndex == 4) {
			const ImVec4 secondary(0.361f, 0.882f, 0.902f, 1.00f);
			c[ImGuiCol_NavHighlight] = secondary;
			c[ImGuiCol_PlotHistogram] = secondary;
			c[ImGuiCol_CheckMark] = secondary;
			c[ImGuiCol_SliderGrabActive] = secondary;
			c[ImGuiCol_Border] = WithAlpha(a_cfg.accentColor, 0.52f);
			c[ImGuiCol_Header] = BlendColor(frameBase, accent, 0.18f, 0.98f);
			c[ImGuiCol_HeaderHovered] = c[ImGuiCol_ButtonHovered] = BlendColor(frameBase, accent, 0.32f, 1.00f);
			c[ImGuiCol_HeaderActive] = c[ImGuiCol_ButtonActive] = BlendColor(frameBase, accent, 0.41f, 1.00f);
			c[ImGuiCol_TabActive] = BlendColor(childBase, accent, 0.42f, 1.00f);
		}
	}

	void ApplyAfterglowStyleIfGlobal()
	{
		const ThemeConfig& cfg = GetThemeConfig();
		if (cfg.applyGlobally) {
			ApplyAfterglowStyle(cfg);
		}
	}
}  // namespace hub
