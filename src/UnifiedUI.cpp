#include "AutoConfigurator.h"
#include "RaceMenuStudio.h"
#include "DialogSummary.h"
#include "ScanDelta.h"
#include "MenuCatalog.h"
#include "UnifiedUI.h"
#include "Localization.h"
#include "Palette.h"
#include "TimeMachine.h"
#include <utility>

#include "AfterglowTheme.h"
#include "ConfigScanner.h"
#include "ModCategorizer.h"
#include "SMFBridge.h"
#include "VectorIcons.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <vector>

namespace hub
{
	namespace
	{
		enum class NavPage
		{
			Dashboard = 0,
			ModHub = 1,
			RaceMenu = 8,
			GlobalSearch = 2,
			Hotkeys = 6,
			QuickActions = 3,
			Diagnostics = 4,
			History = 7,
			ThemeHook = 5
		};

		constexpr int kDomainCount = 7;
		constexpr std::array<ModDomain, kDomainCount> kAllDomains = {
			ModDomain::BodyPhysics,
			ModDomain::OStimLoversLab,
			ModDomain::CombatGameplay,
			ModDomain::GraphicsWorld,
			ModDomain::UiHud,
			ModDomain::CorePerf,
			ModDomain::Other
		};

		struct DomainStats
		{
			std::size_t mods = 0;
			std::size_t settings = 0;
		};

		std::mutex g_uiMutex;
		std::filesystem::path g_dataDir;
		std::filesystem::path g_pluginsTxtPath;
		std::vector<ModEntry> g_mods;
		std::vector<ModDomain> g_modDomains;
		bool g_hasScanned = false;
		std::uint64_t g_scanGen = 0;
		bool g_uiRegistered = false;
		smf::WindowInterface* g_overlay = nullptr;

		NavPage g_activePage = NavPage::Dashboard;
		int g_domainFilter = -1;
		bool g_favoritesOnly = false;
		int g_sourceFilter = 0;
		char g_searchBuf[256]{};
		std::string g_selectedModId;
		char g_globalSearchBuf[256]{};
		std::string g_cachedGlobalQuery;
		std::uint64_t g_cachedGlobalGen = 0;
		std::vector<GlobalSettingMatch> g_globalResults;
		std::uint64_t g_favoritesGen = 1;
		std::uint64_t g_cachedFavSetGen = 0;
		std::unordered_set<std::string> g_favoriteSet;

		bool g_metricsDirty = true;
		std::uint64_t g_cachedMetricsGen = 0;
		std::size_t g_cachedTotalSettings = 0;
		std::size_t g_cachedDirtyMods = 0;
		std::size_t g_cachedActivePlugins = 0;
		std::array<DomainStats, kDomainCount> g_cachedDomainStats{};
		std::vector<std::size_t> g_cachedModSettingCounts;
		std::size_t g_cachedSourceMcm = 0;
		std::size_t g_cachedSourceIni = 0;
		std::size_t g_cachedSourceJsonToml = 0;
		std::size_t g_cachedSourceYaml = 0;
		std::size_t g_cachedSourceClassic = 0;
		std::size_t g_cachedOStimDomainCount = 0;

		std::uint64_t g_cachedBridgeGen = 0;
		std::array<bool, 10> g_cachedBridgePresent{};

		std::uint64_t g_cachedFilterGen = 0;
		std::uint64_t g_cachedFilterFavGen = 0;
		int g_cachedFilterDomain = -99;
		bool g_cachedFilterFavOnly = false;
		int g_cachedFilterSource = -99;
		std::string g_cachedFilterQuery;
		std::vector<std::size_t> g_cachedFilteredIdx;
		bool g_filterDirty = true;
		std::vector<DiagnosticItem> g_diagItems;
		bool g_diagLoaded = false;
		bool g_hotkeysDirty = true;
		std::uint64_t g_cachedHotkeysGen = 0;
		HotkeyIndex g_hotkeyIndex;
		int g_hotkeyFilter = 0;
		std::string g_hotkeyStatusText;
		bool g_hotkeyStatusIsError = false;
		bool g_hotkeyStatusIsSuccess = false;
		std::string g_hubStatusText;
		bool g_hubStatusIsError = false;
		bool g_hubStatusIsSuccess = false;

		std::string g_dashStatusText;
		bool g_dashStatusIsError = false;
		bool g_dashStatusIsSuccess = false;

		std::string g_quickStatusText;
		bool g_quickStatusIsError = false;
		bool g_quickStatusIsSuccess = false;

		std::string g_themeStatusText;
		bool g_themeStatusIsError = false;
		bool g_themeStatusIsSuccess = false;


		const char* LocalFormat(const char* key, std::string_view expected = {})
		{
			const char* value = Tr(key);
			std::string_view format(value);
			for (;;) {
				const auto pos = format.find('%');
				if (pos == format.npos) return expected.empty() ? value : key;
				format.remove_prefix(pos);
				if (expected.size() < 2) return key;
				auto end = expected.find('%', 1);
				if (expected.starts_with("%%")) end = 2;
				if (end == expected.npos) end = expected.size();
				if (!format.starts_with(expected.substr(0, end))) return key;
				format.remove_prefix(end);
				expected.remove_prefix(end);
			}
		}

		Palette g_palette;
		bool g_paletteDirty = true;
		bool g_historyDirty = true;
		bool g_requestResolve = false;
		bool g_requestAutoConfig = false;
		AutoConfigOptions g_autoConfigOpts{};
		std::uint64_t g_cachedOverlapsGen = 0;
		std::vector<SystemOverlap> g_cachedOverlaps;
		std::uint64_t g_cachedPendingAutoGen = 0;
		std::size_t g_cachedPendingAutoCount = 0;
		bool g_requestPalette = false;
		bool g_requestCapture = false;
		HotkeyEntry g_capture;
		std::string g_notice;

		// RaceMenu Studio (v3.6.0) state (guarded by g_uiMutex)
		bool g_rmLoaded = false;
		bool g_rmHealthLoaded = false;
		std::vector<RaceMenuPreset> g_rmPresets;
		int g_rmSelectedIdx = -1;
		RaceMenuPreset g_rmOriginalSnapshot{};
		bool g_rmHasSnapshot = false;
		char g_rmPresetSearch[128]{};
		char g_rmMorphSearch[128]{};
		int g_rmCategoryFilter = -1;
		bool g_rmActiveOnly = true;
		std::size_t g_rmVisibleLimit = 200;
		float g_rmYaw = 0.0f;         // -180..180 deg turntable
		int g_rmLighting = 0;         // 0=RimGold, 1=NordicCool, 2=WarmKey, 3=Dramatic
		int g_rmCamera = 0;           // 0=Full, 1=Bust, 2=Hair, 3=Profile
		int g_rmBlendIdx = 0;         // 2nd preset index for DNA blending
		float g_rmBlendAlpha = 0.35f; // 0..1 blend ratio
		bool g_rmDockMode = false;    // Compact floating overlay mode
		RaceMenuHealthReport g_rmHealth;
		std::string g_rmStatusText;
		bool g_rmStatusIsError = false;
		bool g_rmStatusIsSuccess = false;
		std::string g_rmHealthStatusText;
		bool g_rmHealthStatusIsError = false;
		bool g_rmHealthStatusIsSuccess = false;

		bool HasPendingEdits()
		{
			return std::any_of(g_mods.begin(), g_mods.end(), [](const ModEntry& mod) { return mod.dirty; });
		}

		bool RequireClean()
		{
			if (!HasPendingEdits()) return true;
			g_notice = Tr("edit.pending");
			return false;
		}

		std::string DisplayPath(const std::filesystem::path& path)
		{
			try {
				const auto bytes = path.u8string();
				return {bytes.begin(), bytes.end()};
			} catch (const std::filesystem::filesystem_error&) {
				return "?";
			}
		}

		std::string ToLowerAscii(std::string_view a_sv)
		{
			std::string out(a_sv);
			std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
				return static_cast<char>(std::tolower(c));
			});
			return out;
		}

		bool ContainsCI(std::string_view a_haystack, std::string_view a_needleLower) noexcept
		{
			if (a_needleLower.empty()) {
				return true;
			}
			if (a_needleLower.size() > a_haystack.size()) {
				return false;
			}
			const std::size_t limit = a_haystack.size() - a_needleLower.size();
			for (std::size_t i = 0; i <= limit; ++i) {
				bool match = true;
				for (std::size_t j = 0; j < a_needleLower.size(); ++j) {
					if (static_cast<char>(std::tolower(static_cast<unsigned char>(a_haystack[i + j]))) != a_needleLower[j]) {
						match = false;
						break;
					}
				}
				if (match) {
					return true;
				}
			}
			return false;
		}

		std::string TruncateLabel(std::string_view a_text, std::size_t a_maxLen)
		{
			if (a_text.size() <= a_maxLen || a_maxLen < 4) {
				return std::string(a_text);
			}
			std::size_t end = a_maxLen - 2;
			while (end && (static_cast<unsigned char>(a_text[end]) & 0xC0) == 0x80) --end;
			std::string out(a_text.substr(0, end));
			out += "..";
			return out;
		}

		int DomainToIndex(ModDomain a_domain) noexcept
		{
			for (int i = 0; i < kDomainCount; ++i) {
				if (kAllDomains[static_cast<std::size_t>(i)] == a_domain) {
					return i;
				}
			}
			return kDomainCount - 1;
		}

		const char* SourceShortBadge(ModSourceType a_type) noexcept
		{
			switch (a_type) {
			case ModSourceType::McmHelper:
				return "MCM";
			case ModSourceType::SkseIni:
				return "INI";
			case ModSourceType::SkseJson:
				return "JSON";
			case ModSourceType::SkseToml:
				return "TOML";
			case ModSourceType::SkseYaml:
				return "YAML";
			case ModSourceType::ClassicMcm:
				return "ESP";
			}
			return "?";
		}

		ImVec4 AccentColorVec(float a_alpha = 1.0f) noexcept
		{
			const ThemeConfig& cfg = GetThemeConfig();
			if (cfg.presetIndex == 3) {
				return ImVec4(0.32f, 0.62f, 0.96f, a_alpha);
			}
			return ImVec4(cfg.accentColor[0], cfg.accentColor[1], cfg.accentColor[2], a_alpha);
		}

		ImVec4 SourceBadgeColor(ModSourceType a_type) noexcept
		{
			switch (a_type) {
			case ModSourceType::McmHelper:
				return ImVec4(0.92f, 0.58f, 0.62f, 1.00f);
			case ModSourceType::SkseIni:
				return ImVec4(0.42f, 0.80f, 0.92f, 1.00f);
			case ModSourceType::SkseJson:
				return ImVec4(0.92f, 0.78f, 0.38f, 1.00f);
			case ModSourceType::SkseToml:
				return ImVec4(0.66f, 0.86f, 0.52f, 1.00f);
			case ModSourceType::SkseYaml:
				return ImVec4(0.84f, 0.56f, 0.96f, 1.00f);
			case ModSourceType::ClassicMcm:
				return ImVec4(0.68f, 0.77f, 0.84f, 1.00f);
			}
			return ImVec4(0.80f, 0.80f, 0.80f, 1.00f);
		}

		ImVec4 SeverityColor(DiagSeverity a_sev, float a_alpha = 1.0f) noexcept
		{
			switch (a_sev) {
			case DiagSeverity::Ok:
				return ImVec4(0.34f, 0.86f, 0.56f, a_alpha);
			case DiagSeverity::Warning:
				return ImVec4(0.96f, 0.74f, 0.28f, a_alpha);
			case DiagSeverity::Critical:
				return ImVec4(0.96f, 0.36f, 0.42f, a_alpha);
			}
			return ImVec4(0.75f, 0.75f, 0.75f, a_alpha);
		}

		const char* SeverityLabel(DiagSeverity a_sev) noexcept
		{
			switch (a_sev) {
			case DiagSeverity::Ok:
				return LocalFormat("diag.status_ok");
			case DiagSeverity::Warning:
				return LocalFormat("ui.warn");
			case DiagSeverity::Critical:
				return LocalFormat("ui.crit");
			}
			return "?";
		}

		bool MatchesSourceFilter(const ModEntry& a_mod, int a_filter) noexcept
		{
			switch (a_filter) {
			case 0:
				return true;
			case 1:
				return a_mod.source == ModSourceType::McmHelper;
			case 2:
				return a_mod.source == ModSourceType::SkseIni;
			case 3:
				return a_mod.source == ModSourceType::SkseJson || a_mod.source == ModSourceType::SkseToml;
			case 4:
				return a_mod.source == ModSourceType::ClassicMcm;
			case 5:
				return a_mod.source == ModSourceType::SkseYaml;
			default:
				return true;
			}
		}

		bool SettingMatchesSearch(const SettingItem& a_item, std::string_view a_queryLower)
		{
			return ContainsCI(a_item.label, a_queryLower) ||
			       ContainsCI(a_item.key, a_queryLower) ||
			       ContainsCI(a_item.iniKey, a_queryLower) ||
			       ContainsCI(a_item.section, a_queryLower) ||
			       ContainsCI(a_item.tooltip, a_queryLower);
		}

		bool ModMatchesSearch(const ModEntry& a_mod, std::string_view a_queryLower)
		{
			if (a_queryLower.empty()) {
				return true;
			}
			if (ContainsCI(a_mod.displayName, a_queryLower) ||
			    ContainsCI(a_mod.id, a_queryLower) ||
			    ContainsCI(DisplayPath(a_mod.configPath.filename()), a_queryLower)) {
				return true;
			}
			for (const auto& sec : a_mod.sections) {
				if (ContainsCI(sec.name, a_queryLower)) {
					return true;
				}
				for (const auto& item : sec.items) {
					if (SettingMatchesSearch(item, a_queryLower)) {
						return true;
					}
				}
			}
			return false;
		}

		bool IsItemDirty(const SettingItem& a_item) noexcept
		{
			switch (a_item.type) {
			case SettingType::Bool:
				return a_item.boolVal != a_item.origBoolVal;
			case SettingType::Int:
			case SettingType::Enum:
				return a_item.intVal != a_item.origIntVal;
			case SettingType::Float:
				return a_item.floatVal != a_item.origFloatVal;
			case SettingType::String:
				return a_item.stringVal != a_item.origStringVal;
			}
			return false;
		}

		void RecomputeModDirty(ModEntry& a_mod) noexcept
		{
			bool anyDirty = false;
			for (auto& sec : a_mod.sections) {
				for (auto& item : sec.items) {
					item.dirty = IsItemDirty(item);
					if (item.dirty) {
						anyDirty = true;
					}
				}
			}
			a_mod.dirty = anyDirty;
		}

		std::filesystem::path GetDefaultProfilePathLocked()
		{
			if (g_dataDir.empty()) {
				return {};
			}
			return g_dataDir / L"SKSE" / L"Plugins" / L"UnifiedUIHub_Profiles" / L"default_profile.json";
		}

		void RefreshDiagnosticsLocked()
		{
			if (g_dataDir.empty()) {
				g_diagItems.clear();
				g_diagLoaded = true;
				return;
			}
			g_diagItems = RunLiveDiagnostics(g_dataDir);
			const auto overlaps = DetectSystemOverlaps(g_dataDir, g_mods);
			for (const auto& ov : overlaps) {
				std::string joined;
				for (std::size_t i = 0; i < ov.mods.size(); ++i) {
					if (i > 0) joined += ", ";
					joined += ov.mods[i];
				}
				const std::string title = "[Synergy] " + ov.category + " (" + std::string(Tr(ov.harmonized ? "overlap.harmonized" : "overlap.needs_tuning")) + ")";
				const std::string detail = joined + " — " + ov.recommendation;
				g_diagItems.push_back({ title, detail, ov.harmonized ? DiagSeverity::Ok : DiagSeverity::Warning });
			}
			g_diagLoaded = true;
		}

		void CountDiagnosticsLocked(std::size_t& a_ok, std::size_t& a_warn, std::size_t& a_crit) noexcept
		{
			a_ok = 0;
			a_warn = 0;
			a_crit = 0;
			for (const auto& item : g_diagItems) {
				switch (item.severity) {
				case DiagSeverity::Ok:
					++a_ok;
					break;
				case DiagSeverity::Warning:
					++a_warn;
					break;
				case DiagSeverity::Critical:
					++a_crit;
					break;
				}
			}
		}

		void EnsureFavoriteSetLocked()
		{
			if (g_cachedFavSetGen == g_favoritesGen) {
				return;
			}
			const ThemeConfig& cfg = GetThemeConfig();
			g_favoriteSet.clear();
			g_favoriteSet.reserve(cfg.favorites.size() + 8);
			for (const auto& f : cfg.favorites) {
				g_favoriteSet.insert(f);
			}
			g_cachedFavSetGen = g_favoritesGen;
		}

		bool IsFavoriteCachedLocked(const std::string& a_modId)
		{
			EnsureFavoriteSetLocked();
			return g_favoriteSet.find(a_modId) != g_favoriteSet.end();
		}

		void EnsureMetricsCacheLocked()
		{
			if (!g_metricsDirty && g_cachedMetricsGen == g_scanGen) {
				return;
			}
			g_cachedTotalSettings = 0;
			g_cachedDirtyMods = 0;
			g_cachedActivePlugins = 0;
			g_cachedDomainStats = {};
			g_cachedSourceMcm = 0;
			g_cachedSourceIni = 0;
			g_cachedSourceJsonToml = 0;
			g_cachedSourceYaml = 0;
			g_cachedSourceClassic = 0;
			g_cachedOStimDomainCount = 0;
			g_cachedModSettingCounts.resize(g_mods.size());

			for (std::size_t i = 0; i < g_mods.size(); ++i) {
				const ModEntry& m = g_mods[i];
				std::size_t modSettings = 0;
				for (const auto& s : m.sections) {
					modSettings += s.items.size();
				}
				g_cachedModSettingCounts[i] = modSettings;
				g_cachedTotalSettings += modSettings;
				if (m.dirty) {
					++g_cachedDirtyMods;
				}
				if (m.isActivePlugin) {
					++g_cachedActivePlugins;
				}

				const ModDomain dom = (i < g_modDomains.size()) ? g_modDomains[i] : ModDomain::Other;
				const int domIdx = DomainToIndex(dom);
				g_cachedDomainStats[static_cast<std::size_t>(domIdx)].mods += 1;
				g_cachedDomainStats[static_cast<std::size_t>(domIdx)].settings += modSettings;
				if (dom == ModDomain::OStimLoversLab) {
					++g_cachedOStimDomainCount;
				}

				switch (m.source) {
				case ModSourceType::McmHelper: ++g_cachedSourceMcm; break;
				case ModSourceType::SkseIni: ++g_cachedSourceIni; break;
				case ModSourceType::SkseJson:
				case ModSourceType::SkseToml: ++g_cachedSourceJsonToml; break;
				case ModSourceType::SkseYaml: ++g_cachedSourceYaml; break;
				case ModSourceType::ClassicMcm: ++g_cachedSourceClassic; break;
				}
			}

			g_cachedMetricsGen = g_scanGen;
			g_metricsDirty = false;
		}

		void EnsureFilteredModsCacheLocked(const std::string& a_queryLower)
		{
			if (!g_filterDirty &&
			    g_cachedFilterGen == g_scanGen &&
			    g_cachedFilterFavGen == g_favoritesGen &&
			    g_cachedFilterDomain == g_domainFilter &&
			    g_cachedFilterFavOnly == g_favoritesOnly &&
			    g_cachedFilterSource == g_sourceFilter &&
			    g_cachedFilterQuery == a_queryLower) {
				return;
			}

			EnsureFavoriteSetLocked();
			g_cachedFilteredIdx.clear();
			g_cachedFilteredIdx.reserve(g_mods.size());
			for (std::size_t i = 0; i < g_mods.size(); ++i) {
				const ModEntry& m = g_mods[i];
				const ModDomain dom = (i < g_modDomains.size()) ? g_modDomains[i] : ModDomain::Other;
				if (g_favoritesOnly && g_favoriteSet.find(m.id) == g_favoriteSet.end()) {
					continue;
				}
				if (!g_favoritesOnly && g_domainFilter >= 0 && DomainToIndex(dom) != g_domainFilter) {
					continue;
				}
				if (!MatchesSourceFilter(m, g_sourceFilter)) {
					continue;
				}
				if (!ModMatchesSearch(m, a_queryLower)) {
					continue;
				}
				g_cachedFilteredIdx.push_back(i);
			}

			g_cachedFilterGen = g_scanGen;
			g_cachedFilterFavGen = g_favoritesGen;
			g_cachedFilterDomain = g_domainFilter;
			g_cachedFilterFavOnly = g_favoritesOnly;
			g_cachedFilterSource = g_sourceFilter;
			g_cachedFilterQuery = a_queryLower;
			g_filterDirty = false;
		}

		void InvalidateCachesAfterScanLocked() noexcept
		{
			g_paletteDirty = g_historyDirty = true;
			g_metricsDirty = true;
			g_filterDirty = true;
			g_hotkeysDirty = true;
			g_cachedBridgeGen = 0;
		}

		void InvalidateDirtyMetricsLocked() noexcept
		{
			g_paletteDirty = g_historyDirty = true;
			g_metricsDirty = true;
			g_hotkeysDirty = true;
		}

		void EnsureHotkeyIndexLocked()
		{
			if (!g_hotkeysDirty && g_cachedHotkeysGen == g_scanGen) {
				return;
			}
			g_hotkeyIndex = BuildHotkeyIndex(g_mods, g_modDomains);
			g_cachedHotkeysGen = g_scanGen;
			g_hotkeysDirty = false;
		}

		ScanDelta g_delta;
        bool g_compared = false;
        std::vector<std::string> g_menuFiles;
        std::size_t g_mcmCount = 0;
        std::size_t g_classicMcmCount = 0;

        std::size_t RescanModsLocked()
		{
			if (g_dataDir.empty()) {
				g_mods.clear();
				g_modDomains.clear();
				g_hasScanned = true;
				++g_scanGen;
				InvalidateCachesAfterScanLocked();
				return 0;
			}

			auto next = ScanAllMods(g_dataDir, g_pluginsTxtPath);
            g_menuFiles = DiscoverMenus(g_dataDir);
            g_compared = g_hasScanned;
            g_delta = g_compared ? CompareScan(g_mods, next) : ScanDelta{};
            g_mods = std::move(next);
            g_mcmCount = static_cast<std::size_t>(std::count_if(g_mods.begin(), g_mods.end(), [](const auto& m) { return m.source == ModSourceType::McmHelper; }));
            g_classicMcmCount = static_cast<std::size_t>(std::count_if(g_mods.begin(), g_mods.end(), [](const auto& m) { return m.source == ModSourceType::ClassicMcm; }));
			g_modDomains.resize(g_mods.size());
			for (std::size_t i = 0; i < g_mods.size(); ++i) {
				g_modDomains[i] = ClassifyMod(g_mods[i]);
			}
			g_hasScanned = true;
			++g_scanGen;
			InvalidateCachesAfterScanLocked();
			EnsureMetricsCacheLocked();

			bool foundSelection = false;
			for (const auto& m : g_mods) {
				if (m.id == g_selectedModId) {
					foundSelection = true;
					break;
				}
			}
			if (!foundSelection) {
				g_selectedModId = g_mods.empty() ? std::string{} : g_mods.front().id;
			}

			char msg[160]{};
			std::snprintf(msg, sizeof(msg), LocalFormat("ui.scan_complete_mods_settings", "%zu%zu"), g_mods.size(), g_cachedTotalSettings);
			g_hubStatusText = msg;
			g_hubStatusIsError = false;
			g_hubStatusIsSuccess = true;
			g_dashStatusText = msg;
			g_dashStatusIsError = false;
			g_dashStatusIsSuccess = true;
			return g_mods.size();
		}

		std::size_t CountTotalSettingsLocked() noexcept
		{
			return g_cachedTotalSettings;
		}

		std::size_t CountDirtyModsLocked() noexcept
		{
			return g_cachedDirtyMods;
		}

		std::size_t CountActivePluginsLocked() noexcept
		{
			return g_cachedActivePlugins;
		}

		void SaveAllDirtyModsLocked(std::string& a_outMsg, bool& a_outErr, bool& a_outOk)
		{
			const auto count = static_cast<std::size_t>(std::count_if(g_mods.begin(), g_mods.end(),
				[](const ModEntry& mod) { return mod.dirty; }));
			a_outErr = a_outOk = false;
			if (!count) {
				a_outMsg = Tr("timemachine.no_pending");
				return;
			}
			a_outOk = SaveBatch(g_mods, "save_all");
			a_outErr = !a_outOk;
			InvalidateDirtyMetricsLocked();
			if (!a_outOk) {
				a_outMsg = Tr("hotkeys.failed");
				for (const auto& mod : g_mods) {
					if (!mod.lastError.empty()) {
						a_outMsg += " " + mod.displayName + ": " + mod.lastError;
						break;
					}
				}
				return;
			}
			char buf[256]{};
			std::snprintf(buf, sizeof(buf), LocalFormat("ui.mod_s_saved", "%zu"), count);
			a_outMsg = buf;
		}

		void DiscardAllDirtyModsLocked(std::string& a_outMsg)
		{
			std::size_t count = 0;
			for (auto& m : g_mods) {
				if (m.dirty) {
					DiscardModChanges(m);
					++count;
				}
			}
			if (count > 0) {
				InvalidateDirtyMetricsLocked();
			}
			char buf[128]{};
			std::snprintf(buf, sizeof(buf), LocalFormat("ui.discarded_changes_to_mod_s", "%zu"), count);
			a_outMsg = buf;
		}

		void PersistFavoritesSafe()
		{
			const std::filesystem::path& iniPath = GetThemeIniPath();
			if (!iniPath.empty()) {
				SaveThemeConfig(iniPath, GetThemeConfig());
			}
		}

		void JumpToModLocked(const std::string& a_modId, const std::string& a_optionalFilter = {})
		{
			g_selectedModId = a_modId;
			g_domainFilter = -1;
			g_favoritesOnly = false;
			g_sourceFilter = 0;
			g_searchBuf[0] = '\0';
			if (!a_optionalFilter.empty()) {
				const std::size_t n = std::min(a_optionalFilter.size(), sizeof(g_searchBuf) - 1);
				std::memcpy(g_searchBuf, a_optionalFilter.data(), n);
				g_searchBuf[n] = '\0';
			}
			g_hubStatusText.clear();
			g_hubStatusIsError = false;
			g_hubStatusIsSuccess = false;
			g_activePage = NavPage::ModHub;
		}

		void SetTextAt(ImVec2 a_pos, const ImVec4& a_col, const char* a_text)
		{
			smf::SetCursorPos(a_pos);
			smf::TextColored(a_col, "%s", a_text);
		}

		void DrawLabel(ImVec2 pos, const ImVec4& color, const char* text)
		{
			smf::GetAPI().drawText(smf::GetWindowDrawList(), pos, smf::ColorU32(color), text, nullptr);
		}

		ImVec2 MeasureSize(const char* label, bool hideHash = true, float wrapWidth = -1.f)
        {
            ImVec2 size{};
            if (!label) return size;
            if (auto fn = smf::GetAPI().measure) {
                fn(&size, label, nullptr, hideHash, wrapWidth);
            } else {
                const char* end = hideHash ? std::strstr(label, "##") : nullptr;
                const std::size_t len = end ? static_cast<std::size_t>(end - label) : std::strlen(label);
                size.x = static_cast<float>(len) * 8.f;
                size.y = 18.f;
            }
            return size;
        }

		float Measure(const char* label)
        {
            return MeasureSize(label, false, -1.f).x;
        }

		float MeasureLabel(const char* label)
        {
            return MeasureSize(label, true, -1.f).x;
        }

		float CalcButtonWidth(const char* label)
        {
            const ImGuiStyle* st = smf::GetStyle();
            const float padX = st ? st->FramePadding.x * 2.0f : 12.0f;
            return MeasureLabel(label) + padX + 4.0f;
        }

		float CalcCheckboxWidth(const char* label)
        {
            const ImGuiStyle* st = smf::GetStyle();
            const float padY = st ? st->FramePadding.y : 4.0f;
            const float innerX = st ? st->ItemInnerSpacing.x : 4.0f;
            const ImVec2 ts = MeasureSize(label, true);
            const float boxSz = std::max(16.0f, ts.y) + padY * 2.0f;
            return boxSz + innerX + ts.x + 8.0f;
        }

		float CalcIconPillWidth(const char* label)
        {
            return std::max(64.0f, 26.0f + MeasureSize(label, true).x + 12.0f);
        }

		struct WrapRow
        {
            float spacingX = 8.0f;
            bool hasPrev = false;

            explicit WrapRow(float a_spacingX = 8.0f) noexcept : spacingX(a_spacingX) {}

            void Next(float a_itemWidth)
            {
                if (!hasPrev) {
                    hasPrev = true;
                    return;
                }
                smf::SameLine(0.0f, spacingX);
                if (smf::GetContentRegionAvail().x < a_itemWidth) {
                    smf::Dummy(ImVec2(0.0f, 0.0f));
                }
            }
        };

		void TextColoredWrapped(const ImVec4& a_col, const char* a_fmt, ...)
        {
            if (!a_fmt) return;
            va_list args;
            va_start(args, a_fmt);
            const std::string text = smf::detail::FormatV(a_fmt, args);
            va_end(args);
            smf::PushStyleColor(ImGuiCol_Text, a_col);
            smf::TextWrapped("%s", text.c_str());
            smf::PopStyleColor(1);
        }

		std::string FitTextToWidth(std::string_view a_text, float a_maxWidth)
        {
            if (a_maxWidth <= 20.0f || a_text.empty()) return {};
            std::string full(a_text);
            if (MeasureLabel(full.c_str()) <= a_maxWidth) return full;
            const std::string ell = "..";
            if (MeasureLabel(ell.c_str()) >= a_maxWidth) return ell;
            std::vector<std::size_t> cuts;
            cuts.push_back(0);
            for (std::size_t i = 0; i < a_text.size();) {
                const unsigned char c = static_cast<unsigned char>(a_text[i]);
                std::size_t step = 1;
                if ((c & 0xE0) == 0xC0) step = 2;
                else if ((c & 0xF0) == 0xE0) step = 3;
                else if ((c & 0xF8) == 0xF0) step = 4;
                i = std::min(a_text.size(), i + step);
                cuts.push_back(i);
            }
            std::size_t lo = 0;
            std::size_t hi = cuts.size() - 1;
            while (lo < hi) {
                const std::size_t mid = (lo + hi + 1) / 2;
                std::string cand(a_text.substr(0, cuts[mid]));
                cand += ell;
                if (MeasureLabel(cand.c_str()) <= a_maxWidth) lo = mid;
                else hi = mid - 1;
            }
            std::string out(a_text.substr(0, cuts[lo]));
            out += ell;
            return out;
        }

		std::vector<std::string> WrapTextLines(std::string_view a_text, float a_maxWidth)
        {
            std::vector<std::string> lines;
            if (a_text.empty()) return lines;
            if (a_maxWidth <= 40.0f) {
                lines.emplace_back(a_text);
                return lines;
            }
            std::size_t start = 0;
            while (start <= a_text.size()) {
                const std::size_t nl = a_text.find('\n', start);
                const std::string_view para = (nl == std::string_view::npos)
                    ? a_text.substr(start)
                    : a_text.substr(start, nl - start);
                if (para.empty()) {
                    lines.emplace_back();
                } else {
                    std::string current;
                    std::size_t pos = 0;
                    while (pos < para.size()) {
                        while (pos < para.size() && (para[pos] == ' ' || para[pos] == '\t' || para[pos] == '\r')) ++pos;
                        if (pos >= para.size()) break;
                        std::size_t end = pos;
                        while (end < para.size() && para[end] != ' ' && para[end] != '\t' && para[end] != '\r') ++end;
                        const std::string_view word = para.substr(pos, end - pos);
                        pos = end;
                        if (current.empty()) {
                            std::string w(word);
                            if (MeasureLabel(w.c_str()) <= a_maxWidth) {
                                current = std::move(w);
                            } else {
                                lines.push_back(FitTextToWidth(word, a_maxWidth));
                            }
                        } else {
                            std::string cand = current;
                            cand.push_back(' ');
                            cand.append(word);
                            if (MeasureLabel(cand.c_str()) <= a_maxWidth) {
                                current = std::move(cand);
                            } else {
                                lines.push_back(std::move(current));
                                std::string w(word);
                                if (MeasureLabel(w.c_str()) <= a_maxWidth) {
                                    current = std::move(w);
                                } else {
                                    lines.push_back(FitTextToWidth(word, a_maxWidth));
                                    current.clear();
                                }
                            }
                        }
                    }
                    if (!current.empty()) lines.push_back(std::move(current));
                }
                if (nl == std::string_view::npos) break;
                start = nl + 1;
            }
            if (lines.empty()) lines.emplace_back(a_text);
            return lines;
        }

		float DrawCenteredPill(
            ImDrawList* a_dl,
            ImVec2 a_anchor,
            bool a_anchorRight,
            float a_centerY,
            const char* a_text,
            const ImVec4& a_color,
            float a_bgAlpha = 0.22f,
            float a_borderAlpha = 0.72f,
            float a_padX = 8.0f,
            float a_padY = 3.0f,
            float a_minW = 24.0f,
            float a_rounding = 9.0f)
        {
            const ImVec2 ts = MeasureSize(a_text, true);
            const float pillW = std::max(a_minW, ts.x + a_padX * 2.0f);
            const float pillH = std::max(20.0f, ts.y + a_padY * 2.0f);
            const float x0 = a_anchorRight ? (a_anchor.x - pillW) : a_anchor.x;
            const float y0 = a_centerY - pillH * 0.5f;
            const ImVec2 pMin(x0, y0);
            const ImVec2 pMax(x0 + pillW, y0 + pillH);
            if (a_dl) {
                smf::DrawListAddRectFilled(a_dl, pMin, pMax, smf::ColorU32(a_color.x, a_color.y, a_color.z, a_bgAlpha), a_rounding);
                smf::DrawListAddRect(a_dl, pMin, pMax, smf::ColorU32(a_color.x, a_color.y, a_color.z, a_borderAlpha), a_rounding, ImDrawFlags_None, 1.0f);
                DrawLabel(ImVec2(x0 + (pillW - ts.x) * 0.5f, y0 + (pillH - ts.y) * 0.5f), a_color, a_text);
            }
            return pillW;
        }

        void Title(ImVec2 pos,float size,const ImVec4& color,const char* text)
        {
            if(auto fn=smf::GetAPI().titleText) fn(smf::GetWindowDrawList(),nullptr,size,pos,smf::ColorU32(color),text,nullptr,0,nullptr);
            else DrawLabel(pos,color,text);
        }

        bool DrawIconPillButton(
			const char* a_id,
			const char* a_label,
			IconId a_icon,
			const ImVec4& a_iconCol,
			bool a_active,
			float a_width = 0.0f)
		{
			const ImVec2 ts = MeasureSize(a_label, true);
			const float height = std::max(32.0f, ts.y + 10.0f);
			const float width = (a_width > 0.0f) ? a_width : std::max(64.0f, 26.0f + ts.x + 12.0f);

			const ImVec2 screenStart = smf::GetCursorScreenPos();
			const bool clicked = smf::InvisibleButton(a_id, ImVec2(width, height));
			const bool hovered = smf::IsItemHovered();

			ImDrawList* dl = smf::GetWindowDrawList();
			const ImVec4 acc = AccentColorVec(1.0f);
			const ImU32 bgCol = a_active
				? smf::ColorU32(acc.x, acc.y, acc.z, 0.90f)
				: (hovered ? smf::ColorU32(0.18f, 0.21f, 0.26f, 0.92f) : smf::ColorU32(0.10f, 0.12f, 0.16f, 0.72f));
			const ImU32 borderCol = a_active
				? smf::ColorU32(acc.x, acc.y, acc.z, 1.0f)
				: (hovered ? smf::ColorU32(a_iconCol.x, a_iconCol.y, a_iconCol.z, 0.75f) : smf::ColorU32(1.0f, 1.0f, 1.0f, 0.10f));
			const ImVec4 fgVec = a_active ? ImVec4(0.08f, 0.06f, 0.08f, 1.0f) : ImVec4(0.92f, 0.90f, 0.94f, 1.0f);
			const ImU32 iconU32 = a_active ? smf::ColorU32(fgVec) : smf::ColorU32(a_iconCol);

			smf::DrawListAddRectFilled(dl, screenStart, ImVec2(screenStart.x + width, screenStart.y + height), bgCol, 4.0f);
			smf::DrawListAddRect(dl, screenStart, ImVec2(screenStart.x + width, screenStart.y + height), borderCol, 4.0f, ImDrawFlags_None, 1.0f);
			DrawVectorIcon(dl, a_icon, ImVec2(screenStart.x + 15.0f, screenStart.y + height * 0.5f), 14.0f, iconU32, 1.4f);

			const std::string fitted = FitTextToWidth(a_label, std::max(24.0f, width - 34.0f));
			const ImVec2 fts = MeasureSize(fitted.c_str(), true);
			DrawLabel(ImVec2(screenStart.x + 26.0f, screenStart.y + (height - fts.y) * 0.5f), fgVec, fitted.c_str());
			return clicked;
		}

		void DrawAccentButtonColor(bool a_highlight)
		{
			if (a_highlight) {
				const ImVec4 acc = AccentColorVec(0.90f);
				const ImVec4 accHover(
					std::min(1.0f, acc.x * 1.12f),
					std::min(1.0f, acc.y * 1.12f),
					std::min(1.0f, acc.z * 1.12f),
					1.0f);
				smf::PushStyleColor(ImGuiCol_Button, acc);
				smf::PushStyleColor(ImGuiCol_ButtonHovered, accHover);
				smf::PushStyleColor(ImGuiCol_ButtonActive, acc);
				smf::PushStyleColor(ImGuiCol_Text, ImVec4(0.08f, 0.06f, 0.08f, 1.0f));
			}
		}

		void PopAccentButtonColor(bool a_highlight)
		{
			if (a_highlight) {
				smf::PopStyleColor(4);
			}
		}

		void DrawSourcePillButton(const char* a_label, bool a_active, int a_filterVal)
		{
			DrawAccentButtonColor(a_active);
			smf::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.0f);
			if (smf::Button(a_label)) {
				g_sourceFilter = a_filterVal;
			}
			smf::PopStyleVar(1);
			PopAccentButtonColor(a_active);
		}

		void DrawMetricCard(
			const char* a_id,
			const char* a_label,
			const char* a_value,
			IconId a_icon,
			const ImVec4& a_col,
			float a_width,
			float a_height)
		{
			const ImVec2 screenStart = smf::GetCursorScreenPos();
			smf::InvisibleButton(a_id, ImVec2(a_width, a_height));
			const bool hovered = smf::IsItemHovered();

			ImDrawList* dl = smf::GetWindowDrawList();
			const ImVec2 pMax(screenStart.x + a_width, screenStart.y + a_height);
			const ImU32 bgCol = hovered
				? smf::ColorU32(0.14f, 0.17f, 0.21f, 0.90f)
				: smf::ColorU32(0.075f, 0.092f, 0.125f, 0.84f);
			const ImU32 borderCol = smf::ColorU32(a_col.x, a_col.y, a_col.z, hovered ? 0.65f : 0.30f);

			smf::DrawListAddRectFilled(dl, screenStart, pMax, bgCol, 9.0f);
			smf::DrawListAddRect(dl, screenStart, pMax, borderCol, 9.0f, ImDrawFlags_None, 1.0f);
			smf::DrawListAddRectFilled(dl, screenStart, ImVec2(screenStart.x + a_width, screenStart.y + 3.0f), smf::ColorU32(a_col.x, a_col.y, a_col.z, 0.85f), 2.0f);

			DrawIconBadge(
				dl,
				a_icon,
				ImVec2(screenStart.x + 11.0f, screenStart.y + 15.0f),
				30.0f,
				smf::ColorU32(a_col.x, a_col.y, a_col.z, 0.18f),
				smf::ColorU32(a_col.x, a_col.y, a_col.z, 0.45f),
				smf::ColorU32(a_col),
				7.0f,
				0.60f,
				1.5f);

			const float textMaxW = std::max(40.0f, a_width - 58.0f);
			const std::string fittedLbl = FitTextToWidth(a_label, textMaxW);
			const std::string fittedVal = FitTextToWidth(a_value, textMaxW);
			const float lblH = MeasureSize(fittedLbl.c_str(), true).y;
			const float valH = MeasureSize(fittedVal.c_str(), true).y;
			const float totalTextH = lblH + 4.0f + valH;
			const float topY = screenStart.y + (a_height - totalTextH) * 0.5f;
			DrawLabel(ImVec2(screenStart.x + 50.0f, topY), ImVec4(0.78f, 0.78f, 0.82f, 1.0f), fittedLbl.c_str());
			DrawLabel(ImVec2(screenStart.x + 50.0f, topY + lblH + 4.0f), a_col, fittedVal.c_str());
		}

		bool DrawNavRailItem(
			const char* a_id,
			const char* a_label,
			IconId a_icon,
			bool a_active,
			const char* a_badgeText = nullptr,
			const ImVec4& a_badgeCol = ImVec4(0.95f, 0.68f, 0.28f, 1.0f))
		{
			const float width = smf::GetContentRegionAvail().x;
			const ImVec2 labelSize = MeasureSize(a_label, true);
			const float height = std::max(38.0f, labelSize.y + 14.0f);

			const ImVec2 screenStart = smf::GetCursorScreenPos();
			const float actualW = std::max(120.0f, width);
			const bool clicked = smf::InvisibleButton(a_id, ImVec2(actualW, height));
			const bool hovered = smf::IsItemHovered();

			ImDrawList* dl = smf::GetWindowDrawList();
			const ImVec4 acc = AccentColorVec(1.0f);
			const ImVec2 pMax(screenStart.x + actualW, screenStart.y + height);
			const float centerY = screenStart.y + height * 0.5f;

			if (a_active) {
				smf::DrawListAddRectFilled(dl, screenStart, pMax, smf::ColorU32(acc.x, acc.y, acc.z, 0.22f), 7.0f);
				smf::DrawListAddRect(dl, screenStart, pMax, smf::ColorU32(acc.x, acc.y, acc.z, 0.55f), 7.0f, ImDrawFlags_None, 1.0f);
				smf::DrawListAddRectFilled(
					dl,
					ImVec2(screenStart.x, screenStart.y + 6.0f),
					ImVec2(screenStart.x + 4.0f, screenStart.y + height - 6.0f),
					smf::ColorU32(acc),
					2.0f);
			} else if (hovered) {
				smf::DrawListAddRectFilled(dl, screenStart, pMax, smf::ColorU32(1.0f, 1.0f, 1.0f, 0.07f), 7.0f);
			}

			const ImVec4 iconVec = a_active ? acc : (hovered ? ImVec4(0.96f, 0.94f, 0.98f, 1.0f) : ImVec4(0.66f, 0.76f, 0.84f, 1.0f));
			const ImVec4 textVec = a_active ? ImVec4(0.98f, 0.96f, 0.99f, 1.0f) : (hovered ? ImVec4(0.94f, 0.91f, 0.96f, 1.0f) : ImVec4(0.72f, 0.80f, 0.86f, 1.0f));

			DrawVectorIcon(
				dl,
				a_icon,
				ImVec2(screenStart.x + 21.0f, centerY),
				17.0f,
				smf::ColorU32(iconVec),
				1.5f);

			float badgeReserve = 8.0f;
			if (a_badgeText && a_badgeText[0] != '\0') {
				const float pillW = DrawCenteredPill(
					dl,
					ImVec2(pMax.x - 10.0f, centerY),
					true,
					centerY,
					a_badgeText,
					a_badgeCol,
					0.24f,
					0.72f,
					8.0f,
					3.0f,
					24.0f,
					9.0f);
				badgeReserve = pillW + 16.0f;
			}

			const std::string fittedLabel = FitTextToWidth(a_label, std::max(32.0f, actualW - 38.0f - badgeReserve));
			DrawLabel(ImVec2(screenStart.x + 38.0f, centerY - labelSize.y * 0.5f), textVec, fittedLabel.c_str());

			return clicked;
		}

		void DrawSettingControl(SettingItem& a_item)
		{
			smf::PushID(a_item.key.c_str());

			const std::string displayLabel = (a_item.dirty ? "* " : "") + a_item.label + "###value";
			if (a_item.dirty) {
				smf::PushStyleColor(ImGuiCol_Text, AccentColorVec(1.0f));
			}

			switch (a_item.type) {
			case SettingType::Bool:
				smf::Checkbox(displayLabel.c_str(), &a_item.boolVal);
				break;

			case SettingType::Float: {
				float minV = a_item.minVal;
				float maxV = a_item.maxVal;
				if (a_item.floatVal < minV) {
					minV = a_item.floatVal;
				}
				if (a_item.floatVal > maxV) {
					maxV = a_item.floatVal;
				}
				if (maxV <= minV) {
					maxV = minV + 1.0f;
				}
				const char* fmt = (a_item.stepVal < 0.02f) ? "%.3f" : "%.2f";
				constexpr auto bound = std::numeric_limits<float>::max() / 2.0f;
				if (std::isfinite(a_item.floatVal) && minV >= -bound && maxV <= bound && maxV > minV)
					smf::SliderFloat(displayLabel.c_str(), &a_item.floatVal, minV, maxV, fmt);
				else
					smf::Text("%s: %g", a_item.label.c_str(), static_cast<double>(a_item.floatVal));
				break;
			}

			case SettingType::Int: {
				constexpr int minAllowed = std::numeric_limits<int>::min() / 2;
				constexpr int maxAllowed = std::numeric_limits<int>::max() / 2;
				if (!std::isfinite(a_item.minVal) || !std::isfinite(a_item.maxVal) ||
				    static_cast<double>(a_item.minVal) < minAllowed || static_cast<double>(a_item.maxVal) > maxAllowed ||
				    a_item.intVal < minAllowed || a_item.intVal >= maxAllowed) {
					smf::Text("%s: %d", a_item.label.c_str(), a_item.intVal);
					break;
				}
				int minI = static_cast<int>(std::floor(a_item.minVal));
				int maxI = static_cast<int>(std::ceil(a_item.maxVal));
				if (a_item.intVal < minI) {
					minI = a_item.intVal;
				}
				if (a_item.intVal > maxI) {
					maxI = a_item.intVal;
				}
				if (maxI <= minI) {
					maxI = std::min(maxAllowed, minI + 10);
				}
				smf::SliderInt(displayLabel.c_str(), &a_item.intVal, minI, maxI);
				break;
			}

			case SettingType::Enum: {
				if (!a_item.options.empty()) {
					std::string packed;
					for (const auto& opt : a_item.options) {
						packed.append(opt);
						packed.push_back('\0');
					}
					packed.push_back('\0');
					int selected = std::clamp(a_item.intVal, 0, static_cast<int>(a_item.options.size()) - 1);
					if (smf::Combo(displayLabel.c_str(), &selected, packed.c_str())) a_item.intVal = selected;
				} else {
					smf::SliderInt(displayLabel.c_str(), &a_item.intVal, 0, 100);
				}
				break;
			}

			case SettingType::String: {
				if (a_item.stringVal.size() > 65535 || a_item.stringVal.find_first_of("\0\r\n", 0, 3) != std::string::npos) {
					smf::Text("%s: %zu bytes", a_item.label.c_str(), a_item.stringVal.size());
					break;
				}
				std::vector<char> buf(a_item.stringVal.size() + 512);
				std::memcpy(buf.data(), a_item.stringVal.data(), a_item.stringVal.size());
				if (smf::InputText(displayLabel.c_str(), buf.data(), buf.size())) {
					a_item.stringVal.assign(buf.data());
				}
				break;
			}
			}

			if (a_item.dirty) {
				smf::PopStyleColor(1);
			}

			if (smf::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
				const std::string keyName = a_item.iniKey.empty() ? a_item.key : a_item.iniKey;
				if (!a_item.tooltip.empty()) {
					const std::string tip = a_item.tooltip + "\n[" + a_item.section + "] " + keyName;
					smf::SetTooltip("%s", tip.c_str());
				} else {
					const std::string meta = "[" + a_item.section + "] " + keyName;
					smf::SetTooltip("%s", meta.c_str());
				}
			}

			smf::PopID();
		}

		void DrawNavRailLocked()
		{
			const ImVec4 acc = AccentColorVec(1.0f);
			const ImVec4 mutedText(0.64f, 0.60f, 0.68f, 1.0f);
			const std::size_t dirtyCount = CountDirtyModsLocked();
			std::size_t okCount = 0;
			std::size_t warnCount = 0;
			std::size_t critCount = 0;
			CountDiagnosticsLocked(okCount, warnCount, critCount);
			char dirtyBadge[24]{};
			if (dirtyCount > 0) {
				std::snprintf(dirtyBadge, sizeof(dirtyBadge), "%zu*", dirtyCount);
			}

			char diagBadge[24]{};
			ImVec4 diagBadgeCol(0.34f, 0.86f, 0.56f, 1.0f);
			if (g_diagLoaded) {
				if (critCount > 0) {
					std::snprintf(diagBadge, sizeof(diagBadge), "%zu!", critCount);
					diagBadgeCol = SeverityColor(DiagSeverity::Critical);
				} else if (warnCount > 0) {
					std::snprintf(diagBadge, sizeof(diagBadge), "%zu", warnCount);
					diagBadgeCol = SeverityColor(DiagSeverity::Warning);
				}
			}

			if (DrawNavRailItem("##nav_dash", LocalFormat("nav.dashboard"), IconId::Home, g_activePage == NavPage::Dashboard)) {
				g_activePage = NavPage::Dashboard;
			}
			if (DrawNavRailItem(
					"##nav_hub",
					LocalFormat("nav.mod_hub"),
					IconId::Other,
					g_activePage == NavPage::ModHub,
					dirtyCount > 0 ? dirtyBadge : nullptr,
					acc)) {
				g_activePage = NavPage::ModHub;
			}
			char rmBadge[24]{};
			ImVec4 rmBadgeCol = SeverityColor(DiagSeverity::Warning);
			if (g_rmHealthLoaded) {
				if (g_rmHealth.nogginConflict) {
					std::snprintf(rmBadge, sizeof(rmBadge), "!");
					rmBadgeCol = SeverityColor(DiagSeverity::Critical);
				} else if (g_rmHealth.pendingFixes > 0) {
					std::snprintf(rmBadge, sizeof(rmBadge), "%d", g_rmHealth.pendingFixes);
					rmBadgeCol = SeverityColor(DiagSeverity::Warning);
				}
			}
			if (DrawNavRailItem(
					"##nav_racemenu",
					Tr("nav.racemenu"),
					IconId::Body,
					g_activePage == NavPage::RaceMenu,
					rmBadge[0] ? rmBadge : nullptr,
					rmBadgeCol)) {
				g_activePage = NavPage::RaceMenu;
			}
			if (DrawNavRailItem("##nav_search", LocalFormat("nav.global_search"), IconId::Search, g_activePage == NavPage::GlobalSearch)) {
				g_activePage = NavPage::GlobalSearch;
			}
			char hotkeyBadge[24]{};
			if (g_hotkeyIndex.conflictKeyCount > 0) {
				std::snprintf(hotkeyBadge, sizeof(hotkeyBadge), "%zu!", g_hotkeyIndex.conflictKeyCount);
			}
			if (DrawNavRailItem(
					"##nav_hotkeys",
					LocalFormat("nav.hotkeys"),
					IconId::Keyboard,
					g_activePage == NavPage::Hotkeys,
					hotkeyBadge[0] ? hotkeyBadge : nullptr,
					SeverityColor(DiagSeverity::Critical))) {
				g_activePage = NavPage::Hotkeys;
			}
			if (DrawNavRailItem("##nav_quick", LocalFormat("nav.quick_actions"), IconId::Bolt, g_activePage == NavPage::QuickActions)) {
				g_activePage = NavPage::QuickActions;
			}
			if (DrawNavRailItem(
					"##nav_diag",
					LocalFormat("nav.diagnostics"),
					IconId::Shield,
					g_activePage == NavPage::Diagnostics,
					diagBadge[0] ? diagBadge : nullptr,
					diagBadgeCol)) {
				g_activePage = NavPage::Diagnostics;
			}
			if (DrawNavRailItem("##nav_history", Tr("nav.time_machine"), IconId::Other, g_activePage == NavPage::History)) {
				g_activePage = NavPage::History;
			}
			if (DrawNavRailItem("##nav_theme", LocalFormat("nav.theme_hook"), IconId::Palette, g_activePage == NavPage::ThemeHook)) {
				g_activePage = NavPage::ThemeHook;
			}

			smf::Spacing();
			smf::Separator();
			smf::Spacing();

			const std::size_t totalSettings = CountTotalSettingsLocked();
			const ThemeConfig& cfg = GetThemeConfig();
			TextColoredWrapped(mutedText, LocalFormat("ui.mods", "%zu"), g_mods.size());
			TextColoredWrapped(mutedText, LocalFormat("ui.settings", "%zu"), totalSettings);
			TextColoredWrapped(mutedText, LocalFormat("ui.favorites", "%zu"), cfg.favorites.size());
			if (dirtyCount > 0) {
				TextColoredWrapped(acc, LocalFormat("ui.unsaved", "%zu"), dirtyCount);
			}

			smf::Spacing();
			if (smf::Button(LocalFormat("ui.rescan_rail"), ImVec2(-1.0f, 0.0f))) {
				if (RequireClean()) RescanModsLocked();
			}
			if (g_overlay && smf::Button(g_overlay->IsOpen.load() ? LocalFormat("ui.close_overlay") : LocalFormat("ui.open_overlay"), ImVec2(-1.0f, 0.0f))) {
				g_overlay->IsOpen = !g_overlay->IsOpen.load();
			}
		}

		#include "NordicLandscape.h"

        void ExecuteAutopilotLocked(std::string& a_statusText, bool& a_isError, bool& a_isSuccess)
        {
            if (g_dataDir.empty() || g_mods.empty()) {
                return;
            }
            EnsureHotkeyIndexLocked();
            const std::filesystem::path appliedPath =
                g_dataDir / L"SKSE" / L"Plugins" / L"AetheriumHub" / L"applied_presets.json";
            const auto res = RunFullAutopilot(g_dataDir, g_mods, g_hotkeyIndex, appliedPath);
            InvalidateDirtyMetricsLocked();
            EnsureHotkeyIndexLocked();
            RefreshDiagnosticsLocked();
            g_cachedOverlapsGen = 0;
            g_cachedPendingAutoGen = 0;
            if (!res.ok) {
                a_statusText = std::string(Tr("autoconfig.applied_err")) + res.error;
                a_isError = true;
                a_isSuccess = false;
            } else if (res.changesApplied == 0) {
                a_statusText = Tr("autopilot.nothing");
                a_isError = false;
                a_isSuccess = true;
            } else {
                char msg[192]{};
                std::snprintf(msg, sizeof(msg), Tr("autopilot.done"), res.changesApplied);
                a_statusText = msg;
                a_isError = false;
                a_isSuccess = true;
            }
        }

        std::filesystem::path dialogLog;
        DialogSummary dialogs;

        void DrawDashboardPageLocked()
        {
            if (!g_diagLoaded) RefreshDiagnosticsLocked();
            EnsureHotkeyIndexLocked();
            const ImVec4 acc = AccentColorVec();
            const ImVec4 mutedText(.68f,.77f,.84f,1);
            const ImVec4 snow(.95f,.98f,1,1);
            const auto width = std::max(120.f,smf::GetContentRegionAvail().x);
            const auto start = smf::GetCursorPos();
            const auto pos = smf::GetCursorScreenPos();
            const auto snaps = SnapshotHistory();
            const char* optLbl = Tr("autopilot.optimize_btn");
            const char* searchLbl = Tr("autopilot.search_btn");
            const char* undoLbl = Tr("autopilot.undo_btn");
            const float heroInnerW = std::max(180.f, width - 48.f);
            const float wOpt = std::min(heroInnerW, std::max(140.f, CalcButtonWidth(optLbl)));
            const float wSearch = std::min(heroInnerW, std::max(120.f, CalcButtonWidth(searchLbl)));
            const float wUndo = std::min(heroInnerW, std::max(120.f, CalcButtonWidth(undoLbl)));
            float hRowX = 0.f;
            int hBtnRows = 1;
            const auto countHeroBtn = [&](float bw) {
                if (hRowX == 0.f) { hRowX = bw; return; }
                if (hRowX + 8.f + bw > heroInnerW) { ++hBtnRows; hRowX = bw; }
                else { hRowX += 8.f + bw; }
            };
            countHeroBtn(wOpt);
            countHeroBtn(wSearch);
            if (!snaps.empty()) countHeroBtn(wUndo);
            const float btnH = std::max(36.f, MeasureSize(optLbl, true).y + 12.f);
            const float heroH = (hBtnRows > 1) ? (146.f + static_cast<float>(hBtnRows) * (btnH + 6.f)) : 190.f;
            NordicLandscape(pos,width,heroH);
            smf::Dummy(ImVec2(width,heroH));
            const auto after = smf::GetCursorPos();
            char summary[128]{};
            std::snprintf(summary,sizeof(summary),LocalFormat("ui.mods_settings","%zu%zu"),g_mods.size(),CountTotalSettingsLocked());
            DrawLabel({pos.x+24,pos.y+22},mutedText,"A E T H E R I U M     /     3.7.3");
            Title({pos.x+22,pos.y+45},width<600 ? 26.f : 34.f,snow,FitTextToWidth(Tr("scan.title"), heroInnerW).c_str());
            DrawLabel({pos.x+24,pos.y+98},snow,FitTextToWidth(summary, heroInnerW).c_str());
            {
                WrapRow hWrap(8.0f);
                float curX = 0.0f;
                float curY = 134.0f;
                const auto placeHeroBtn = [&](float bw) {
                    if (curX == 0.0f) {
                        smf::SetCursorPos({start.x + 24.0f, start.y + curY});
                        curX = bw;
                    } else if (curX + 8.0f + bw <= heroInnerW) {
                        smf::SameLine(0.0f, 8.0f);
                        curX += 8.0f + bw;
                    } else {
                        curY += btnH + 6.0f;
                        smf::SetCursorPos({start.x + 24.0f, start.y + curY});
                        curX = bw;
                    }
                    (void)hWrap;
                };
                placeHeroBtn(wOpt);
                DrawAccentButtonColor(true);
                const bool optimize = smf::Button(optLbl,{wOpt,btnH});
                PopAccentButtonColor(true);
                if (optimize && RequireClean()) {
                    ExecuteAutopilotLocked(g_dashStatusText, g_dashStatusIsError, g_dashStatusIsSuccess);
                }
                placeHeroBtn(wSearch);
                if (smf::Button(searchLbl,{wSearch,btnH})) g_requestPalette=true;
                if (!snaps.empty()) {
                    placeHeroBtn(wUndo);
                    if (smf::Button(undoLbl,{wUndo,btnH})) {
                        if (RollbackSnapshot(snaps.front(), g_mods)) {
                            InvalidateDirtyMetricsLocked();
                            EnsureHotkeyIndexLocked();
                            RefreshDiagnosticsLocked();
                            g_cachedOverlapsGen = 0;
                            g_cachedPendingAutoGen = 0;
                            g_dashStatusText = Tr("autopilot.undone");
                            g_dashStatusIsError = false;
                            g_dashStatusIsSuccess = true;
                        }
                    }
                }
            }
            smf::SetCursorPos(after);
            // Sleek Autopilot Status Strip (synced with BuildAutoConfigPlan)
            {
                if (g_cachedOverlapsGen != g_scanGen) {
                    g_cachedOverlaps = DetectSystemOverlaps(g_dataDir, g_mods);
                    g_cachedOverlapsGen = g_scanGen;
                }
                if (g_cachedPendingAutoGen != g_scanGen) {
                    const std::filesystem::path appliedPath =
                        g_dataDir / L"SKSE" / L"Plugins" / L"AetheriumHub" / L"applied_presets.json";
                    const auto presets = DiscoverAuthorPresets(g_dataDir, g_mods, appliedPath);
                    AutoConfigOptions opts{};
                    opts.silenceDebugLogs = true;
                    opts.resolveHotkeyConflicts = true;
                    opts.applyAuthorPresets = true;
                    const auto plan = BuildAutoConfigPlan(g_mods, g_hotkeyIndex, presets, opts, g_dataDir);
                    g_cachedPendingAutoCount = plan.size();
                    g_cachedPendingAutoGen = g_scanGen;
                }
                std::size_t stripOk = 0, stripWarn = 0, stripCrit = 0;
                CountDiagnosticsLocked(stripOk, stripWarn, stripCrit);
                const std::size_t hotkeyConflicts = g_hotkeyIndex.conflictKeyCount;
                const std::size_t diagIssues = stripWarn + stripCrit;
                if (g_cachedPendingAutoCount > 0) {
                    char strip[192]{};
                    std::snprintf(strip, sizeof(strip), Tr("autopilot.ready_count"), g_cachedPendingAutoCount);
                    TextColoredWrapped(SeverityColor(DiagSeverity::Warning), "%s", strip);
                } else if (hotkeyConflicts == 0 && diagIssues == 0) {
                    TextColoredWrapped(SeverityColor(DiagSeverity::Ok), "%s", Tr("autopilot.all_good"));
                } else {
                    const char* fmt = LocalFormat("autopilot.review_counts", "%zu%zu");
                    if (std::strcmp(fmt, "autopilot.review_counts") == 0) {
                        fmt = (CurrentLanguage() == "de")
                            ? "%zu Hotkey-Konflikt(e)  |  %zu Diagnose-Hinweis(e) prüfen"
                            : "%zu hotkey conflict(s)  |  %zu diagnostic item(s) to review";
                    }
                    char strip[256]{};
                    std::snprintf(strip, sizeof(strip), fmt, hotkeyConflicts, diagIssues);
                    TextColoredWrapped(SeverityColor(DiagSeverity::Warning), "%s", strip);
                }
            }
            if (CountDirtyModsLocked()) {
                char save[96]{};
                std::snprintf(save,sizeof(save),LocalFormat("ui.save_all","%zu"),CountDirtyModsLocked());
                if (smf::Button(save)) SaveAllDirtyModsLocked(g_dashStatusText,g_dashStatusIsError,g_dashStatusIsSuccess);
            }
            if (!g_dashStatusText.empty() && (g_compared || g_dashStatusIsError || g_dashStatusText!=g_hubStatusText)) TextColoredWrapped(g_dashStatusIsError ? SeverityColor(DiagSeverity::Critical) : mutedText,"%s",g_dashStatusText.c_str());
            if (g_compared) {
                if (g_delta.rows.empty()) smf::TextUnformatted(Tr("scan.same"));
                else {
                    const auto label=std::string(Tr("scan.delta"))+"    "+std::to_string(g_delta.rows.size())+"###delta";
                    if (smf::CollapsingHeader(label.c_str(),ImGuiTreeNodeFlags_DefaultOpen)) {
                        if (smf::BeginChild("##deltaRows",{0,148})) {
                            for (const auto& row:g_delta.rows) {
                                const bool gone=row.state==ScanState::Removed;
                                smf::PushID(row.id.c_str());
                                smf::TextColored(acc,"%s",Tr(gone?"scan.gone":row.state==ScanState::Added?"scan.add":"scan.changed"));
                                smf::SameLine();
                                if (gone) smf::TextUnformatted(row.displayName.c_str());
                                else if (smf::Selectable(row.displayName.c_str())) JumpToModLocked(row.id);
                                smf::PopID();
                            }
                        }
                        smf::EndChild();
                    }
                }
            }
            std::size_t ok=0,warn=0,crit=0;
            CountDiagnosticsLocked(ok,warn,crit);
            smf::Spacing();
            smf::SeparatorText(Tr("scan.tools"));
            const bool wide=width>=870;
            const float w=wide?(width-16)/3:width;
            const auto link=[&](const char* key,std::size_t count,IconId icon) {
                const auto at=smf::GetCursorScreenPos();
                const bool hit=smf::InvisibleButton(key,{w,60});
                auto* dl=smf::GetWindowDrawList();
                smf::DrawListAddRectFilled(dl,at,{at.x+w,at.y+60},smf::ColorU32(.46f,.72f,.91f,smf::IsItemHovered()?.22f:.08f),4);
                DrawVectorIcon(dl,icon,{at.x+24,at.y+30},20,smf::ColorU32(acc),1.6f);
                const std::string cntStr=std::to_string(count);
                const ImVec2 cntSz=MeasureSize(cntStr.c_str(),true);
                const std::string lbl=FitTextToWidth(Tr(key),std::max(40.f,w-46.f-cntSz.x-30.f));
                const ImVec2 lblSz=MeasureSize(lbl.c_str(),true);
                DrawLabel({at.x+46,at.y+(60.f-lblSz.y)*0.5f},snow,lbl.c_str());
                DrawLabel({at.x+w-cntSz.x-20.f,at.y+(60.f-cntSz.y)*0.5f},acc,cntStr.c_str());
                return hit;
            };
            if(link("scan.mcm",g_mcmCount + g_classicMcmCount,IconId::Other)){
                g_activePage=NavPage::ModHub;
                g_sourceFilter=1;
                g_domainFilter=-1;
                g_favoritesOnly=false;
                g_searchBuf[0]=0;
            }
            if(wide) smf::SameLine(0,8);
            if(link("dashboard.hotkey_conflicts",g_hotkeyIndex.conflictKeyCount,IconId::Keyboard)) {
                g_activePage=NavPage::Hotkeys;
                g_hotkeyFilter=0;
            }
            if(wide) smf::SameLine(0,8);
            if(link("nav.diagnostics",warn+crit,IconId::Shield)) g_activePage=NavPage::Diagnostics;
            smf::Spacing();
            const bool de = CurrentLanguage() == "de";
            smf::SeparatorText(de ? "Dialoge" : "Dialogs");
            if (smf::Button(de ? "Meldungen prüfen" : "Check messages")) dialogs = ReadDialogs(dialogLog);
            if (dialogs.messages) {
                smf::TextWrapped(de ? "%u Meldungen, davon %u mit Auswahl (letztes MiB im SKSE-Log)" : "%u messages, %u with choices (last MiB of SKSE log)", dialogs.messages, dialogs.choices);
                smf::TextWrapped("The First Bindings: %u   Arcane Bonds: %u   SkyrimNet: %u", dialogs.bindings, dialogs.arcane, dialogs.skyrimnet);
            } else {
                smf::TextWrapped(de ? "Keine bestätigten Dialoge. Antworten bleiben im Spiel." : "No confirmed dialogs. Respond in game.");
            }
            smf::SeparatorText(LocalFormat("dashboard.domain_breakdown"));
            for(int i=0;i<kDomainCount;++i) {
                const auto idx=static_cast<std::size_t>(i);
                const auto& st=g_cachedDomainStats[idx];
                const auto dom=kAllDomains[idx];
                const auto at=smf::GetCursorScreenPos();
                const auto id="##group_"+std::to_string(i);
                if (smf::InvisibleButton(id.c_str(),{width,36})) {
                    g_domainFilter=i;
                    g_favoritesOnly=false;
                    g_sourceFilter=0;
                    g_searchBuf[0]=0;
                    g_activePage=NavPage::ModHub;
                }
                auto* dl=smf::GetWindowDrawList();
                if(smf::IsItemHovered()) smf::DrawListAddRectFilled(dl,at,{at.x+width,at.y+36},smf::ColorU32(.45f,.68f,.9f,.12f),3);
                std::snprintf(summary,sizeof(summary),LocalFormat("ui.mods_settings","%zu%zu"),st.mods,st.settings);
                const std::string sumFit=FitTextToWidth(summary,width*0.44f);
                const ImVec2 sumSz=MeasureSize(sumFit.c_str(),true);
                const float sumX=at.x+width-sumSz.x-10.f;
                const bool showBar=width>680.f;
                const float barStart=at.x+width*0.36f;
                const float barEnd=sumX-16.f;
                const float lblMaxW=showBar?std::max(60.f,barStart-at.x-54.f):std::max(60.f,sumX-at.x-54.f);
                const std::string domFit=FitTextToWidth(DomainLabel(dom),lblMaxW);
                const ImVec2 domSz=MeasureSize(domFit.c_str(),true);
                DrawVectorIcon(dl,DomainIcon(dom),{at.x+18,at.y+18},17,smf::ColorU32(st.mods?acc:mutedText),1.5f);
                DrawLabel({at.x+42,at.y+(36.f-domSz.y)*0.5f},st.mods?snow:mutedText,domFit.c_str());
                if(showBar && barEnd>barStart+48.f) {
                    const float barW=barEnd-barStart;
                    smf::DrawListAddRectFilled(dl,{barStart,at.y+16},{barStart+barW,at.y+20},smf::ColorU32(.6f,.76f,.9f,.14f),2);
                    if (st.mods) smf::DrawListAddRectFilled(dl,{barStart,at.y+16},{barStart+barW*static_cast<float>(st.mods)/static_cast<float>(std::max<std::size_t>(1,g_mods.size())),at.y+20},smf::ColorU32(acc),2);
                }
                DrawLabel({sumX,at.y+(36.f-sumSz.y)*0.5f},mutedText,sumFit.c_str());
            }
            smf::Spacing();
            const auto fileTitle=std::string(Tr("scan.files"))+"    "+std::to_string(g_menuFiles.size())+"###files";
            if(smf::CollapsingHeader(fileTitle.c_str())){
                smf::TextWrapped("%s",Tr("scan.note"));
                static char filter[128]{};
                smf::InputTextWithHint("##filesQuery",Tr("scan.search"),filter,sizeof(filter));
                const auto query=ToLowerAscii(filter);
                bool any=false;
                for(const auto& file:g_menuFiles) if(query.empty()||ContainsCI(file,query)){
                    smf::TextUnformatted(file.c_str());
                    any=true;
                }
                if(!any) smf::TextUnformatted(Tr("scan.empty"));
            }
            smf::SeparatorText(LocalFormat("ui.favorites_81"));
			ThemeConfig& cfg = GetThemeConfig();
			if (cfg.favorites.empty()) {
				TextColoredWrapped(mutedText, LocalFormat("ui.use_the_star_in_mod_hub_to_add_favorites_her"));
			} else {
				const ImVec4 starGold(0.98f, 0.80f, 0.28f, 1.0f);
				WrapRow favRow(8.0f);
				int shown = 0;
				for (const std::string& favId : cfg.favorites) {
					for (std::size_t i = 0; i < g_mods.size(); ++i) {
						if (g_mods[i].id == favId) {
							char pillId[64]{};
							std::snprintf(pillId, sizeof(pillId), "##fav_jump_%d", shown);
							const std::string lbl = TruncateLabel(g_mods[i].displayName, 28);
							favRow.Next(CalcIconPillWidth(lbl.c_str()));
							if (DrawIconPillButton(pillId, lbl.c_str(), IconId::StarFilled, starGold, false)) {
								JumpToModLocked(g_mods[i].id);
							}
							++shown;
							break;
						}
					}
				}
			}
		}

		void Flow(float need)
        {
            smf::SameLine(0,6);
            if (smf::GetContentRegionAvail().x < need) smf::Dummy({0,0});
        }

        void DrawModHubPageLocked()
		{
			const ImVec4 accent = AccentColorVec(1.0f);
			const ImVec4 mutedText(0.68f, 0.77f, 0.84f, 1.0f);
			const ImVec4 successCol = SeverityColor(DiagSeverity::Ok);
			const ImVec4 errorCol = SeverityColor(DiagSeverity::Critical);
			const ImVec4 starGold(0.98f, 0.80f, 0.28f, 1.0f);
			ThemeConfig& cfg = GetThemeConfig();
			{
				const char* hubTitle = LocalFormat("nav.mod_hub");
				char hubStats[128]{};
				std::snprintf(hubStats, sizeof(hubStats), LocalFormat("ui.mods_settings_85", "%zu%zu"), g_mods.size(), CountTotalSettingsLocked());
				WrapRow hdrRow(8.0f);
				hdrRow.Next(MeasureLabel(hubTitle));
				smf::TextColored(accent, "%s", hubTitle);
				hdrRow.Next(MeasureLabel(hubStats));
				TextColoredWrapped(mutedText, "%s", hubStats);
			}

			smf::Spacing();
			{
				const float availW = std::max(200.0f, smf::GetContentRegionAvail().x);
				const char* rescanLbl = LocalFormat("ui.rescan_hub");
				const float rescanW = CalcButtonWidth(rescanLbl);
				const bool stackSearch = availW < (rescanW + 180.0f);
				if (auto fn = smf::GetAPI().igSetNextItemWidth) {
					fn(stackSearch ? availW : std::max(140.0f, availW - rescanW - 8.0f));
				}
				smf::InputTextWithHint("##uuih_search", LocalFormat("hub.search_placeholder"), g_searchBuf, sizeof(g_searchBuf));
				if (!stackSearch) smf::SameLine(0.0f, 8.0f);
				if (smf::Button(rescanLbl)) {
					if (RequireClean()) RescanModsLocked();
				}
			}
			smf::Spacing();
			{
				WrapRow domRow(6.0f);
				const char* allDomLbl = LocalFormat("domain.all");
				domRow.Next(CalcIconPillWidth(allDomLbl));
				if (DrawIconPillButton("##dom_all", allDomLbl, IconId::Other, accent, g_domainFilter == -1 && !g_favoritesOnly)) {
					g_domainFilter = -1;
					g_favoritesOnly = false;
				}
				char favLabel[32]{};
				std::snprintf(favLabel, sizeof(favLabel), LocalFormat("ui.favorites_91", "%zu"), cfg.favorites.size());
				domRow.Next(CalcIconPillWidth(favLabel));
				if (DrawIconPillButton("##dom_fav", favLabel, g_favoritesOnly ? IconId::StarFilled : IconId::Star, starGold, g_favoritesOnly)) {
					g_favoritesOnly = !g_favoritesOnly;
				}
				for (int i = 0; i < kDomainCount; ++i) {
					const ModDomain dom = kAllDomains[static_cast<std::size_t>(i)];
					const char* dLbl = DomainShortLabel(dom);
					domRow.Next(CalcIconPillWidth(dLbl));
					char pillId[32]{};
					std::snprintf(pillId, sizeof(pillId), "##dom_pill_%d", i);
					if (DrawIconPillButton(pillId, dLbl, DomainIcon(dom), DomainColor(dom), g_domainFilter == i && !g_favoritesOnly)) {
						g_domainFilter = i;
						g_favoritesOnly = false;
					}
				}
			}
			smf::Spacing();
			{
				WrapRow srcRow(6.0f);
				const char* fmtLbl = LocalFormat("ui.format");
				srcRow.Next(MeasureLabel(fmtLbl));
				smf::TextColored(mutedText, "%s", fmtLbl);
				const char* allSrc = LocalFormat("ui.all_src");
				const char* invSrc = Tr("scan.inventory");
				srcRow.Next(CalcButtonWidth(allSrc));
				DrawSourcePillButton(allSrc, g_sourceFilter == 0, 0);
				srcRow.Next(CalcButtonWidth("MCM Helper"));
				DrawSourcePillButton("MCM Helper", g_sourceFilter == 1, 1);
				srcRow.Next(CalcButtonWidth("SKSE INI"));
				DrawSourcePillButton("SKSE INI", g_sourceFilter == 2, 2);
				srcRow.Next(CalcButtonWidth("JSON/TOML"));
				DrawSourcePillButton("JSON/TOML", g_sourceFilter == 3, 3);
				srcRow.Next(CalcButtonWidth("YAML"));
				DrawSourcePillButton("YAML", g_sourceFilter == 5, 5);
				srcRow.Next(CalcButtonWidth(invSrc));
				DrawSourcePillButton(invSrc, g_sourceFilter == 4, 4);
			}

			smf::Separator();
			smf::Spacing();

			const std::string queryLower = ToLowerAscii(g_searchBuf);
			EnsureFilteredModsCacheLocked(queryLower);
			const auto& filteredIdx = g_cachedFilteredIdx;
			std::size_t selectedIdx = static_cast<std::size_t>(-1);

			for (std::size_t i : filteredIdx) {
				if (g_mods[i].id == g_selectedModId) {
					selectedIdx = i;
					break;
				}
			}

			if (selectedIdx == static_cast<std::size_t>(-1) && !filteredIdx.empty()) {
				selectedIdx = filteredIdx.front();
				g_selectedModId = g_mods[selectedIdx].id;
			}
			const bool leftOpen = smf::BeginChild("##uuih_mod_list", ImVec2(std::min(315.f,smf::GetContentRegionAvail().x*.35f), 0.0f), ImGuiChildFlags_Border);
			if (leftOpen) {
				smf::TextColored(mutedText, LocalFormat("ui.matches", "%zu"), filteredIdx.size());
				smf::Separator();

				if (filteredIdx.empty()) {
					smf::Spacing();
					smf::TextWrapped(LocalFormat("hub.no_matches"));
				} else {
					constexpr float rowH = 58.0f;
					const ImGuiStyle* st = smf::GetStyle();
					const float itemSpacingY = st ? st->ItemSpacing.y : 4.0f;
					const float stride = rowH + itemSpacingY;
					const std::size_t totalRows = filteredIdx.size();
					std::size_t firstRow = 0;
					std::size_t lastRow = totalRows;
					if (smf::HasScrollQuery() && totalRows > 40) {
						const float scrollY = smf::GetScrollY();
						const float winH = std::max(200.0f, smf::GetWindowHeight());
						const float fFirst = std::floor(scrollY / stride);
						const float fLast = std::ceil((scrollY + winH) / stride);
						firstRow = (fFirst > 2.0f) ? static_cast<std::size_t>(fFirst - 2.0f) : 0;
						lastRow = std::min<std::size_t>(totalRows, (fLast > 0.0f ? static_cast<std::size_t>(fLast) : 0) + 3);
						if (firstRow > totalRows) {
							firstRow = totalRows;
						}
					}

					if (firstRow > 0) {
						const float topSpacer = static_cast<float>(firstRow) * stride - itemSpacingY;
						if (topSpacer > 0.0f) {
							smf::Dummy(ImVec2(0.0f, topSpacer));
						}
					}

					for (std::size_t r = firstRow; r < lastRow; ++r) {
						const std::size_t idx = filteredIdx[r];
						ModEntry& mod = g_mods[idx];
						const ModDomain dom = (idx < g_modDomains.size()) ? g_modDomains[idx] : ModDomain::Other;
						const ImVec4 domCol = DomainColor(dom);
						const bool isSelected = (idx == selectedIdx);
						const bool isFav = IsFavoriteCachedLocked(mod.id);

						smf::PushID(mod.id.c_str());
						const float rowW = std::max(220.0f, smf::GetContentRegionAvail().x);
						const float starW = 28.0f;
						const float mainW = rowW - starW;

						const ImVec2 localStart = smf::GetCursorPos();
						const ImVec2 screenStart = smf::GetCursorScreenPos();

						const bool mainClicked = smf::InvisibleButton("##card_sel", ImVec2(mainW, rowH));
						const bool mainHovered = smf::IsItemHovered();
						if (smf::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
							smf::SetTooltip(
								LocalFormat("ui.domain_source", "%s%s%s%s"),
								mod.displayName.c_str(),
								DomainLabel(dom),
								SourceTypeLabel(mod.source),
								DisplayPath(mod.configPath).c_str());
						}

						smf::SameLine(0.0f, 0.0f);
						const bool starClicked = smf::InvisibleButton("##card_star", ImVec2(starW, rowH));
						const bool starHovered = smf::IsItemHovered();
						if (smf::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
							smf::SetTooltip(isFav ? LocalFormat("ui.remove_from_favorites") : LocalFormat("ui.add_to_favorites"));
						}
						const ImVec2 localAfter = smf::GetCursorPos();

						ImDrawList* dl = smf::GetWindowDrawList();
						const ImVec2 pMax(screenStart.x + rowW, screenStart.y + rowH);
						const ImU32 bg = isSelected
							? smf::ColorU32(accent.x, accent.y, accent.z, 0.25f)
							: ((mainHovered || starHovered) ? smf::ColorU32(0.18f, 0.21f, 0.26f, 0.85f) : smf::ColorU32(0.10f, 0.12f, 0.16f, 0.62f));
						const ImU32 border = isSelected
							? smf::ColorU32(accent.x, accent.y, accent.z, 0.78f)
							: smf::ColorU32(1.0f, 1.0f, 1.0f, (mainHovered || starHovered) ? 0.18f : 0.06f);

						smf::DrawListAddRectFilled(dl, screenStart, pMax, bg, 7.0f);
						smf::DrawListAddRect(dl, screenStart, pMax, border, 7.0f, ImDrawFlags_None, 1.0f);
						if (isSelected) {
							smf::DrawListAddRectFilled(
								dl,
								ImVec2(screenStart.x, screenStart.y + 6.0f),
								ImVec2(screenStart.x + 3.5f, screenStart.y + rowH - 6.0f),
								smf::ColorU32(accent),
								2.0f);
						}

						DrawIconBadge(
							dl,
							DomainIcon(dom),
							ImVec2(screenStart.x + 9.0f, screenStart.y + 16.0f),
							26.0f,
							smf::ColorU32(domCol.x, domCol.y, domCol.z, 0.18f),
							smf::ColorU32(domCol.x, domCol.y, domCol.z, 0.45f),
							smf::ColorU32(domCol),
							6.0f,
							0.62f,
							1.35f);

						const float cardTextMaxW = std::max(40.0f, mainW - 52.0f);
						const std::string title = FitTextToWidth((mod.dirty ? "* " : "") + mod.displayName, cardTextMaxW);
						const ImVec4 titleCol = mod.dirty ? accent : ImVec4(0.95f, 0.93f, 0.97f, 1.0f);
						DrawLabel(ImVec2(screenStart.x + 42.0f, screenStart.y + 8.0f), titleCol, title.c_str());

						const std::size_t settingCount = (idx < g_cachedModSettingCounts.size()) ? g_cachedModSettingCounts[idx] : 0;
						char subBuf[64]{};
						if (mod.source == ModSourceType::ClassicMcm) {
							std::snprintf(subBuf, sizeof(subBuf), LocalFormat("ui.", "%s%s"), SourceShortBadge(mod.source), mod.isActivePlugin ? LocalFormat("ui.active") : LocalFormat("ui.inactive"));
						} else {
							std::snprintf(subBuf, sizeof(subBuf), LocalFormat("ui.settings_112", "%s%zu"), SourceShortBadge(mod.source), settingCount);
						}
						const std::string subFit = FitTextToWidth(subBuf, cardTextMaxW);
						DrawLabel(ImVec2(screenStart.x + 42.0f, screenStart.y + 32.0f), SourceBadgeColor(mod.source), subFit.c_str());

						if (mod.dirty) {
							smf::DrawListAddCircleFilled(
								dl,
								ImVec2(screenStart.x + mainW - 6.0f, screenStart.y + rowH * 0.5f),
								4.0f,
								smf::ColorU32(accent),
								10);
						}

						const ImU32 starCol = isFav
							? smf::ColorU32(starGold)
							: (starHovered ? smf::ColorU32(starGold.x, starGold.y, starGold.z, 0.85f) : smf::ColorU32(0.55f, 0.52f, 0.60f, 0.70f));
						DrawVectorIcon(
							dl,
							isFav ? IconId::StarFilled : IconId::Star,
							ImVec2(screenStart.x + mainW + starW * 0.5f, screenStart.y + rowH * 0.5f),
							15.0f,
							starCol,
							1.35f);

						smf::SetCursorPos(localAfter);

						if (mainClicked) {
							g_selectedModId = mod.id;
							selectedIdx = idx;
							g_hubStatusText.clear();
							g_hubStatusIsError = false;
							g_hubStatusIsSuccess = false;
						}
						if (starClicked) {
							ToggleFavorite(cfg, mod.id);
							++g_favoritesGen;
							PersistFavoritesSafe();
						}

						smf::PopID();
					}

					if (lastRow < totalRows) {
						const float botSpacer = static_cast<float>(totalRows - lastRow) * stride - itemSpacingY;
						if (botSpacer > 0.0f) {
							smf::Dummy(ImVec2(0.0f, botSpacer));
						}
					}
				}
			}
			smf::EndChild();

			smf::SameLine();

			const bool rightOpen = smf::BeginChild("##uuih_mod_detail", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Border);
			if (rightOpen) {
				if (selectedIdx == static_cast<std::size_t>(-1) || selectedIdx >= g_mods.size()) {
					smf::Spacing();
					smf::TextColored(mutedText, LocalFormat("hub.select_mod_hint"));
				} else {
					ModEntry& selectedMod = g_mods[selectedIdx];
					const ModDomain dom = (selectedIdx < g_modDomains.size()) ? g_modDomains[selectedIdx] : ModDomain::Other;
					const ImVec4 domCol = DomainColor(dom);
					const bool isFav = IsFavorite(cfg, selectedMod.id);
					const ImVec2 hScreen = smf::GetCursorScreenPos();
					const ImVec2 hLocal = smf::GetCursorPos();
					DrawIconBadge(
						smf::GetWindowDrawList(),
						DomainIcon(dom),
						ImVec2(hScreen.x, hScreen.y + 2.0f),
						34.0f,
						smf::ColorU32(domCol.x, domCol.y, domCol.z, 0.20f),
						smf::ColorU32(domCol.x, domCol.y, domCol.z, 0.60f),
						smf::ColorU32(domCol),
						8.0f,
						0.60f,
						1.5f);

					const float detailW = std::max(120.0f, smf::GetContentRegionAvail().x);
					std::string metaLine = std::string(SourceTypeLabel(selectedMod.source)) + "  |  " + DomainLabel(dom);
					if (selectedMod.dirty) {
						metaLine += "  ";
						metaLine += LocalFormat("ui.unsaved_116");
					}
					DrawLabel(ImVec2(hScreen.x + 44.0f, hScreen.y + 2.0f), SourceBadgeColor(selectedMod.source),
						FitTextToWidth(metaLine, std::max(40.0f, detailW - 48.0f)).c_str());
					DrawLabel(ImVec2(hScreen.x + 44.0f, hScreen.y + 26.0f), ImVec4(0.97f, 0.95f, 0.98f, 1.0f),
						FitTextToWidth(selectedMod.displayName, std::max(40.0f, detailW - 48.0f)).c_str());
					smf::SetCursorPos(ImVec2(hLocal.x, hLocal.y + 52.0f));

					const std::string targetPathStr =
						(selectedMod.source == ModSourceType::McmHelper && !selectedMod.settingsIniPath.empty())
							? DisplayPath(selectedMod.settingsIniPath)
							: DisplayPath(selectedMod.configPath);
					if (smf::CollapsingHeader(Tr("scan.path"))) smf::TextWrapped("%s",targetPathStr.c_str());
                    if (!selectedMod.menuNotes.empty()) {
                        smf::SeparatorText(Tr("scan.native"));
                        for(const auto& note:selectedMod.menuNotes) smf::TextWrapped("%s",note.c_str());
                    }
					smf::Spacing();

					WrapRow actRow(8.0f);
					const char* favBtnLbl = isFav ? LocalFormat("ui.favorite") : LocalFormat("ui.add_favorite");
					actRow.Next(CalcIconPillWidth(favBtnLbl));
					if (DrawIconPillButton(
							"##detail_fav_btn",
							favBtnLbl,
							isFav ? IconId::StarFilled : IconId::Star,
							starGold,
							isFav)) {
						ToggleFavorite(cfg, selectedMod.id);
						++g_favoritesGen;
						PersistFavoritesSafe();
					}

					if (selectedMod.source != ModSourceType::ClassicMcm && !selectedMod.sections.empty()) {
						const char* saveModLbl = LocalFormat("hub.save_mod");
						actRow.Next(CalcButtonWidth(saveModLbl));
						const bool canSave = selectedMod.dirty;
						DrawAccentButtonColor(canSave);
						const bool saveClicked = smf::Button(saveModLbl);
						PopAccentButtonColor(canSave);
						if (saveClicked && canSave) {
							if (SaveModEntry(selectedMod)) {
								InvalidateDirtyMetricsLocked();
								g_hubStatusText = LocalFormat("ui.saved") + selectedMod.displayName;
								g_hubStatusIsError = false;
								g_hubStatusIsSuccess = true;
							} else {
								g_hubStatusText = LocalFormat("ui.save_failed") + selectedMod.lastError;
								g_hubStatusIsError = true;
								g_hubStatusIsSuccess = false;
							}
						}

						const char* discModLbl = LocalFormat("hub.discard_mod");
						actRow.Next(CalcButtonWidth(discModLbl));
						if (smf::Button(discModLbl)) {
							DiscardModChanges(selectedMod);
							InvalidateDirtyMetricsLocked();
							g_hubStatusText = LocalFormat("ui.discarded_changes") + selectedMod.displayName;
							g_hubStatusIsError = false;
							g_hubStatusIsSuccess = false;
						}

						const char* expBtnLbl = Tr("autoconfig.export_btn");
						actRow.Next(CalcButtonWidth(expBtnLbl));
						if (smf::Button(expBtnLbl)) {
							std::string safeName = selectedMod.id;
							for (char& ch : safeName) {
								if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_' && ch != '-') {
									ch = '_';
								}
							}
							const std::filesystem::path outPreset =
								g_dataDir / L"SKSE" / L"Plugins" / L"AetheriumHub" / L"presets" / (safeName + ".aetherium.json");
							std::string err;
							if (ExportModAuthorPreset(selectedMod, outPreset, err)) {
								g_hubStatusText = std::string(Tr("autoconfig.export_ok")) + safeName + ".aetherium.json";
								g_hubStatusIsError = false;
								g_hubStatusIsSuccess = true;
							} else {
								g_hubStatusText = std::string(Tr("autoconfig.export_err")) + err;
								g_hubStatusIsError = true;
								g_hubStatusIsSuccess = false;
							}
						}

						if (!g_hubStatusText.empty()) {
							const ImVec4 statusCol = g_hubStatusIsError ? errorCol : (g_hubStatusIsSuccess ? successCol : mutedText);
							TextColoredWrapped(statusCol, "%s", g_hubStatusText.c_str());
						}

						smf::Separator();
						smf::Spacing();

						const bool modNameMatches = queryLower.empty() ||
						                            ContainsCI(selectedMod.displayName, queryLower) ||
						                            ContainsCI(selectedMod.id, queryLower);

						bool anyChanged = false;
						for (auto& sec : selectedMod.sections) {
							const bool secMatches = modNameMatches || ContainsCI(sec.name, queryLower);
							std::vector<SettingItem*> visibleItems;
							for (auto& item : sec.items) {
								if (secMatches || SettingMatchesSearch(item, queryLower)) {
									visibleItems.push_back(&item);
								}
							}
							if (visibleItems.empty()) {
								continue;
							}

							smf::PushID(sec.name.c_str());
							if (smf::CollapsingHeader(sec.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
								smf::Spacing();
								for (SettingItem* item : visibleItems) {
									const bool prevBool = item->boolVal;
									const int prevInt = item->intVal;
									const float prevFloat = item->floatVal;
									const std::string prevStr = item->stringVal;

									DrawSettingControl(*item);

									if (item->boolVal != prevBool ||
									    item->intVal != prevInt ||
									    item->floatVal != prevFloat ||
									    item->stringVal != prevStr) {
										anyChanged = true;
									}
								}
								smf::Spacing();
							}
							smf::PopID();
						}

						if (anyChanged) {
							RecomputeModDirty(selectedMod);
							InvalidateDirtyMetricsLocked();
						}
					} else if (selectedMod.source == ModSourceType::ClassicMcm) {
                        TextColoredWrapped(
                            selectedMod.isActivePlugin ? successCol : mutedText,
							LocalFormat("ui.plugin_status", "%s"),
							selectedMod.isActivePlugin ? LocalFormat("ui.active_in_plugins_txt") : LocalFormat("ui.disabled_in_plugins_txt"));
						smf::Spacing();
						smf::TextWrapped(
							LocalFormat("ui.use_skyui_in_the_pause_menu_to_configure_thi")
							
							);
					}
				}
			}
			smf::EndChild();
		}

		// =========================================================================
		// RaceMenu Studio v3.4.1 — Visual .jslot Preset & Morph Editor
		// =========================================================================
		void ExtractHairRgb(std::uint32_t hairColor, float& r, float& g, float& b) noexcept
		{
			const std::uint32_t rgb = hairColor & 0x00FFFFFFu;
			r = static_cast<float>((rgb >> 16) & 0xFFu) / 255.0f;
			g = static_cast<float>((rgb >> 8) & 0xFFu) / 255.0f;
			b = static_cast<float>(rgb & 0xFFu) / 255.0f;
		}

		std::uint32_t PackHairRgb(float r, float g, float b) noexcept
		{
			const auto clampByte = [](float v) noexcept -> std::uint32_t {
				const float c = std::clamp(v, 0.0f, 1.0f);
				return static_cast<std::uint32_t>(std::lround(c * 255.0f));
			};
			return (clampByte(r) << 16) | (clampByte(g) << 8) | clampByte(b);
		}

		ImVec4 AdjustHairTone(float r, float g, float b, float mul, float lift, float alpha = 1.0f) noexcept
		{
			return ImVec4(
				std::clamp(r * mul + lift, 0.0f, 1.0f),
				std::clamp(g * mul + lift, 0.0f, 1.0f),
				std::clamp(b * mul + lift, 0.0f, 1.0f),
				alpha);
		}

		std::uint32_t HashPresetStyle(std::string_view text) noexcept
		{
			std::uint32_t h = 2166136261u;
			for (unsigned char c : text) {
				h ^= static_cast<std::uint32_t>(c);
				h *= 16777619u;
			}
			return h;
		}

		int PickHairStyleVariant(const RaceMenuPreset& preset) noexcept
		{
			std::uint32_t h = HashPresetStyle(preset.name);
			for (const auto& hp : preset.headParts) {
				h ^= HashPresetStyle(hp);
			}
			if (preset.hasSmpHair) {
				static constexpr int kSmpStyles[3] = {4, 0, 1};
				return kSmpStyles[h % 3u];
			}
			return static_cast<int>(h % 5u);
		}

		std::string FormatMorphDisplayName(std::string_view raw)
		{
			std::string out;
			out.reserve(raw.size() + 8);
			for (std::size_t i = 0; i < raw.size(); ++i) {
				const char c = raw[i];
				if (c == '_' || c == '-') {
					if (!out.empty() && out.back() != ' ') {
						out.push_back(' ');
					}
					continue;
				}
				if (i > 0 && std::isupper(static_cast<unsigned char>(c)) && !out.empty() && out.back() != ' ') {
					const char prev = raw[i - 1];
					const bool prevLower = std::islower(static_cast<unsigned char>(prev)) != 0;
					const bool nextLower = (i + 1 < raw.size()) && (std::islower(static_cast<unsigned char>(raw[i + 1])) != 0);
					const bool prevUpper = std::isupper(static_cast<unsigned char>(prev)) != 0;
					if (prevLower || (prevUpper && nextLower)) {
						out.push_back(' ');
					}
				}
				out.push_back(c);
			}
			return out;
		}

		std::string ShortHeadTextureLabel(std::string_view tex)
		{
			if (tex.empty()) {
				return "-";
			}
			const auto bar = tex.find('|');
			std::string_view base = (bar != std::string_view::npos) ? tex.substr(0, bar) : tex;
			if (base.size() > 4) {
				const std::string ext = ToLowerAscii(base.substr(base.size() - 4));
				if (ext == ".esp" || ext == ".esm" || ext == ".esl") {
					base = base.substr(0, base.size() - 4);
				}
			}
			return TruncateLabel(base, 26);
		}

		ImVec4 MorphCategoryColor(MorphCategory cat) noexcept
		{
			switch (cat) {
			case MorphCategory::Body: return ImVec4(0.92f, 0.56f, 0.62f, 1.0f);
			case MorphCategory::Face: return ImVec4(0.88f, 0.72f, 0.42f, 1.0f);
			case MorphCategory::HairSMP: return ImVec4(0.42f, 0.82f, 0.96f, 1.0f);
			case MorphCategory::EyesBrows: return ImVec4(0.56f, 0.86f, 0.68f, 1.0f);
			case MorphCategory::MakeupOverlays: return ImVec4(0.86f, 0.58f, 0.96f, 1.0f);
			case MorphCategory::Other: return ImVec4(0.68f, 0.74f, 0.82f, 1.0f);
			}
			return ImVec4(0.68f, 0.74f, 0.82f, 1.0f);
		}

		void DrawProceduralPortrait(
			ImDrawList* dl,
			ImVec2 boxMin,
			ImVec2 boxMax,
			const RaceMenuPreset& preset)
		{
			const float w = boxMax.x - boxMin.x;
			const float h = boxMax.y - boxMin.y;
			const float cx = boxMin.x + w * 0.5f;
			const float cy = boxMin.y + h * 0.54f;
			const float s = std::min(w, h);

			smf::DrawListAddRectFilled(dl, boxMin, boxMax, smf::ColorU32(0.055f, 0.068f, 0.095f, 0.98f), 7.0f);
			if (preset.hasSmpHair) {
				smf::DrawListAddCircleFilled(dl, ImVec2(cx, cy - s * 0.08f), s * 0.48f, smf::ColorU32(0.24f, 0.64f, 0.88f, 0.11f), 20);
				smf::DrawListAddCircleFilled(dl, ImVec2(cx, cy - s * 0.12f), s * 0.34f, smf::ColorU32(0.58f, 0.42f, 0.92f, 0.09f), 18);
			} else {
				smf::DrawListAddCircleFilled(dl, ImVec2(cx, cy - s * 0.08f), s * 0.44f, smf::ColorU32(0.83f, 0.64f, 0.30f, 0.08f), 18);
			}

			float hr = 0.2f, hg = 0.16f, hb = 0.14f;
			ExtractHairRgb(preset.hairColor, hr, hg, hb);
			const float lum = 0.299f * hr + 0.587f * hg + 0.114f * hb;
			const float baseLift = (lum < 0.16f) ? (0.16f - lum) * 0.75f : 0.0f;

			const ImU32 hairDark = smf::ColorU32(AdjustHairTone(hr, hg, hb, 0.68f, baseLift * 0.55f));
			const ImU32 hairMain = smf::ColorU32(AdjustHairTone(hr, hg, hb, 1.00f, baseLift));
			const ImU32 hairMid = smf::ColorU32(AdjustHairTone(hr, hg, hb, 1.18f, baseLift + 0.05f));
			const ImU32 hairSheen = smf::ColorU32(AdjustHairTone(hr, hg, hb, 1.38f, baseLift + 0.16f, 0.72f));
			const ImU32 skinBase = smf::ColorU32(0.86f, 0.74f, 0.66f, 0.96f);
			const ImU32 skinShade = smf::ColorU32(0.70f, 0.57f, 0.50f, 0.96f);
			const ImU32 collarCol = smf::ColorU32(0.16f, 0.18f, 0.24f, 0.98f);
			const ImU32 goldTrim = smf::ColorU32(0.83f, 0.64f, 0.30f, 0.65f);

			const int variant = PickHairStyleVariant(preset);
			const float headR = s * 0.19f;
			const float headY = cy - s * 0.11f;

			if (variant == 0) {
				// Wavy Long
				smf::DrawListAddCircleFilled(dl, ImVec2(cx, headY - headR * 0.12f), headR * 1.42f, hairDark, 20);
				smf::DrawListAddTriangleFilled(dl, ImVec2(cx - headR * 1.40f, headY), ImVec2(cx - headR * 0.15f, headY), ImVec2(cx - headR * 1.55f, cy + s * 0.38f), hairDark);
				smf::DrawListAddTriangleFilled(dl, ImVec2(cx + headR * 1.40f, headY), ImVec2(cx + headR * 0.15f, headY), ImVec2(cx + headR * 1.55f, cy + s * 0.38f), hairDark);
				smf::DrawListAddRectFilled(dl, ImVec2(cx - headR * 1.25f, headY), ImVec2(cx + headR * 1.25f, cy + s * 0.34f), hairMain, 10.0f);
			} else if (variant == 1) {
				// Braided
				smf::DrawListAddCircleFilled(dl, ImVec2(cx, headY - headR * 0.15f), headR * 1.32f, hairDark, 20);
				for (int i = 0; i < 4; ++i) {
					const float by = headY + headR * (0.9f + static_cast<float>(i) * 0.50f);
					const float br = headR * (0.42f - static_cast<float>(i) * 0.04f);
					smf::DrawListAddCircleFilled(dl, ImVec2(cx - headR * 0.92f + (i % 2 ? 2.0f : -2.0f), by), br, (i % 2) ? hairMain : hairMid, 12);
					smf::DrawListAddCircleFilled(dl, ImVec2(cx + headR * 0.92f + (i % 2 ? -2.0f : 2.0f), by), br, (i % 2) ? hairMain : hairMid, 12);
				}
			} else if (variant == 2) {
				// High Ponytail
				smf::DrawListAddCircleFilled(dl, ImVec2(cx, headY - headR * 0.10f), headR * 1.24f, hairDark, 18);
				smf::DrawListAddCircleFilled(dl, ImVec2(cx + headR * 0.98f, headY - headR * 0.72f), headR * 0.62f, hairMain, 14);
				smf::DrawListAddTriangleFilled(dl,
					ImVec2(cx + headR * 0.85f, headY - headR * 0.80f),
					ImVec2(cx + headR * 1.72f, headY + headR * 0.45f),
					ImVec2(cx + headR * 1.20f, cy + s * 0.34f),
					hairDark);
				smf::DrawListAddTriangleFilled(dl,
					ImVec2(cx + headR * 0.85f, headY - headR * 0.60f),
					ImVec2(cx + headR * 1.50f, headY + headR * 0.40f),
					ImVec2(cx + headR * 1.05f, cy + s * 0.25f),
					hairMain);
			} else if (variant == 3) {
				// Layered Bob
				smf::DrawListAddCircleFilled(dl, ImVec2(cx, headY - headR * 0.10f), headR * 1.38f, hairDark, 20);
				smf::DrawListAddRectFilled(dl, ImVec2(cx - headR * 1.32f, headY - headR * 0.20f), ImVec2(cx + headR * 1.32f, headY + headR * 1.05f), hairMain, 12.0f);
			} else {
				// Flowing SMP
				smf::DrawListAddCircleFilled(dl, ImVec2(cx - headR * 0.08f, headY - headR * 0.16f), headR * 1.44f, hairDark, 20);
				smf::DrawListAddTriangleFilled(dl, ImVec2(cx - headR * 1.35f, headY - headR * 0.10f), ImVec2(cx + headR * 0.30f, headY + headR * 0.20f), ImVec2(cx - headR * 1.95f, cy + s * 0.38f), hairDark);
				smf::DrawListAddTriangleFilled(dl, ImVec2(cx + headR * 1.30f, headY - headR * 0.20f), ImVec2(cx - headR * 0.20f, headY + headR * 0.20f), ImVec2(cx + headR * 1.92f, cy + s * 0.36f), hairMain);
				smf::DrawListAddRectFilled(dl, ImVec2(cx - headR * 1.30f, headY), ImVec2(cx + headR * 1.30f, cy + s * 0.30f), hairMain, 12.0f);
			}

			// Shoulders & neck
			const float shY = boxMax.y - 2.0f;
			smf::DrawListAddTriangleFilled(dl, ImVec2(cx - s * 0.34f, shY), ImVec2(cx + s * 0.34f, shY), ImVec2(cx, headY + headR * 1.15f), collarCol);
			smf::DrawListAddRectFilled(dl, ImVec2(cx - headR * 0.36f, headY + headR * 0.72f), ImVec2(cx + headR * 0.36f, headY + headR * 1.65f), skinShade, 4.0f);
			smf::DrawListAddLine(dl, ImVec2(cx - s * 0.20f, shY - 1.0f), ImVec2(cx, headY + headR * 1.62f), goldTrim, 1.2f);
			smf::DrawListAddLine(dl, ImVec2(cx + s * 0.20f, shY - 1.0f), ImVec2(cx, headY + headR * 1.62f), goldTrim, 1.2f);

			// Head silhouette
			smf::DrawListAddCircleFilled(dl, ImVec2(cx, headY + headR * 0.08f), headR * 0.96f, skinBase, 20);
			smf::DrawListAddTriangleFilled(dl, ImVec2(cx - headR * 0.80f, headY + headR * 0.25f), ImVec2(cx + headR * 0.80f, headY + headR * 0.25f), ImVec2(cx, headY + headR * 1.16f), skinBase);

			// Minimal eyes
			const float eyeY = headY + headR * 0.16f;
			const float eyeDX = headR * 0.36f;
			const ImU32 eyeCol = smf::ColorU32(0.16f, 0.20f, 0.26f, 0.85f);
			smf::DrawListAddLine(dl, ImVec2(cx - eyeDX - 3.0f, eyeY), ImVec2(cx - eyeDX + 3.0f, eyeY), eyeCol, 1.4f);
			smf::DrawListAddLine(dl, ImVec2(cx + eyeDX - 3.0f, eyeY), ImVec2(cx + eyeDX + 3.0f, eyeY), eyeCol, 1.4f);
			smf::DrawListAddCircleFilled(dl, ImVec2(cx - eyeDX, eyeY + 0.5f), 1.4f, smf::ColorU32(0.60f, 0.84f, 0.96f, 0.90f), 8);
			smf::DrawListAddCircleFilled(dl, ImVec2(cx + eyeDX, eyeY + 0.5f), 1.4f, smf::ColorU32(0.60f, 0.84f, 0.96f, 0.90f), 8);

			// Crown & framing bangs
			smf::DrawListAddCircleFilled(dl, ImVec2(cx, headY - headR * 0.42f), headR * 1.04f, hairMain, 18);
			smf::DrawListAddTriangleFilled(dl,
				ImVec2(cx - headR * 1.06f, headY - headR * 0.28f),
				ImVec2(cx + headR * 0.08f, headY - headR * 0.72f),
				ImVec2(cx - headR * 0.92f, headY + headR * 0.78f),
				hairMid);
			smf::DrawListAddTriangleFilled(dl,
				ImVec2(cx + headR * 1.06f, headY - headR * 0.28f),
				ImVec2(cx - headR * 0.08f, headY - headR * 0.72f),
				ImVec2(cx + headR * 0.92f, headY + headR * 0.78f),
				hairMain);

			// Sheen highlights
			smf::DrawListAddLine(dl, ImVec2(cx - headR * 0.60f, headY - headR * 0.86f), ImVec2(cx - headR * 0.12f, headY - headR * 1.06f), hairSheen, 2.0f);
			smf::DrawListAddLine(dl, ImVec2(cx + headR * 0.12f, headY - headR * 1.04f), ImVec2(cx + headR * 0.64f, headY - headR * 0.76f), hairSheen, 1.8f);
			if (variant == 4 || variant == 0) {
				smf::DrawListAddLine(dl, ImVec2(cx - headR * 1.12f, headY + headR * 0.50f), ImVec2(cx - headR * 1.32f, cy + s * 0.22f), hairSheen, 1.4f);
				smf::DrawListAddLine(dl, ImVec2(cx + headR * 1.06f, headY + headR * 0.36f), ImVec2(cx + headR * 1.28f, cy + s * 0.20f), hairSheen, 1.2f);
			}

			// Subtle SMP shimmer sparkles
			if (preset.hasSmpHair) {
				const ImU32 spark = smf::ColorU32(0.54f, 0.88f, 1.0f, 0.82f);
				const float sx1 = boxMin.x + w * 0.16f;
				const float sy1 = boxMin.y + h * 0.34f;
				smf::DrawListAddLine(dl, ImVec2(sx1 - 3.5f, sy1), ImVec2(sx1 + 3.5f, sy1), spark, 1.2f);
				smf::DrawListAddLine(dl, ImVec2(sx1, sy1 - 3.5f), ImVec2(sx1, sy1 + 3.5f), spark, 1.2f);
				const float sx2 = boxMax.x - w * 0.14f;
				const float sy2 = boxMin.y + h * 0.58f;
				smf::DrawListAddLine(dl, ImVec2(sx2 - 2.5f, sy2), ImVec2(sx2 + 2.5f, sy2), spark, 1.1f);
				smf::DrawListAddLine(dl, ImVec2(sx2, sy2 - 2.5f), ImVec2(sx2, sy2 + 2.5f), spark, 1.1f);
			}
		}

		void RecomputePresetActiveCount(RaceMenuPreset& preset) noexcept
		{
			std::size_t active = 0;
			std::size_t keys = 0;
			for (const auto& m : preset.bodyMorphs) {
				keys += m.keys.size();
				if (m.IsActive()) {
					++active;
				}
			}
			preset.totalMorphs = preset.bodyMorphs.size();
			preset.activeMorphs = active;
			preset.totalKeyEntries = keys;
		}

		void RefreshRaceMenuLocked()
		{
			std::string prevName;
			if (g_rmSelectedIdx >= 0 && static_cast<std::size_t>(g_rmSelectedIdx) < g_rmPresets.size()) {
				prevName = g_rmPresets[static_cast<std::size_t>(g_rmSelectedIdx)].name;
			}
			g_rmPresets = ScanRaceMenuPresets(g_dataDir);
			g_rmHealth = AnalyzeRaceMenuSetup(g_dataDir);
			g_rmLoaded = true;
			g_rmHealthLoaded = true;
			g_rmVisibleLimit = 200;

			int nextIdx = -1;
			if (!prevName.empty()) {
				for (std::size_t i = 0; i < g_rmPresets.size(); ++i) {
					if (g_rmPresets[i].name == prevName) {
						nextIdx = static_cast<int>(i);
						break;
					}
				}
			}
			if (nextIdx < 0 && !g_rmPresets.empty()) {
				nextIdx = 0;
			}
			g_rmSelectedIdx = nextIdx;
			if (g_rmSelectedIdx >= 0) {
				g_rmActiveOnly = (g_rmPresets[static_cast<std::size_t>(g_rmSelectedIdx)].activeMorphs > 0);
			}
		}

		void DrawStudioViewport3D(
			ImDrawList* dl,
			ImVec2 vMin,
			ImVec2 vMax,
			const RaceMenuPreset& preset,
			float yawDeg,
			int lightingMode,
			int cameraMode,
			int activeCat,
			bool german,
			int& outClickedCat)
		{
			outClickedCat = -2;
			const float w = vMax.x - vMin.x;
			const float h = vMax.y - vMin.y;
			const float cx = vMin.x + w * 0.5f;

			// Studio lighting palette (bg glow, key rim, fill rim)
			ImVec4 bgTop(0.04f, 0.055f, 0.082f, 1.0f);
			ImVec4 rimKey(0.95f, 0.78f, 0.36f, 0.24f);
			ImVec4 rimFill(0.32f, 0.68f, 0.94f, 0.16f);
			if (lightingMode == 1) { // Nordic Cool
				rimKey = ImVec4(0.46f, 0.84f, 1.0f, 0.26f);
				rimFill = ImVec4(0.58f, 0.62f, 0.96f, 0.16f);
			} else if (lightingMode == 2) { // Warm Key
				rimKey = ImVec4(1.0f, 0.68f, 0.44f, 0.28f);
				rimFill = ImVec4(0.86f, 0.48f, 0.54f, 0.14f);
			} else if (lightingMode == 3) { // Dramatic
				bgTop = ImVec4(0.025f, 0.028f, 0.042f, 1.0f);
				rimKey = ImVec4(0.96f, 0.36f, 0.48f, 0.28f);
				rimFill = ImVec4(0.26f, 0.86f, 0.92f, 0.22f);
			}

			// Background stage & rim glow spheres
			smf::DrawListAddRectFilled(dl, vMin, vMax, smf::ColorU32(bgTop), 8.0f);
			smf::DrawListAddCircleFilled(dl, ImVec2(cx - w * 0.22f, vMin.y + h * 0.34f), std::min(w, h) * 0.55f, smf::ColorU32(rimKey), 24);
			smf::DrawListAddCircleFilled(dl, ImVec2(cx + w * 0.26f, vMin.y + h * 0.46f), std::min(w, h) * 0.48f, smf::ColorU32(rimFill), 24);

			// Perspective floor grid lines
			const float horizonY = vMin.y + h * 0.78f;
			const ImU32 gridCol = smf::ColorU32(0.55f, 0.72f, 0.90f, 0.10f);
			for (int g = -4; g <= 4; ++g) {
				const float gxTop = cx + static_cast<float>(g) * (w * 0.06f);
				const float gxBot = cx + static_cast<float>(g) * (w * 0.16f);
				smf::DrawListAddLine(dl, ImVec2(gxTop, horizonY), ImVec2(gxBot, vMax.y - 4.0f), gridCol, 1.0f);
			}
			for (int r = 0; r < 3; ++r) {
				const float gy = horizonY + static_cast<float>(r + 1) * ((vMax.y - horizonY) * 0.28f);
				smf::DrawListAddLine(dl, ImVec2(vMin.x + 8.0f, gy), ImVec2(vMax.x - 8.0f, gy), gridCol, 1.0f);
			}

			// 3D turntable pedestal ring (elliptical approximation via segments)
			const float pedY = vMin.y + h * 0.85f;
			const float pedRx = std::min(w * 0.30f, 92.0f);
			const float pedRy = pedRx * 0.24f;
			const ImU32 pedCol = smf::ColorU32(rimKey.x, rimKey.y, rimKey.z, 0.62f);
			const ImU32 pedInner = smf::ColorU32(rimFill.x, rimFill.y, rimFill.z, 0.42f);
			constexpr int kSegs = 28;
			for (int i = 0; i < kSegs; ++i) {
				const float a0 = (static_cast<float>(i) / static_cast<float>(kSegs)) * 6.2831853f;
				const float a1 = (static_cast<float>(i + 1) / static_cast<float>(kSegs)) * 6.2831853f;
				smf::DrawListAddLine(dl,
					ImVec2(cx + std::cos(a0) * pedRx, pedY + std::sin(a0) * pedRy),
					ImVec2(cx + std::cos(a1) * pedRx, pedY + std::sin(a1) * pedRy),
					pedCol, 1.8f);
				smf::DrawListAddLine(dl,
					ImVec2(cx + std::cos(a0) * pedRx * 0.72f, pedY + std::sin(a0) * pedRy * 0.72f),
					ImVec2(cx + std::cos(a1) * pedRx * 0.72f, pedY + std::sin(a1) * pedRy * 0.72f),
					pedInner, 1.1f);
			}
			// Rotating yaw notch on turntable ring
			const float yawRad = yawDeg * 0.01745329f;
			const float nx = cx + std::sin(yawRad) * pedRx;
			const float ny = pedY + std::cos(yawRad) * pedRy;
			smf::DrawListAddCircleFilled(dl, ImVec2(nx, ny), 3.6f, smf::ColorU32(rimKey.x, rimKey.y, rimKey.z, 0.95f), 10);

			// Parametric 3D-shaded figure (reacts to weight, hairColor, yaw & camera framing)
			const float weightNorm = std::clamp(static_cast<float>(preset.weight) / 100.0f, 0.0f, 1.0f);
			const float faceShift = std::sin(yawRad) * 14.0f;
			const float widthScale = 0.76f + 0.24f * std::fabs(std::cos(yawRad));
			const float bodyBuild = 0.88f + weightNorm * 0.26f;

			float zoom = 1.0f;
			float centerY = vMin.y + h * 0.49f;
			if (cameraMode == 1) { zoom = 1.48f; centerY = vMin.y + h * 0.62f; }      // Bust
			else if (cameraMode == 2) { zoom = 1.82f; centerY = vMin.y + h * 0.76f; } // Hair
			else if (cameraMode == 3) { zoom = 1.45f; centerY = vMin.y + h * 0.60f; } // Profile

			const float s = std::min(w, h) * 0.40f * zoom;
			const float headR = s * 0.24f;
			const float headY = centerY - s * 0.50f;
			const float headX = cx + faceShift * 0.35f;

			float hr = 0.2f, hg = 0.16f, hb = 0.14f;
			ExtractHairRgb(preset.hairColor, hr, hg, hb);
			const float lum = 0.299f * hr + 0.587f * hg + 0.114f * hb;
			const float lift = (lum < 0.16f) ? (0.16f - lum) * 0.7f : 0.0f;
			const ImU32 hairDark = smf::ColorU32(AdjustHairTone(hr, hg, hb, 0.64f, lift * 0.5f));
			const ImU32 hairMain = smf::ColorU32(AdjustHairTone(hr, hg, hb, 1.00f, lift));
			const ImU32 hairSheen = smf::ColorU32(AdjustHairTone(hr, hg, hb, 1.42f, lift + 0.15f, 0.82f));
			const ImU32 skinBase = smf::ColorU32(0.86f, 0.74f, 0.66f, 0.98f);
			const ImU32 skinShade = smf::ColorU32(0.66f, 0.52f, 0.45f, 0.98f);
			const ImU32 outfitCol = smf::ColorU32(0.14f, 0.17f, 0.23f, 0.96f);
			const ImU32 rimLine = smf::ColorU32(rimKey.x, rimKey.y, rimKey.z, 0.72f);

			// Back hair mass
			smf::DrawListAddCircleFilled(dl, ImVec2(headX - faceShift * 0.22f, headY - headR * 0.08f), headR * 1.44f, hairDark, 22);
			smf::DrawListAddRectFilled(dl,
				ImVec2(headX - headR * 1.32f * widthScale - faceShift * 0.15f, headY),
				ImVec2(headX + headR * 1.32f * widthScale - faceShift * 0.15f, headY + s * 0.82f),
				hairDark, 10.0f);

			// Torso / Shoulders (3D shaded silhouette)
			if (cameraMode != 2) {
				const float shW = s * 0.46f * bodyBuild * widthScale;
				const float waistW = s * 0.28f * bodyBuild * widthScale;
				const float hipW = s * 0.42f * bodyBuild * widthScale;
				const float shY = headY + headR * 1.45f;
				const float waistY = shY + s * 0.48f;
				const float hipY = waistY + s * 0.34f;
				smf::DrawListAddTriangleFilled(dl, ImVec2(cx - shW, shY), ImVec2(cx + shW, shY), ImVec2(cx, waistY), outfitCol);
				smf::DrawListAddTriangleFilled(dl, ImVec2(cx - shW, shY), ImVec2(cx - waistW, waistY), ImVec2(cx, waistY), outfitCol);
				smf::DrawListAddTriangleFilled(dl, ImVec2(cx + shW, shY), ImVec2(cx + waistW, waistY), ImVec2(cx, waistY), outfitCol);
				if (cameraMode == 0) {
					smf::DrawListAddTriangleFilled(dl, ImVec2(cx - waistW, waistY), ImVec2(cx + waistW, waistY), ImVec2(cx - hipW, hipY), outfitCol);
					smf::DrawListAddTriangleFilled(dl, ImVec2(cx + waistW, waistY), ImVec2(cx + hipW, hipY), ImVec2(cx - hipW, hipY), outfitCol);
				}
				// Neck & key rim highlight
				smf::DrawListAddRectFilled(dl, ImVec2(headX - headR * 0.34f, headY + headR * 0.72f), ImVec2(headX + headR * 0.34f, shY + 6.0f), skinShade, 4.0f);
				smf::DrawListAddLine(dl, ImVec2(cx - shW, shY), ImVec2(cx - waistW, waistY), rimLine, 1.8f);
			}

			// Head + shading + features (rotate slightly with yaw)
			smf::DrawListAddCircleFilled(dl, ImVec2(headX, headY + headR * 0.06f), headR, skinBase, 22);
			const float frontFade = std::cos(yawRad);
			if (frontFade > -0.2f) {
				const float eyeX = headX + faceShift * 0.60f;
				const float eyeY = headY + headR * 0.14f;
				const float eyeSep = headR * 0.34f * std::max(0.35f, std::fabs(frontFade));
				smf::DrawListAddCircleFilled(dl, ImVec2(eyeX - eyeSep, eyeY), std::max(1.5f, headR * 0.10f), smf::ColorU32(0.18f, 0.24f, 0.32f, 0.92f), 8);
				smf::DrawListAddCircleFilled(dl, ImVec2(eyeX + eyeSep, eyeY), std::max(1.5f, headR * 0.10f), smf::ColorU32(0.18f, 0.24f, 0.32f, 0.92f), 8);
				smf::DrawListAddCircleFilled(dl, ImVec2(eyeX - eyeSep, eyeY), std::max(1.0f, headR * 0.05f), smf::ColorU32(0.55f, 0.86f, 1.0f, 0.95f), 8);
				smf::DrawListAddCircleFilled(dl, ImVec2(eyeX + eyeSep, eyeY), std::max(1.0f, headR * 0.05f), smf::ColorU32(0.55f, 0.86f, 1.0f, 0.95f), 8);
			}

			// Crown hair & anisotropic highlight arc
			smf::DrawListAddCircleFilled(dl, ImVec2(headX, headY - headR * 0.42f), headR * 1.08f, hairMain, 20);
			smf::DrawListAddLine(dl, ImVec2(headX - headR * 0.65f, headY - headR * 0.85f), ImVec2(headX + headR * 0.25f, headY - headR * 1.02f), hairSheen, 2.2f);
			smf::DrawListAddLine(dl, ImVec2(headX - headR * 1.05f, headY - headR * 0.25f), ImVec2(headX - headR * 1.22f, headY + headR * 1.45f), hairSheen, 1.4f);

			// Clickable 3D Body-Zone Hotspots
			struct Zone { int cat; float yFrac; const char* lblDe; const char* lblEn; };
			static constexpr std::array<Zone, 5> kZones = {{
				{ static_cast<int>(MorphCategory::HairSMP),       0.17f, "Haare", "Hair" },
				{ static_cast<int>(MorphCategory::EyesBrows),     0.30f, "Augen", "Eyes" },
				{ static_cast<int>(MorphCategory::Face),          0.42f, "Gesicht", "Face" },
				{ static_cast<int>(MorphCategory::Body),          0.58f, "Körper", "Body" },
				{ static_cast<int>(MorphCategory::MakeupOverlays),0.72f, "Overlays", "Overlays" }
			}};
			for (std::size_t zi = 0; zi < kZones.size(); ++zi) {
				const auto& z = kZones[zi];
				const bool active = (activeCat == z.cat);
				const bool rightSide = (zi % 2 == 1);
				const float py = vMin.y + h * z.yFrac;
				const float dotX = cx + (rightSide ? 1.0f : -1.0f) * std::min(w * 0.24f, 64.0f);
				const ImVec4 zCol = MorphCategoryColor(static_cast<MorphCategory>(z.cat));
				smf::DrawListAddCircleFilled(dl, ImVec2(dotX, py), active ? 5.5f : 4.0f, smf::ColorU32(zCol), 12);
				smf::DrawListAddCircle(dl, ImVec2(dotX, py), active ? 8.5f : 6.0f, smf::ColorU32(zCol.x, zCol.y, zCol.z, active ? 0.90f : 0.42f), 12, 1.2f);
				const char* lbl = german ? z.lblDe : z.lblEn;
				const float lw = MeasureLabel(lbl) + 12.0f;
				const float lx = rightSide ? std::min(vMax.x - lw - 6.0f, dotX + 12.0f) : std::max(vMin.x + 6.0f, dotX - 12.0f - lw);
				smf::DrawListAddLine(dl, ImVec2(dotX, py), ImVec2(rightSide ? lx : lx + lw, py), smf::ColorU32(zCol.x, zCol.y, zCol.z, 0.55f), 1.0f);
				DrawCenteredPill(dl, ImVec2(lx, py), false, py, lbl, zCol, active ? 0.34f : 0.16f, active ? 0.95f : 0.45f, 6.0f, 2.0f, 36.0f, 6.0f);
			}

			// Border & angle badge
			char angBuf[48]{};
			std::snprintf(angBuf, sizeof(angBuf), "%0.0f°  |  %s", yawDeg, preset.hasSmpHair ? "SMP" : "Static");
			DrawCenteredPill(dl, ImVec2(vMax.x - 8.0f, vMin.y + 16.0f), true, vMin.y + 16.0f, angBuf, preset.hasSmpHair ? ImVec4(0.36f, 0.82f, 0.98f, 1.0f) : ImVec4(0.68f, 0.77f, 0.84f, 1.0f), 0.24f, 0.75f, 6.0f, 2.0f, 44.0f, 6.0f);
			smf::DrawListAddRect(dl, vMin, vMax, smf::ColorU32(rimKey.x, rimKey.y, rimKey.z, 0.45f), 8.0f, ImDrawFlags_None, 1.0f);
		}

		void DrawRaceMenuStudioPageLocked()
		{
			if (!g_rmLoaded || !g_rmHealthLoaded) {
				RefreshRaceMenuLocked();
			}

			const bool de = (CurrentLanguage() == "de");
			const ImVec4 acc = AccentColorVec(1.0f);
			const ImVec4 mutedText(0.68f, 0.77f, 0.84f, 1.0f);
			const ImVec4 okCol = SeverityColor(DiagSeverity::Ok);
			const ImVec4 warnCol = SeverityColor(DiagSeverity::Warning);
			const ImVec4 critCol = SeverityColor(DiagSeverity::Critical);
			const ImVec4 smpCol(0.36f, 0.82f, 0.98f, 1.0f);
			const ImVec4 snow(0.95f, 0.97f, 1.0f, 1.0f);

			const float totalAvailW = std::max(320.0f, smf::GetContentRegionAvail().x);

			// Top Optimizer Banner (skee64.ini Next-Gen + NOGGIN conflict)
			{
				const char* nextGenLbl = Tr("rm.apply_nextgen");
				const float btnW = std::min(totalAvailW - 28.0f, std::max(150.0f, CalcButtonWidth(nextGenLbl)));
				const float btnH = std::max(34.0f, MeasureSize(nextGenLbl, true).y + 10.0f);
				const bool stackBannerBtn = totalAvailW < 1040.0f;
				const float textMaxW = stackBannerBtn ? std::max(120.0f, totalAvailW - 56.0f) : std::max(120.0f, totalAvailW - btnW - 76.0f);

				char skeeBuf[128]{};
				if (!g_rmHealth.skeeFound) {
					std::snprintf(skeeBuf, sizeof(skeeBuf), "%s", Tr("rm.skee_missing"));
				} else if (g_rmHealth.pendingFixes == 0) {
					std::snprintf(skeeBuf, sizeof(skeeBuf), "%s", Tr("rm.skee_ok"));
				} else {
					const int skeeFixes = g_rmHealth.pendingFixes - (g_rmHealth.nogginConflict ? 1 : 0);
					std::snprintf(skeeBuf, sizeof(skeeBuf), LocalFormat("rm.skee_pending", "%d"), skeeFixes);
				}

				const std::string titleFit = FitTextToWidth(Tr("rm.title"), textMaxW);
				const float titleH = std::max(20.0f, MeasureSize(titleFit.c_str(), true).y);
				const std::string skeeFit = FitTextToWidth(skeeBuf, textMaxW);
				const float skeeH = std::max(20.0f, MeasureSize(skeeFit.c_str(), true).y);

				std::string nogFit;
				float nogPillH = 0.0f;
				if (g_rmHealth.nogginConflict) {
					nogFit = FitTextToWidth(Tr("rm.noggin_conflict"), std::max(80.0f, textMaxW - 20.0f));
					nogPillH = std::max(22.0f, MeasureSize(nogFit.c_str(), true).y + 6.0f);
				}

				std::string stFit;
				float stH = 0.0f;
				if (!g_rmHealthStatusText.empty()) {
					stFit = FitTextToWidth(g_rmHealthStatusText, textMaxW);
					stH = std::max(18.0f, MeasureSize(stFit.c_str(), true).y);
				}

				float contentH = 12.0f + titleH + 6.0f + skeeH;
				if (g_rmHealth.nogginConflict) {
					contentH += 8.0f + nogPillH;
				}
				if (!stFit.empty()) {
					contentH += 6.0f + stH;
				}
				const float bannerH = stackBannerBtn
					? (contentH + 12.0f + btnH + 12.0f)
					: std::max(contentH + 12.0f, btnH + 24.0f);
				const ImVec2 bLocal = smf::GetCursorPos();
				const ImVec2 bScreen = smf::GetCursorScreenPos();
				ImDrawList* dl = smf::GetWindowDrawList();

				const ImVec4 bannerAccent = g_rmHealth.nogginConflict
					? critCol
					: (g_rmHealth.pendingFixes > 0 ? warnCol : okCol);

				smf::DrawListAddRectFilled(dl, bScreen, ImVec2(bScreen.x + totalAvailW, bScreen.y + bannerH),
					smf::ColorU32(0.065f, 0.082f, 0.115f, 0.94f), 8.0f);
				smf::DrawListAddRect(dl, bScreen, ImVec2(bScreen.x + totalAvailW, bScreen.y + bannerH),
					smf::ColorU32(bannerAccent.x, bannerAccent.y, bannerAccent.z, 0.52f), 8.0f, ImDrawFlags_None, 1.0f);
				smf::DrawListAddRectFilled(dl, bScreen, ImVec2(bScreen.x + 4.0f, bScreen.y + bannerH),
					smf::ColorU32(bannerAccent), 2.0f);

				DrawVectorIcon(dl, IconId::Shield, ImVec2(bScreen.x + 24.0f, bScreen.y + 12.0f + titleH * 0.5f), 18.0f, smf::ColorU32(bannerAccent), 1.6f);
				float cy = bScreen.y + 12.0f;
				DrawLabel(ImVec2(bScreen.x + 40.0f, cy), snow, titleFit.c_str());
				cy += titleH + 6.0f;

				const ImVec4 skeeCol = (!g_rmHealth.skeeFound || g_rmHealth.pendingFixes > (g_rmHealth.nogginConflict ? 1 : 0))
					? warnCol : okCol;
				DrawLabel(ImVec2(bScreen.x + 40.0f, cy), skeeCol, skeeFit.c_str());
				cy += skeeH;

				if (g_rmHealth.nogginConflict) {
					cy += 8.0f;
					DrawCenteredPill(dl, ImVec2(bScreen.x + 40.0f, cy + nogPillH * 0.5f), false, cy + nogPillH * 0.5f, nogFit.c_str(), critCol, 0.24f, 0.80f, 8.0f, 3.0f, 40.0f, 8.0f);
					cy += nogPillH;
				}

				if (!stFit.empty()) {
					cy += 6.0f;
					const ImVec4 stCol = g_rmHealthStatusIsError ? critCol : (g_rmHealthStatusIsSuccess ? okCol : mutedText);
					DrawLabel(ImVec2(bScreen.x + 40.0f, cy), stCol, stFit.c_str());
					cy += stH;
				}

				if (stackBannerBtn) {
					smf::SetCursorPos(ImVec2(bLocal.x + 14.0f, bLocal.y + contentH + 12.0f));
				} else {
					smf::SetCursorPos(ImVec2(bLocal.x + totalAvailW - btnW - 14.0f, bLocal.y + (bannerH - btnH) * 0.5f));
				}
				DrawAccentButtonColor(g_rmHealth.pendingFixes > 0 || g_rmHealth.nogginConflict);
				if (smf::Button(nextGenLbl, ImVec2(btnW, btnH))) {
					std::string summary;
					const bool ok = ApplyNextGenRaceMenuPreset(g_dataDir, summary);
					g_rmHealth = AnalyzeRaceMenuSetup(g_dataDir);
					g_rmHealthLoaded = true;
					g_rmHealthStatusText = summary;
					g_rmHealthStatusIsError = !ok;
					g_rmHealthStatusIsSuccess = ok;
				}
				PopAccentButtonColor(g_rmHealth.pendingFixes > 0 || g_rmHealth.nogginConflict);

				smf::SetCursorPos(ImVec2(bLocal.x, bLocal.y + bannerH + 8.0f));
			}

			const bool threeCol = (totalAvailW >= 1040.0f && !g_rmDockMode);
			const bool stacked = (totalAvailW < 920.0f);
			const float leftW = threeCol
				? std::clamp(totalAvailW * 0.24f, 240.0f, 300.0f)
				: (stacked ? 0.0f : std::clamp(totalAvailW * 0.40f, 260.0f, 440.0f));
			const float centerW = threeCol ? std::clamp(totalAvailW * 0.40f, 360.0f, 520.0f) : 0.0f;
			const float leftH = stacked ? 276.0f : 0.0f;

			// Left/Top Pane — Dynamic Visual Preset & Hair Card Grid
			const bool leftOpen = smf::BeginChild("##rm_left_pane", ImVec2(leftW, leftH), ImGuiChildFlags_Border);
			if (leftOpen) {
				const float paneW = std::max(180.0f, smf::GetContentRegionAvail().x);
				const char* rescanLbl = Tr("rm.rescan");
				const float rescanW = std::max(84.0f, CalcButtonWidth(rescanLbl));
				const bool stackSearch = paneW < (rescanW + 140.0f);
				if (auto fn = smf::GetAPI().igSetNextItemWidth) {
					fn(stackSearch ? paneW : std::max(100.0f, paneW - rescanW - 8.0f));
				}
				smf::InputTextWithHint("##rm_preset_search", Tr("rm.search_presets"), g_rmPresetSearch, sizeof(g_rmPresetSearch));
				if (!stackSearch) smf::SameLine(0.0f, 6.0f);
				if (smf::Button(rescanLbl, ImVec2(rescanW, 0.0f))) {
					RefreshRaceMenuLocked();
					g_rmStatusText.clear();
				}

				// Roadmap v3.5 pill for 3D offscreen thumbnails
				{
					const ImVec2 pillPos = smf::GetCursorScreenPos();
					ImDrawList* dl = smf::GetWindowDrawList();
					const std::string rmNote = FitTextToWidth(Tr("rm.roadmap_3d"), std::max(60.0f, paneW - 16.0f));
					const ImVec2 rmSz = MeasureSize(rmNote.c_str(), true);
					const float pillH = std::max(22.0f, rmSz.y + 6.0f);
					smf::DrawListAddRectFilled(dl, pillPos, ImVec2(pillPos.x + paneW, pillPos.y + pillH),
						smf::ColorU32(0.14f, 0.18f, 0.25f, 0.72f), 5.0f);
					smf::DrawListAddRect(dl, pillPos, ImVec2(pillPos.x + paneW, pillPos.y + pillH),
						smf::ColorU32(acc.x, acc.y, acc.z, 0.30f), 5.0f, ImDrawFlags_None, 1.0f);
					DrawLabel(ImVec2(pillPos.x + 8.0f, pillPos.y + (pillH - rmSz.y) * 0.5f), mutedText, rmNote.c_str());
					smf::Dummy(ImVec2(paneW, pillH + 2.0f));
				}

				smf::Separator();
				smf::Spacing();

				const std::string presetQuery = ToLowerAscii(g_rmPresetSearch);
				std::vector<int> filteredPresetIdx;
				filteredPresetIdx.reserve(g_rmPresets.size());
				for (std::size_t i = 0; i < g_rmPresets.size(); ++i) {
					if (presetQuery.empty() ||
					    ContainsCI(g_rmPresets[i].name, presetQuery) ||
					    ContainsCI(g_rmPresets[i].bodyType, presetQuery) ||
					    ContainsCI(g_rmPresets[i].hairTypeLabel, presetQuery)) {
						filteredPresetIdx.push_back(static_cast<int>(i));
					}
				}

				if (g_rmPresets.empty()) {
					smf::Spacing();
					TextColoredWrapped(warnCol, "%s", Tr("rm.no_presets"));
					smf::Spacing();
					smf::TextWrapped("%s", Tr("rm.no_presets_hint"));
				} else if (filteredPresetIdx.empty()) {
					TextColoredWrapped(mutedText, "%s", Tr("hub.no_matches"));
				} else {
					const float cardGap = 8.0f;
					const float gridW = std::max(200.0f, smf::GetContentRegionAvail().x);
					const int cols = stacked ? ((gridW >= 360.0f) ? 2 : 1) : ((gridW >= 300.0f) ? 2 : 1);
					const float cardW = (cols == 2) ? (gridW - cardGap) * 0.5f : gridW;
					const float portraitH = stacked ? std::clamp(cardW * 0.42f, 76.0f, 102.0f) : std::clamp(cardW * 0.78f, 92.0f, 132.0f);
					const float cardLineH = std::max(18.0f, MeasureSize("Ag", true).y);
					const float cardH = portraitH + 7.0f + cardLineH + 4.0f + cardLineH + 10.0f;

					for (std::size_t k = 0; k < filteredPresetIdx.size(); ++k) {
						const int idx = filteredPresetIdx[k];
						const RaceMenuPreset& preset = g_rmPresets[static_cast<std::size_t>(idx)];
						const bool isSelected = (idx == g_rmSelectedIdx);

						if (cols == 2 && (k % 2 == 1)) {
							smf::SameLine(0.0f, cardGap);
						}

						smf::PushID(preset.name.c_str());
						const ImVec2 cStart = smf::GetCursorScreenPos();
						const ImVec2 cEnd(cStart.x + cardW, cStart.y + cardH);
						const bool clicked = smf::InvisibleButton("##rm_card", ImVec2(cardW, cardH));
						const bool hovered = smf::IsItemHovered();

						ImDrawList* dl = smf::GetWindowDrawList();
						const ImU32 cardBg = isSelected
							? smf::ColorU32(acc.x, acc.y, acc.z, 0.16f)
							: (hovered ? smf::ColorU32(0.14f, 0.17f, 0.23f, 0.94f) : smf::ColorU32(0.08f, 0.10f, 0.14f, 0.90f));
						const ImU32 cardBorder = isSelected
							? smf::ColorU32(0.95f, 0.78f, 0.34f, 0.98f)
							: (hovered ? smf::ColorU32(acc.x, acc.y, acc.z, 0.65f) : smf::ColorU32(1.0f, 1.0f, 1.0f, 0.12f));

						smf::DrawListAddRectFilled(dl, cStart, cEnd, cardBg, 8.0f);
						DrawProceduralPortrait(dl, ImVec2(cStart.x + 4.0f, cStart.y + 4.0f), ImVec2(cEnd.x - 4.0f, cStart.y + portraitH), preset);

						// Top-left SMP / Static pill
						float leftPillRight = cStart.x + 8.0f;
						{
							const char* hairLbl = preset.hairTypeLabel.c_str();
							const ImVec4 pCol = preset.hasSmpHair ? smpCol : mutedText;
							const float pw = DrawCenteredPill(dl, ImVec2(cStart.x + 8.0f, cStart.y + 18.0f), false, cStart.y + 18.0f, hairLbl, pCol, 0.30f, 0.82f, 6.0f, 2.0f, 28.0f, 6.0f);
							leftPillRight = cStart.x + 8.0f + pw + 6.0f;
						}

						// Top-right Body type pill (only if enough width to avoid colliding)
						{
							const char* bodyLbl = preset.bodyType == "3BA/CBBE" ? "3BA" : preset.bodyType.c_str();
							const ImVec4 bCol = (preset.bodyType == "UBE")
								? ImVec4(0.95f, 0.72f, 0.36f, 1.0f)
								: ((preset.bodyType == "3BA/CBBE" || preset.bodyType == "BHUNP")
									? ImVec4(0.92f, 0.56f, 0.76f, 1.0f)
									: mutedText);
							const float needW = MeasureLabel(bodyLbl) + 12.0f;
							if (cEnd.x - 8.0f - needW > leftPillRight) {
								DrawCenteredPill(dl, ImVec2(cEnd.x - 8.0f, cStart.y + 18.0f), true, cStart.y + 18.0f, bodyLbl, bCol, 0.30f, 0.82f, 6.0f, 2.0f, 28.0f, 6.0f);
							}
						}

						// Bottom label strip: hair RGB swatch dot + preset name + active/total count
						float hr = 0.0f, hg = 0.0f, hb = 0.0f;
						ExtractHairRgb(preset.hairColor, hr, hg, hb);
						const float cardTitleY = cStart.y + portraitH + 7.0f;
						const float cardDotY = cardTitleY + cardLineH * 0.5f;
						smf::DrawListAddCircleFilled(dl, ImVec2(cStart.x + 12.0f, cardDotY), 4.5f, smf::ColorU32(hr, hg, hb, 1.0f), 12);
						smf::DrawListAddCircle(dl, ImVec2(cStart.x + 12.0f, cardDotY), 4.5f, smf::ColorU32(1.0f, 1.0f, 1.0f, 0.45f), 12, 1.0f);

						const std::string title = FitTextToWidth(preset.name, std::max(36.0f, cardW - 30.0f));
						DrawLabel(ImVec2(cStart.x + 21.0f, cardTitleY), isSelected ? ImVec4(0.98f, 0.84f, 0.42f, 1.0f) : snow, title.c_str());

						char cntBuf[48]{};
						std::snprintf(cntBuf, sizeof(cntBuf), "%zu/%zu morphs", preset.activeMorphs, preset.totalMorphs);
						DrawLabel(ImVec2(cStart.x + 9.0f, cardTitleY + cardLineH + 4.0f), mutedText, FitTextToWidth(cntBuf, std::max(36.0f, cardW - 18.0f)).c_str());

						smf::DrawListAddRect(dl, cStart, cEnd, cardBorder, 8.0f, ImDrawFlags_None, isSelected ? 2.0f : 1.0f);

						if (clicked) {
							g_rmSelectedIdx = idx;
							g_rmOriginalSnapshot = preset;
							g_rmHasSnapshot = true;
							g_rmVisibleLimit = 200;
							g_rmActiveOnly = (preset.activeMorphs > 0);
							g_rmStatusText.clear();
						}
						if (hovered) {
							smf::SetTooltip("%s\n%s  |  %s\nActive: %zu / %zu  |  Keys: %zu",
								preset.name.c_str(),
								preset.bodyType.c_str(),
								preset.hairTypeLabel.c_str(),
								preset.activeMorphs,
								preset.totalMorphs,
								preset.totalKeyEntries);
						}
						smf::PopID();
					}
				}
			}
			smf::EndChild();

			if (stacked) {
				smf::Spacing();
			} else {
				smf::SameLine(0.0f, 10.0f);
			}

			// Helper lambdas for Studio Viewport & Action Dock (shared between 3-column center pane & stacked fallback)
			auto drawStudioViewportAndDock = [&](RaceMenuPreset& preset, float paneAvailW, float vpH) {
				// Compact Preset Header Strip
				{
					const ImVec2 hLocal = smf::GetCursorPos();
					const ImVec2 hScreen = smf::GetCursorScreenPos();
					ImDrawList* dl = smf::GetWindowDrawList();
					const float hdrLineH = std::max(19.0f, MeasureSize("Ag", true).y);
					const float hdrStep = hdrLineH + 3.0f;
					const float headerH = std::max(72.0f, 8.0f + hdrStep * 2.0f + hdrLineH + 10.0f);
					const float textMaxW = std::max(80.0f, paneAvailW - 78.0f);
					smf::DrawListAddRectFilled(dl, hScreen, ImVec2(hScreen.x + paneAvailW, hScreen.y + headerH),
						smf::ColorU32(0.075f, 0.094f, 0.130f, 0.90f), 8.0f);
					smf::DrawListAddRect(dl, hScreen, ImVec2(hScreen.x + paneAvailW, hScreen.y + headerH),
						smf::ColorU32(acc.x, acc.y, acc.z, 0.35f), 8.0f, ImDrawFlags_None, 1.0f);
					DrawProceduralPortrait(dl, ImVec2(hScreen.x + 6.0f, hScreen.y + 6.0f), ImVec2(hScreen.x + 60.0f, hScreen.y + headerH - 6.0f), preset);
					DrawLabel(ImVec2(hScreen.x + 70.0f, hScreen.y + 8.0f), snow, FitTextToWidth(preset.name, textMaxW).c_str());
					char metaLine[192]{};
					std::snprintf(metaLine, sizeof(metaLine), "%s  |  %s  |  Head: %s",
						preset.bodyType.c_str(), preset.hairTypeLabel.c_str(), ShortHeadTextureLabel(preset.headTexture).c_str());
					DrawLabel(ImVec2(hScreen.x + 70.0f, hScreen.y + 8.0f + hdrStep), acc, FitTextToWidth(metaLine, textMaxW).c_str());
					char countLine[160]{};
					std::snprintf(countLine, sizeof(countLine),
						de ? "Aktiv: %zu/%zu  |  Keys: %zu  |  #%06X" : "Active: %zu/%zu  |  Keys: %zu  |  #%06X",
						preset.activeMorphs, preset.totalMorphs, preset.totalKeyEntries, preset.hairColor & 0x00FFFFFFu);
					DrawLabel(ImVec2(hScreen.x + 70.0f, hScreen.y + 8.0f + hdrStep * 2.0f), mutedText, FitTextToWidth(countLine, textMaxW).c_str());
					smf::SetCursorPos(ImVec2(hLocal.x, hLocal.y + headerH + 6.0f));
				}

				// Studio Viewport Header + Floating Overlay Toggle
				{
					WrapRow vpHdrRow(8.0f);
					vpHdrRow.Next(MeasureLabel(Tr("rm.studio_viewport")));
					smf::TextColored(acc, "%s", Tr("rm.studio_viewport"));
					const char* dockLbl = Tr("rm.dock_mode");
					vpHdrRow.Next(CalcCheckboxWidth(dockLbl));
					smf::Checkbox(dockLbl, &g_rmDockMode);
				}

				if (!g_rmDockMode) {
					const ImVec2 vpLocal = smf::GetCursorPos();
					const ImVec2 vpStart = smf::GetCursorScreenPos();
					ImDrawList* dl = smf::GetWindowDrawList();
					int unusedCat = -2;
					DrawStudioViewport3D(dl, vpStart, ImVec2(vpStart.x + paneAvailW, vpStart.y + vpH),
						preset, g_rmYaw, g_rmLighting, g_rmCamera, g_rmCategoryFilter, de, unusedCat);
					struct ZoneHit { int cat; float yFrac; const char* id; };
					static constexpr std::array<ZoneHit, 5> kHits = {{
						{ static_cast<int>(MorphCategory::HairSMP),       0.17f, "##hz_hair" },
						{ static_cast<int>(MorphCategory::EyesBrows),     0.30f, "##hz_eyes" },
						{ static_cast<int>(MorphCategory::Face),          0.42f, "##hz_face" },
						{ static_cast<int>(MorphCategory::Body),          0.58f, "##hz_body" },
						{ static_cast<int>(MorphCategory::MakeupOverlays),0.72f, "##hz_ovl" }
					}};
					for (std::size_t zi = 0; zi < kHits.size(); ++zi) {
						const bool rightSide = (zi % 2 == 1);
						const float py = vpLocal.y + vpH * kHits[zi].yFrac - 12.0f;
						const float px = vpLocal.x + (rightSide ? paneAvailW * 0.54f : 4.0f);
						smf::SetCursorPos(ImVec2(px, py));
						if (smf::InvisibleButton(kHits[zi].id, ImVec2(paneAvailW * 0.42f, 24.0f))) {
							g_rmCategoryFilter = (g_rmCategoryFilter == kHits[zi].cat) ? -1 : kHits[zi].cat;
							g_rmVisibleLimit = 200;
						}
					}
					smf::SetCursorPos(ImVec2(vpLocal.x, vpLocal.y + vpH + 6.0f));

					// Turntable Yaw + Lighting Preset (exact width budget so right label never clips)
					const ImGuiStyle* ctrlSt = smf::GetStyle();
					const float innerX = ctrlSt ? ctrlSt->ItemInnerSpacing.x : 4.0f;
					const char* yawLbl = Tr("rm.yaw");
					const char* lightLbl = Tr("rm.lighting");
					const float yawLblW = MeasureLabel(yawLbl) + innerX + 4.0f;
					const float lightLblW = MeasureLabel(lightLbl) + innerX + 4.0f;
					const float minYawSliderW = 72.0f;
					const float minLightComboW = 112.0f;
					const bool pairCtrls = (paneAvailW >= (minYawSliderW + yawLblW + 8.0f + minLightComboW + 4.0f));
					const std::string lightItems =
						std::string(Tr("rm.light.gold")) + '\0' +
						Tr("rm.light.cool") + '\0' +
						Tr("rm.light.warm") + '\0' +
						Tr("rm.light.dramatic") + '\0';
					if (pairCtrls) {
						const float remainW = paneAvailW - yawLblW - 8.0f - 2.0f;
						const float comboW = std::clamp(remainW * 0.50f, minLightComboW, std::max(minLightComboW, remainW - minYawSliderW));
						const float yawW = std::max(minYawSliderW, remainW - comboW);
						if (auto fn = smf::GetAPI().igSetNextItemWidth) fn(yawW);
						smf::SliderFloat(yawLbl, &g_rmYaw, -180.0f, 180.0f, "%.0f°");
						smf::SameLine(0.0f, 8.0f);
						if (auto fn = smf::GetAPI().igSetNextItemWidth) fn(comboW);
						smf::Combo("##rm_lighting", &g_rmLighting, lightItems.c_str());
						if (smf::IsItemHovered()) smf::SetTooltip("%s", lightLbl);
					} else {
						if (auto fn = smf::GetAPI().igSetNextItemWidth) fn(std::max(80.0f, paneAvailW - yawLblW));
						smf::SliderFloat(yawLbl, &g_rmYaw, -180.0f, 180.0f, "%.0f°");
						if (auto fn = smf::GetAPI().igSetNextItemWidth) fn(std::max(100.0f, paneAvailW - lightLblW));
						smf::Combo(lightLbl, &g_rmLighting, lightItems.c_str());
					}

					// Camera Framing Pills
					WrapRow camRow(6.0f);
					static constexpr std::array<const char*, 4> kCamKeys = { "rm.cam.full", "rm.cam.bust", "rm.cam.hair", "rm.cam.profile" };
					for (int ci = 0; ci < 4; ++ci) {
						const char* cl = Tr(kCamKeys[static_cast<std::size_t>(ci)]);
						camRow.Next(CalcIconPillWidth(cl));
						char cid[24]{};
						std::snprintf(cid, sizeof(cid), "##rm_cam_%d", ci);
						if (DrawIconPillButton(cid, cl, IconId::Palette, acc, g_rmCamera == ci)) {
							g_rmCamera = ci;
							if (ci == 3) g_rmYaw = 68.0f;
							else if (ci == 0 || ci == 1) g_rmYaw = 0.0f;
						}
					}
				} else {
					TextColoredWrapped(mutedText, "%s", Tr("rm.dock_hint"));
				}

				smf::Spacing();
				smf::Separator();
				smf::Spacing();

				// Studio Action Dock: DNA Blend + Save Preset + Save Active
				if (g_rmPresets.size() >= 2) {
					WrapRow blendRow(6.0f);
					std::string blendList;
					for (const auto& p : g_rmPresets) {
						blendList.append(p.name).push_back('\0');
					}
					if (g_rmBlendIdx < 0 || static_cast<std::size_t>(g_rmBlendIdx) >= g_rmPresets.size()) {
						g_rmBlendIdx = 0;
					}
					const float cbW = std::min(165.0f, paneAvailW * 0.42f);
					blendRow.Next(cbW);
					if (auto fn = smf::GetAPI().igSetNextItemWidth) fn(cbW);
					smf::Combo(Tr("rm.blend_title"), &g_rmBlendIdx, blendList.c_str());
					const float slW = std::min(96.0f, paneAvailW * 0.24f);
					blendRow.Next(slW);
					if (auto fn = smf::GetAPI().igSetNextItemWidth) fn(slW);
					smf::SliderFloat("##rm_blend_alpha", &g_rmBlendAlpha, 0.05f, 1.0f, "%.2f");
					const char* blendBtn = Tr("rm.blend_apply");
					blendRow.Next(CalcButtonWidth(blendBtn));
					if (smf::Button(blendBtn) && g_rmBlendIdx != g_rmSelectedIdx) {
						BlendPresets(preset, g_rmPresets[static_cast<std::size_t>(g_rmBlendIdx)], g_rmBlendAlpha, g_rmCategoryFilter);
						g_rmStatusText = "DNA Blend applied.";
						g_rmStatusIsError = false;
						g_rmStatusIsSuccess = true;
					}
					smf::Spacing();
				}

				{
					WrapRow saveRow(8.0f);
					const char* savePresetLbl = Tr("rm.save_preset");
					saveRow.Next(CalcButtonWidth(savePresetLbl));
					DrawAccentButtonColor(true);
					if (smf::Button(savePresetLbl)) {
						std::string err;
						if (SavePresetAtomic(preset, preset.filePath, err)) {
							g_rmStatusText = std::string(Tr("rm.saved_ok")) + DisplayPath(preset.filePath.filename());
							g_rmStatusIsError = false;
							g_rmStatusIsSuccess = true;
						} else {
							g_rmStatusText = std::string(Tr("rm.saved_err")) + err;
							g_rmStatusIsError = true;
							g_rmStatusIsSuccess = false;
						}
					}
					PopAccentButtonColor(true);
					const char* saveActiveLbl = Tr("rm.save_active");
					saveRow.Next(CalcButtonWidth(saveActiveLbl));
					if (smf::Button(saveActiveLbl)) {
						const std::filesystem::path outPath =
							g_dataDir / L"SKSE" / L"Plugins" / L"CharGen" / L"Presets" / L"Aetherium_Active.jslot";
						std::string err;
						if (SavePresetAtomic(preset, outPath, err)) {
							g_rmStatusText = std::string(Tr("rm.saved_ok")) + "Aetherium_Active.jslot";
							g_rmStatusIsError = false;
							g_rmStatusIsSuccess = true;
						} else {
							g_rmStatusText = std::string(Tr("rm.saved_err")) + err;
							g_rmStatusIsError = true;
							g_rmStatusIsSuccess = false;
						}
					}
				}
				if (!g_rmStatusText.empty()) {
					TextColoredWrapped(g_rmStatusIsError ? critCol : (g_rmStatusIsSuccess ? okCol : mutedText),
						"%s", g_rmStatusText.c_str());
				}
			};

			// Column 2 (Center) on wide 3-column desktop viewports
			if (threeCol) {
				const bool centerOpen = smf::BeginChild("##rm_center_pane", ImVec2(centerW, 0.0f), ImGuiChildFlags_Border);
				if (centerOpen) {
					if (g_rmSelectedIdx < 0 || static_cast<std::size_t>(g_rmSelectedIdx) >= g_rmPresets.size()) {
						smf::Spacing();
						TextColoredWrapped(mutedText, "%s", Tr("rm.select_preset"));
					} else {
						const float cAvail = std::max(260.0f, smf::GetContentRegionAvail().x);
						drawStudioViewportAndDock(g_rmPresets[static_cast<std::size_t>(g_rmSelectedIdx)], cAvail, 320.0f);
					}
				}
				smf::EndChild();
				smf::SameLine(0.0f, 10.0f);
			}

			// Right/Bottom Pane — Character Customizer (Morphs, Hair RGB, Swatches & Scale Tools)
			const bool rightOpen = smf::BeginChild("##rm_right_pane", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Border);
			if (rightOpen) {
				if (g_rmSelectedIdx < 0 || static_cast<std::size_t>(g_rmSelectedIdx) >= g_rmPresets.size()) {
					smf::Spacing();
					TextColoredWrapped(mutedText, "%s", Tr("rm.select_preset"));
				} else {
					RaceMenuPreset& preset = g_rmPresets[static_cast<std::size_t>(g_rmSelectedIdx)];
					const float rAvail = std::max(240.0f, smf::GetContentRegionAvail().x);

					if (!threeCol) {
						drawStudioViewportAndDock(preset, rAvail, 216.0f);
						smf::Spacing();
						smf::Separator();
						smf::Spacing();
					}

					// Hair Color RGB editor + Weight slider
					{
						float col[4] = {0.0f, 0.0f, 0.0f, 1.0f};
						ExtractHairRgb(preset.hairColor, col[0], col[1], col[2]);
						const bool pairSliders = (rAvail > 640.0f);
						if (auto fn = smf::GetAPI().igSetNextItemWidth) {
							fn(pairSliders ? std::min(210.0f, rAvail * 0.36f) : std::max(140.0f, rAvail * 0.62f));
						}
						if (smf::ColorEdit4(Tr("rm.hair_color"), col, ImGuiColorEditFlags_NoAlpha | ImGuiColorEditFlags_DisplayRGB)) {
							preset.hairColor = PackHairRgb(col[0], col[1], col[2]);
						}
						if (pairSliders) {
							smf::SameLine(0.0f, 14.0f);
						}
						if (auto fn = smf::GetAPI().igSetNextItemWidth) {
							fn(pairSliders ? std::min(220.0f, rAvail * 0.34f) : std::max(140.0f, rAvail * 0.62f));
						}
						float weightF = static_cast<float>(preset.weight);
						if (smf::SliderFloat(Tr("rm.weight"), &weightF, 0.0f, 100.0f, "%.1f")) {
							preset.weight = static_cast<double>(weightF);
						}
					}

					// 10 Clickable Next-Gen Hair Swatches
					{
						struct Swatch { const char* name; std::uint8_t r, g, b; };
						static constexpr std::array<Swatch, 10> kHairSwatches = {{
							{ "Platinum",    236, 232, 224 },
							{ "Raven",        28,  26,  32 },
							{ "Auburn",      146,  62,  38 },
							{ "Obsidian",     18,  22,  32 },
							{ "Silver-Blue", 168, 194, 224 },
							{ "Copper",      188,  98,  48 },
							{ "Honey",       212, 174, 112 },
							{ "Rose Gold",   216, 152, 146 },
							{ "Ash Brown",   112,  92,  78 },
							{ "Crimson",     158,  34,  42 }
						}};
						WrapRow swRow(5.0f);
						swRow.Next(MeasureLabel(Tr("rm.swatches")));
						smf::TextColored(mutedText, "%s", Tr("rm.swatches"));
						for (std::size_t si = 0; si < kHairSwatches.size(); ++si) {
							const auto& sw = kHairSwatches[si];
							swRow.Next(24.0f);
							smf::PushID(sw.name);
							const ImVec2 sp = smf::GetCursorScreenPos();
							const bool hit = smf::InvisibleButton("##sw", ImVec2(22.0f, 22.0f));
							ImDrawList* dl = smf::GetWindowDrawList();
							smf::DrawListAddCircleFilled(dl, ImVec2(sp.x + 11.0f, sp.y + 11.0f), 9.0f,
								smf::ColorU32(sw.r / 255.0f, sw.g / 255.0f, sw.b / 255.0f, 1.0f), 14);
							smf::DrawListAddCircle(dl, ImVec2(sp.x + 11.0f, sp.y + 11.0f), 9.5f,
								smf::IsItemHovered() ? smf::ColorU32(acc) : smf::ColorU32(1.0f, 1.0f, 1.0f, 0.35f), 14, 1.2f);
							if (hit) {
								SetHairColorRgb(preset, sw.r, sw.g, sw.b);
							}
							if (smf::IsItemHovered()) {
								smf::SetTooltip("%s", sw.name);
							}
							smf::PopID();
						}
					}

					smf::Spacing();
					{
						WrapRow toolRow(6.0f);
						const char* upLbl = Tr("rm.scale_up");
						const char* dnLbl = Tr("rm.scale_down");
						const char* rstLbl = Tr("rm.reset_cat");
						const char* revLbl = Tr("rm.revert");
						toolRow.Next(CalcButtonWidth(upLbl));
						if (smf::Button(upLbl)) { ApplyArchetypeScale(preset, g_rmCategoryFilter, 1.10); }
						toolRow.Next(CalcButtonWidth(dnLbl));
						if (smf::Button(dnLbl)) { ApplyArchetypeScale(preset, g_rmCategoryFilter, 0.85); }
						toolRow.Next(CalcButtonWidth(rstLbl));
						if (smf::Button(rstLbl)) { ResetCategoryMorphs(preset, g_rmCategoryFilter); }
						if (g_rmHasSnapshot && g_rmOriginalSnapshot.filePath == preset.filePath) {
							toolRow.Next(CalcButtonWidth(revLbl));
							if (smf::Button(revLbl)) {
								preset = g_rmOriginalSnapshot;
								g_rmStatusText = "Reverted to original snapshot.";
								g_rmStatusIsError = false;
								g_rmStatusIsSuccess = true;
							}
						}
					}

					smf::Spacing();
					smf::Separator();
					smf::Spacing();

					// All 7 Category Pills wrapped cleanly across rows
					{
						WrapRow catRow(6.0f);
						const char* allCatLbl = Tr("rm.all_categories");
						catRow.Next(CalcIconPillWidth(allCatLbl));
						if (DrawIconPillButton("##rm_cat_all", allCatLbl, IconId::Other, acc, g_rmCategoryFilter == -1)) {
							g_rmCategoryFilter = -1;
							g_rmVisibleLimit = 200;
						}
						static constexpr std::array<MorphCategory, 6> kMorphCats = {
							MorphCategory::Body,
							MorphCategory::Face,
							MorphCategory::HairSMP,
							MorphCategory::EyesBrows,
							MorphCategory::MakeupOverlays,
							MorphCategory::Other
						};
						for (std::size_t ci = 0; ci < kMorphCats.size(); ++ci) {
							const MorphCategory cat = kMorphCats[ci];
							const char* catLbl = MorphCategoryLabel(cat, de);
							catRow.Next(CalcIconPillWidth(catLbl));
							char pid[32]{};
							std::snprintf(pid, sizeof(pid), "##rm_cat_%zu", ci);
							if (DrawIconPillButton(pid, catLbl, IconId::Palette, MorphCategoryColor(cat),
								g_rmCategoryFilter == static_cast<int>(cat))) {
								g_rmCategoryFilter = static_cast<int>(cat);
								g_rmVisibleLimit = 200;
							}
						}
					}

					smf::Spacing();
					{
						const char* activeOnlyLbl = Tr("rm.active_only");
						const float cbW = CalcCheckboxWidth(activeOnlyLbl);
						const bool stackFilter = (rAvail < cbW + 170.0f);
						if (smf::Checkbox(activeOnlyLbl, &g_rmActiveOnly)) {
							g_rmVisibleLimit = 200;
						}
						if (!stackFilter) {
							smf::SameLine(0.0f, 12.0f);
						}
						if (auto fn = smf::GetAPI().igSetNextItemWidth) {
							fn(stackFilter ? rAvail : std::max(140.0f, smf::GetContentRegionAvail().x));
						}
						if (smf::InputTextWithHint("##rm_morph_search", Tr("rm.search_morphs"), g_rmMorphSearch, sizeof(g_rmMorphSearch))) {
							g_rmVisibleLimit = 200;
						}
					}

					smf::Separator();

					// Scrollable Morph Slider List (paginated cap keeps 60 FPS on 1,500+ morph presets)
					const auto matches = FilterMorphs(preset, g_rmCategoryFilter, g_rmActiveOnly, g_rmMorphSearch);
					const bool morphListOpen = smf::BeginChild("##rm_morph_list", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
					if (morphListOpen) {
						if (matches.empty()) {
							smf::Spacing();
							TextColoredWrapped(mutedText, "%s", Tr("rm.no_morphs_match"));
						} else {
							const std::size_t renderCount = std::min(matches.size(), g_rmVisibleLimit);
							bool statsDirty = false;
							for (std::size_t mi = 0; mi < renderCount; ++mi) {
								const std::size_t morphIdx = matches[mi];
								MorphEntry& m = preset.bodyMorphs[morphIdx];
								const ImVec4 catCol = MorphCategoryColor(m.category);

								std::size_t keyIdx = 0;
								double bestAbs = 0.0;
								if (!m.keys.empty()) {
									bestAbs = std::fabs(m.keys[0].value);
									for (std::size_t ki = 1; ki < m.keys.size(); ++ki) {
										const double cur = std::fabs(m.keys[ki].value);
										if (cur > bestAbs) {
											bestAbs = cur;
											keyIdx = ki;
										}
									}
								}

								smf::PushID(m.name.c_str());
								char rowId[32]{};
								std::snprintf(rowId, sizeof(rowId), "%zu", morphIdx);
								smf::PushID(rowId);

								const float rowW = std::max(200.0f, smf::GetContentRegionAvail().x);
								const std::string friendly = FormatMorphDisplayName(m.name);
								const bool isAct = m.IsActive();
								const std::string catTag = "[" + std::string(MorphCategoryLabel(m.category, de)) + "]";
								WrapRow lblRow(8.0f);
								const std::string fitFriendly = FitTextToWidth(friendly, std::max(80.0f, rowW - 12.0f));
								lblRow.Next(MeasureLabel(fitFriendly.c_str()));
								smf::TextColored(isAct ? snow : mutedText, "%s", fitFriendly.c_str());
								lblRow.Next(MeasureLabel(catTag.c_str()));
								smf::TextColored(catCol, "%s", catTag.c_str());

								const float rstW = std::max(34.0f, CalcButtonWidth("0##rst"));
								const float sliderW = std::max(110.0f, rowW - rstW - 8.0f);
								if (auto fn = smf::GetAPI().igSetNextItemWidth) {
									fn(sliderW);
								}
								if (!m.keys.empty()) {
									float val = static_cast<float>(m.keys[keyIdx].value);
									const float minV = std::min(-1.5f, val);
									const float maxV = std::max(2.0f, val);
									if (smf::SliderFloat("##mv", &val, minV, maxV, "%.3f")) {
										m.keys[keyIdx].value = static_cast<double>(val);
										statsDirty = true;
									}
									smf::SameLine(0.0f, 6.0f);
									if (smf::Button("0##rst", ImVec2(rstW, 0.0f))) {
										for (auto& k : m.keys) {
											k.value = 0.0;
										}
										statsDirty = true;
									}
								} else {
									float zero = 0.0f;
									if (smf::SliderFloat("##mv", &zero, -1.5f, 2.0f, "%.3f")) {
										m.keys.push_back(MorphKey{"RaceMenu", static_cast<double>(zero)});
										statsDirty = true;
									}
									smf::SameLine(0.0f, 6.0f);
									smf::Button("0##rst", ImVec2(rstW, 0.0f));
								}

								smf::Spacing();
								smf::PopID();
								smf::PopID();
							}

							if (statsDirty) {
								RecomputePresetActiveCount(preset);
							}

							if (matches.size() > renderCount) {
								const std::size_t rem = matches.size() - renderCount;
								char moreBuf[96]{};
								std::snprintf(moreBuf, sizeof(moreBuf), LocalFormat("rm.show_more", "%zu"), rem);
								if (smf::Button(moreBuf, ImVec2(-1.0f, 30.0f))) {
									g_rmVisibleLimit += 200;
								}
							}
						}
					}
					smf::EndChild();
				}
			}
			smf::EndChild();
		}

		void DrawGlobalSearchPageLocked()
		{
			const ImVec4 acc = AccentColorVec(1.0f);
			const ImVec4 mutedText(0.68f, 0.77f, 0.84f, 1.0f);

			{
				const char* gsTitle = LocalFormat("nav.global_search");
				char gsSub[128]{};
				std::snprintf(gsSub, sizeof(gsSub), LocalFormat("ui.settings_across_mods", "%zu%zu"), CountTotalSettingsLocked(), g_mods.size());
				WrapRow hdrRow(8.0f);
				hdrRow.Next(MeasureLabel(gsTitle));
				smf::TextColored(acc, "%s", gsTitle);
				hdrRow.Next(MeasureLabel(gsSub));
				TextColoredWrapped(mutedText, "%s", gsSub);
			}
			smf::Spacing();

			{
				const float availW = std::max(200.0f, smf::GetContentRegionAvail().x);
				const char* clearLbl = LocalFormat("ui.clear");
				const float clearW = CalcButtonWidth(clearLbl);
				const bool stackSearch = availW < (clearW + 160.0f);
				if (auto fn = smf::GetAPI().igSetNextItemWidth) {
					fn(stackSearch ? availW : std::max(140.0f, availW - clearW - 8.0f));
				}
				smf::InputTextWithHint(
					"##global_search_input",
					LocalFormat("search.placeholder"),
					g_globalSearchBuf,
					sizeof(g_globalSearchBuf));
				if (!stackSearch) smf::SameLine(0.0f, 8.0f);
				if (smf::Button(clearLbl)) {
					g_globalSearchBuf[0] = '\0';
					g_cachedGlobalQuery.clear();
					g_globalResults.clear();
				}
			}
			smf::Spacing();
			{
				WrapRow hintRow(6.0f);
				const char* fltLbl = LocalFormat("ui.filters");
				hintRow.Next(MeasureLabel(fltLbl));
				smf::TextColored(mutedText, "%s", fltLbl);
				static constexpr std::array<const char*, 7> kHints = {
					"physics", "damage", "camera", "ostim", "scale", "hud", "fps"
				};
				for (std::size_t i = 0; i < kHints.size(); ++i) {
					hintRow.Next(CalcButtonWidth(kHints[i]));
					if (smf::Button(kHints[i])) {
						std::snprintf(g_globalSearchBuf, sizeof(g_globalSearchBuf), "%s", kHints[i]);
					}
				}
			}

			const std::string curQuery(g_globalSearchBuf);
			if (curQuery != g_cachedGlobalQuery || g_cachedGlobalGen != g_scanGen) {
				g_cachedGlobalQuery = curQuery;
				g_cachedGlobalGen = g_scanGen;
				if (curQuery.empty()) {
					g_globalResults.clear();
				} else {
					g_globalResults = SearchAllSettings(g_mods, g_modDomains, curQuery, 200);
				}
			}

			smf::Separator();
			if (curQuery.empty()) {
				smf::Spacing();
				TextColoredWrapped(mutedText, "%s", LocalFormat("ui.type_one_or_more_words_such_as_cbpc_gravity"));
				TextColoredWrapped(mutedText, "%s", LocalFormat("ui.select_a_result_to_inspect_it_in_mod_hub"));
				return;
			}

			TextColoredWrapped(acc, LocalFormat("ui.matches_147", "%zu%s"), g_globalResults.size(), g_globalResults.size() >= 200 ? LocalFormat("ui.limit_200") : "");
			smf::Spacing();

			const bool listOpen = smf::BeginChild("##global_results_list", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Border);
			if (listOpen) {
				if (g_globalResults.empty()) {
					TextColoredWrapped(mutedText, LocalFormat("ui.no_settings_found_for", "%s"), curQuery.c_str());
				} else {
					for (std::size_t i = 0; i < g_globalResults.size(); ++i) {
						const GlobalSettingMatch& hit = g_globalResults[i];
						const ImVec4 domCol = DomainColor(hit.domain);

						char idBuf[40]{};
						std::snprintf(idBuf, sizeof(idBuf), "##gs_hit_%zu", i);

						const float rowW = std::max(240.0f, smf::GetContentRegionAvail().x);
						const float rowH = 52.0f;
						const ImVec2 screenStart = smf::GetCursorScreenPos();
						const bool clicked = smf::InvisibleButton(idBuf, ImVec2(rowW, rowH));
						const bool hovered = smf::IsItemHovered();

						ImDrawList* dl = smf::GetWindowDrawList();
						const ImVec2 pMax(screenStart.x + rowW, screenStart.y + rowH);
						const ImU32 bg = hovered ? smf::ColorU32(0.18f, 0.21f, 0.26f, 0.90f) : smf::ColorU32(0.10f, 0.12f, 0.16f, 0.68f);
						const ImU32 border = hovered ? smf::ColorU32(domCol.x, domCol.y, domCol.z, 0.72f) : smf::ColorU32(1.0f, 1.0f, 1.0f, 0.07f);
						smf::DrawListAddRectFilled(dl, screenStart, pMax, bg, 7.0f);
						smf::DrawListAddRect(dl, screenStart, pMax, border, 7.0f, ImDrawFlags_None, 1.0f);

						DrawIconBadge(
							dl,
							DomainIcon(hit.domain),
							ImVec2(screenStart.x + 10.0f, screenStart.y + (rowH - 28.0f) * 0.5f),
							28.0f,
							smf::ColorU32(domCol.x, domCol.y, domCol.z, 0.18f),
							smf::ColorU32(domCol.x, domCol.y, domCol.z, 0.50f),
							smf::ColorU32(domCol),
							6.0f,
							0.60f,
							1.4f);

						const char* openLbl = LocalFormat("ui.open");
						const ImVec2 openSz = MeasureSize(openLbl, true);
						const float textMaxW = std::max(60.0f, rowW - 48.0f - openSz.x - 24.0f);
						const std::string line1 = FitTextToWidth(hit.label + "  (" + hit.key + ")", textMaxW);
						const std::string line2 = FitTextToWidth(hit.modName + "  |  [" + hit.sectionName + "]  |  " + SourceShortBadge(hit.source), textMaxW);
						DrawLabel(ImVec2(screenStart.x + 48.0f, screenStart.y + 6.0f), ImVec4(0.96f, 0.94f, 0.98f, 1.0f), line1.c_str());
						DrawLabel(ImVec2(screenStart.x + 48.0f, screenStart.y + 27.0f), domCol, line2.c_str());
						DrawLabel(ImVec2(pMax.x - openSz.x - 14.0f, screenStart.y + (rowH - openSz.y) * 0.5f), hovered ? acc : mutedText, openLbl);

						if (clicked && hit.modIndex < g_mods.size()) {
							JumpToModLocked(g_mods[hit.modIndex].id, hit.key);
						}
					}
				}
			}
			smf::EndChild();
		}


		void PersistTheme()
		{
			auto& cfg = GetThemeConfig();
			cfg.language = CurrentLanguage();
			g_themeStatusIsSuccess = SaveThemeConfig(GetThemeIniPath(), cfg);
			g_themeStatusIsError = !g_themeStatusIsSuccess;
			g_themeStatusText = Tr(g_themeStatusIsSuccess ? "theme.saved_ok" : "theme.save_err");
		}

		void ChangeLanguage(const std::string& language)
		{
			if (!SetLanguage(language)) {
				g_notice = Tr("language.failed");
				return;
			}
			g_diagLoaded = false;
			g_diagItems.clear();
			g_hotkeysDirty = g_paletteDirty = true;
			g_hubStatusText.clear();
			g_dashStatusText.clear();
			g_quickStatusText.clear();
			g_hotkeyStatusText.clear();
			PersistTheme();
		}

		void DrawLanguage()
		{
			std::string options;
			int selected = 0;
			const auto& codes = Languages();
			for (std::size_t n = 0; n < codes.size(); ++n) {
				if (codes[n] == CurrentLanguage()) selected = static_cast<int>(n);
				options.append(LanguageName(codes[n])).push_back('\0');
			}
			if (!codes.empty() && smf::Combo(Tr("theme.language"), &selected, options.c_str()) &&
				static_cast<std::size_t>(selected) < codes.size()) {
				ChangeLanguage(codes[static_cast<std::size_t>(selected)]);
			}
		}

		void ProfileAction(bool importing, bool saveNow = false)
		{
			g_activePage = NavPage::QuickActions;
			if (importing && !RequireClean()) return;
			const auto path = GetDefaultProfilePathLocked();
			std::string error;
			g_quickStatusIsError = true;
			g_quickStatusIsSuccess = false;
			if (path.empty()) {
				g_quickStatusText = Tr(importing ? "ui.import_failed_missing_data_path" : "ui.export_failed_missing_data_path");
			} else if (!importing) {
				g_quickStatusIsSuccess = ExportConfigProfile(g_mods, path, error);
				g_quickStatusIsError = !g_quickStatusIsSuccess;
				g_quickStatusText = g_quickStatusIsSuccess ? Tr("ui.exported") + DisplayPath(path.filename()) : Tr("ui.export_failed") + error;
			} else {
				const auto applied = ImportConfigProfile(g_mods, path, error);
				for (auto& mod : g_mods) RecomputeModDirty(mod);
				InvalidateDirtyMetricsLocked();
				if (!error.empty()) {
					g_quickStatusText = Tr("ui.import_failed") + error;
				} else if (saveNow) {
					SaveAllDirtyModsLocked(g_quickStatusText, g_quickStatusIsError, g_quickStatusIsSuccess);
				} else {
					char message[256]{};
					std::snprintf(message, sizeof(message), LocalFormat("ui.loaded_settings_from_profile_save_to_apply", "%zu"), applied);
					g_quickStatusText = message;
					g_quickStatusIsError = false;
					g_quickStatusIsSuccess = applied > 0;
				}
			}
		}

		void ExecuteCommand(const Command& command)
		{
			switch (command.kind) {
			case CommandKind::Mod:
				JumpToModLocked(g_mods[command.index].id);
				break;
			case CommandKind::Toggle: {
				auto& mod = g_mods[command.index];
				auto& item = mod.sections[command.section].items[command.item];
				item.boolVal = !item.boolVal;
				RecomputeModDirty(mod);
				InvalidateDirtyMetricsLocked();
				JumpToModLocked(mod.id, item.key);
				break;
			}
			case CommandKind::Theme: {
				auto& cfg = GetThemeConfig();
				ApplyPresetDefaults(cfg, static_cast<int>(command.index));
				ApplyAfterglowStyleIfGlobal();
				PersistTheme();
				g_activePage = NavPage::ThemeHook;
				break;
			}
			case CommandKind::Language:
				ChangeLanguage(Languages()[command.index]);
				g_activePage = NavPage::ThemeHook;
				break;
			case CommandKind::Rescan:
				if (RequireClean()) {
					RescanModsLocked();
					g_activePage = NavPage::Dashboard;
				}
				break;
			case CommandKind::AutoConfig:
				g_activePage = NavPage::QuickActions;
				g_requestAutoConfig = true;
				break;
			case CommandKind::Resolve:
				g_activePage = NavPage::Hotkeys;
				g_requestResolve = true;
				break;
			case CommandKind::History:
				g_activePage = NavPage::History;
				break;
			case CommandKind::Export:
			case CommandKind::Import:
				ProfileAction(command.kind == CommandKind::Import);
				break;
			case CommandKind::Diagnostics:
				RefreshDiagnosticsLocked();
				g_activePage = NavPage::Diagnostics;
				break;
			}
		}

		bool BeginDialog(const char* title, const char* id, bool open, float height)
		{
			auto& api = smf::GetAPI();
			const std::string name = std::string(Tr(title)) + "###" + id;
			if (open) api.igOpenPopup(name.c_str(), 0);
			const auto* viewport = smf::GetMainViewport();
			const float width = viewport ? std::min(720.0f, viewport->Size.x * .92f) : 640.0f;
			if (viewport) height = std::min(height, viewport->Size.y * .88f);
			smf::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);
			return api.igBeginPopupModal(name.c_str(), nullptr, ImGuiWindowFlags_NoResize);
		}

		void DrawPalette()
		{
			static char query[256]{};
			static std::vector<const Command*> hits;
			static int cursor = 0;
			auto& api = smf::GetAPI();
			const bool opening = std::exchange(g_requestPalette, false);
			if (!BeginDialog("palette.title", "commands", opening, 480.0f)) return;
			if (opening) {
				query[0] = '\0';
				api.igSetKeyboardFocusHere(0);
			}
			if (api.igSetNextItemWidth) api.igSetNextItemWidth(-1.0f);
			const bool changed = smf::InputTextWithHint("##command", Tr("palette.placeholder"), query, sizeof(query));
			if (opening || changed || g_paletteDirty) {
				if (g_paletteDirty) {
					g_palette.Build(g_mods);
					g_paletteDirty = false;
				}
				hits = g_palette.Search(query);
				cursor = 0;
			}
			const int count = static_cast<int>(std::min<std::size_t>(40, hits.size()));
			const bool next = smf::Pressed(ImGuiKey_DownArrow, true);
			const bool prev = smf::Pressed(ImGuiKey_UpArrow, true);
			if (count) cursor = (cursor + count + (next ? 1 : prev ? -1 : 0)) % count;
			smf::TextUnformatted(Tr("palette.hint"));
			bool execute = smf::Pressed(ImGuiKey_Enter) || smf::Pressed(ImGuiKey_KeypadEnter);
			if (smf::BeginChild("##commandsList", ImVec2(0, -52))) {
				if (!count) smf::TextUnformatted(Tr("palette.no_results"));
				for (int i = 0; i < count; ++i) {
					const auto& label = hits[static_cast<std::size_t>(i)]->label;
					smf::PushID(std::to_string(i).c_str());
					if (smf::Selectable(label.c_str(), i == cursor, ImGuiSelectableFlags_DontClosePopups, ImVec2(0, 30))) {
						cursor = i;
						execute = true;
					}
					if (i == cursor && (next || prev || opening || changed) && api.igSetScrollHereY)
						api.igSetScrollHereY(0.5f);
					smf::PopID();
				}
			}
			smf::EndChild();
			if (smf::Button(Tr("common.close")) || smf::Pressed(ImGuiKey_Escape)) {
				api.igCloseCurrentPopup();
			} else if (execute && count) {
				api.igCloseCurrentPopup();
				ExecuteCommand(*hits[static_cast<std::size_t>(cursor)]);
			}
			api.igEndPopup();
		}

		template <typename Rows, typename Fields>
		void DrawTable(const char* id, const Rows& rows, std::array<const char*, 4> headers, Fields fields)
		{
			auto& api = smf::GetAPI();
			const bool table = api.igBeginTable && api.igEndTable && api.igTableNextColumn;
			if (table && !api.igBeginTable(id, 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable, ImVec2(0,0), 0)) return;
			const auto row = [table, &api](const auto& cells) {
				for (const auto& cell : cells) {
					if (table) api.igTableNextColumn();
					smf::TextWrapped("%s", std::string(cell).c_str());
				}
				if (!table) smf::Separator();
			};
			row(headers);
			for (const auto& value : rows) row(fields(value));
			if (table) api.igEndTable();
		}

		void DrawDiff(const std::vector<Change>& changes)
		{
			DrawTable("##changes", changes,
				{Tr("hotkeys.col_mod"), Tr("timemachine.col_key"), Tr("timemachine.col_before"), Tr("timemachine.col_after")},
				[](const Change& change) {
					return std::array<std::string, 4>{change.modId, change.section + " / " + change.key, change.before, change.after};
				});
		}

		void DrawHistory()
		{
			static std::vector<Snapshot> history;
			static std::vector<Change> pending;
			smf::SeparatorText(Tr("timemachine.title"));
			if (smf::Button(Tr("edit.refresh"))) g_historyDirty = true;
			if (g_historyDirty) {
				history = SnapshotHistory();
				pending = PendingChanges(g_mods);
				g_historyDirty = false;
			}
			smf::SeparatorText(Tr("timemachine.pending_changes"));
			if (pending.empty()) smf::TextWrapped("%s", Tr("timemachine.no_pending"));
			else DrawDiff(pending);
			smf::SeparatorText(Tr("timemachine.snapshots"));
			if (history.empty()) smf::TextWrapped("%s", Tr("timemachine.no_snapshots"));
			for (std::size_t i = 0; i < history.size(); ++i) {
				const auto& snap = history[i];
				smf::PushID(std::to_string(i).c_str());
				if (smf::CollapsingHeader((snap.timestamp + " / " + snap.reason).c_str())) {
					DrawDiff(snap.changes);
					if (smf::Button(Tr("timemachine.rollback")) && RequireClean()) {
						const bool ok = RollbackSnapshot(snap, g_mods);
						g_notice = Tr(ok ? "timemachine.rollback_ok" : "timemachine.rollback_err");
						InvalidateDirtyMetricsLocked();
					}
				}
				smf::PopID();
			}
		}

		int CapturedScanCode()
		{
			static constexpr int letters[] = {
				30,48,46,32,18,33,34,35,23,36,37,38,50,
				49,24,25,16,19,31,20,22,47,17,45,21,44
			};
			static constexpr int functionKeys[] = {59,60,61,62,63,64,65,66,67,68,87,88,100,101,102};
			static constexpr int digits[] = {11,2,3,4,5,6,7,8,9,10};
			static constexpr int keypad[] = {82,79,80,81,75,76,77,71,72,73,83,181,55,74,78,156,141};
			static constexpr std::pair<ImGuiKey,int> special[] = {
				{ImGuiKey_Backspace,0},{ImGuiKey_Delete,0},{ImGuiKey_Tab,15},
				{ImGuiKey_LeftArrow,203},{ImGuiKey_RightArrow,205},{ImGuiKey_UpArrow,200},
				{ImGuiKey_DownArrow,208},{ImGuiKey_PageUp,201},{ImGuiKey_PageDown,209},
				{ImGuiKey_Home,199},{ImGuiKey_End,207},{ImGuiKey_Insert,210},
				{ImGuiKey_Space,57},{ImGuiKey_Enter,28},{ImGuiKey_LeftCtrl,29},
				{ImGuiKey_LeftShift,42},{ImGuiKey_LeftAlt,56},{ImGuiKey_LeftSuper,219},
				{ImGuiKey_RightCtrl,157},{ImGuiKey_RightShift,54},{ImGuiKey_RightAlt,184},
				{ImGuiKey_RightSuper,220},{ImGuiKey_Menu,221},{ImGuiKey_Apostrophe,40},
				{ImGuiKey_Comma,51},{ImGuiKey_Minus,12},{ImGuiKey_Period,52},
				{ImGuiKey_Slash,53},{ImGuiKey_Semicolon,39},{ImGuiKey_Equal,13},
				{ImGuiKey_LeftBracket,26},{ImGuiKey_Backslash,43},{ImGuiKey_RightBracket,27},
				{ImGuiKey_GraveAccent,41},{ImGuiKey_CapsLock,58},{ImGuiKey_ScrollLock,70},
				{ImGuiKey_NumLock,69},{ImGuiKey_PrintScreen,183},{ImGuiKey_Pause,197}
			};
			for (auto [key, scan] : special) if (smf::Pressed(key)) return scan;
			for (int k = ImGuiKey_A; k <= ImGuiKey_Z; ++k)
				if (smf::Pressed(static_cast<ImGuiKey>(k))) return letters[k - ImGuiKey_A];
			for (int k = ImGuiKey_0; k <= ImGuiKey_9; ++k)
				if (smf::Pressed(static_cast<ImGuiKey>(k))) return digits[k - ImGuiKey_0];
			for (int k = ImGuiKey_F1; k <= ImGuiKey_F15; ++k)
				if (smf::Pressed(static_cast<ImGuiKey>(k))) return functionKeys[k - ImGuiKey_F1];
			for (int k = ImGuiKey_Keypad0; k <= ImGuiKey_KeypadEqual; ++k)
				if (smf::Pressed(static_cast<ImGuiKey>(k))) return keypad[k - ImGuiKey_Keypad0];
			return -1;
		}

		void DrawResolution()
		{
			static std::vector<HotkeyResolutionPlan> plan;
			static std::uint64_t generation = 0;
			auto& api = smf::GetAPI();
			const bool opening = std::exchange(g_requestResolve, false);
			if (opening) {
				if (!RequireClean()) return;
				EnsureHotkeyIndexLocked();
				plan = PlanHotkeyConflictResolution(g_hotkeyIndex, g_mods);
				generation = g_scanGen;
			}
			if (!BeginDialog("hotkeys.preview_title", "resolution", opening, 432.0f)) return;
			const bool partial = plan.size() < g_hotkeyIndex.conflictEntryCount - g_hotkeyIndex.conflictKeyCount;
			if (smf::BeginChild("##plan", ImVec2(0,-44))) {
				if (partial) smf::TextWrapped("%s", Tr("hotkeys.shortage"));
				if (plan.empty() && !partial) smf::TextUnformatted(Tr("hotkeys.none_found"));
				if (!plan.empty()) DrawTable("##conflicts", plan,
					{Tr("hotkeys.col_mod"), Tr("hotkeys.col_setting"), Tr("hotkeys.col_old_key"), Tr("hotkeys.col_new_key")},
					[](const HotkeyResolutionPlan& entry) {
						return std::array<std::string, 4>{entry.modName, entry.label,
							DecodeDXScanCode(entry.oldScanCode), DecodeDXScanCode(entry.proposedScanCode)};
					});
			}
			smf::EndChild();
			if (generation != g_scanGen || smf::Button(Tr("hotkeys.cancel")) || smf::Pressed(ImGuiKey_Escape)) {
				api.igCloseCurrentPopup();
			} else if (!plan.empty()) {
				smf::SameLine();
				if (smf::Button(Tr("hotkeys.apply_snapshot")) && RequireClean()) {
					for (const auto& entry : plan) {
						auto& mod = g_mods[entry.modIndex];
						auto& setting = mod.sections[entry.sectionIndex].items[entry.itemIndex];
						setting.intVal = entry.proposedScanCode;
						setting.dirty = mod.dirty = true;
					}
					const bool ok = SaveBatch(g_mods, "hotkeys");
					InvalidateDirtyMetricsLocked();
					EnsureHotkeyIndexLocked();
					g_hotkeyStatusText = Tr(!ok ? "hotkeys.failed" : partial ? "hotkeys.partial" : "hotkeys.resolved_ok");
					g_hotkeyStatusIsError = !ok;
					g_hotkeyStatusIsSuccess = ok && !partial;
					api.igCloseCurrentPopup();
				}
			}
			api.igEndPopup();
		}

		void DrawCapture()
		{
			static std::uint64_t generation = 0;
			auto& api = smf::GetAPI();
			const bool opening = std::exchange(g_requestCapture, false);
			if (opening) generation = g_scanGen;
			if (!BeginDialog("hotkeys.capture", "capture", opening, 160.0f)) return;
			smf::TextWrapped("%s / %s", g_capture.modName.c_str(), g_capture.label.c_str());
			smf::TextWrapped("%s", Tr("hotkeys.capture_waiting"));
			if (generation != g_scanGen || smf::Pressed(ImGuiKey_Escape) || smf::Button(Tr("common.cancel"))) {
				api.igCloseCurrentPopup();
			} else if (!opening) {
				const int code = CapturedScanCode();
				if (code >= 0) {
					auto& mod = g_mods[g_capture.modIndex];
					mod.sections[g_capture.sectionIndex].items[g_capture.itemIndex].intVal = code;
					RecomputeModDirty(mod);
					InvalidateDirtyMetricsLocked();
					g_hotkeyStatusText = Tr("hotkeys.updated");
					g_hotkeyStatusIsError = g_hotkeyStatusIsSuccess = false;
					api.igCloseCurrentPopup();
				}
			}
			api.igEndPopup();
		}

		void DrawHubHeader()
		{
			auto& api = smf::GetAPI();
			const auto pos = smf::GetCursorScreenPos();
			const auto acc=AccentColorVec();
            DrawVectorIcon(smf::GetWindowDrawList(),IconId::Core,{pos.x+16,pos.y+18},24,smf::ColorU32(acc),1.7f);
            Title({pos.x+40,pos.y+6},22,ImVec4(.93f,.97f,1,1),"A E T H E R I U M");
            const auto w=smf::GetContentRegionAvail().x;
            const float btnW=std::min(184.f,std::max(100.f,w));
            smf::Dummy({w>440?std::max(224.f,w-btnW-16.f):std::max(200.f,w),36});
            if(w>440) smf::SameLine(0.0f, 8.0f);
            if(smf::Button("Ctrl + K",{btnW,36})) g_requestPalette=true;
            if(smf::IsItemHovered()) smf::SetTooltip("%s",Tr("app.palette_button"));
            if (smf::ModalReady() && (api.igIsKeyDown(ImGuiKey_LeftCtrl) || api.igIsKeyDown(ImGuiKey_RightCtrl))
				&& smf::Pressed(ImGuiKey_K)) {
				static int lastFrame = -1;
				if (!api.igGetFrameCount || lastFrame != api.igGetFrameCount()) {
					g_requestPalette = true;
					if (api.igGetFrameCount) lastFrame = api.igGetFrameCount();
				}
			}
			if (!g_notice.empty()) {
				if (smf::Button("x##dismiss")) g_notice.clear();
				smf::SameLine();
				smf::TextWrapped("%s", g_notice.c_str());
			}
			smf::Separator();
		}

		void DrawAutoConfig()
		{
			static std::vector<AutoConfigChange> plan;
			static std::uint64_t generation = 0;
			auto& api = smf::GetAPI();
			const bool opening = std::exchange(g_requestAutoConfig, false);
			if (opening) {
				if (!RequireClean()) return;
				EnsureHotkeyIndexLocked();
				const std::filesystem::path appliedPath =
					g_dataDir / L"SKSE" / L"Plugins" / L"AetheriumHub" / L"applied_presets.json";
				const auto presets = DiscoverAuthorPresets(g_dataDir, g_mods, appliedPath);
				plan = BuildAutoConfigPlan(g_mods, g_hotkeyIndex, presets, g_autoConfigOpts);
				generation = g_scanGen;
			}
			if (!BeginDialog("autoconfig.preview_title", "autoconfig", opening, 460.0f)) return;
			if (smf::BeginChild("##acplan", ImVec2(0, -44))) {
				if (plan.empty()) {
					smf::TextUnformatted(Tr("autoconfig.no_changes"));
				} else {
					DrawTable("##autoconfig_table", plan,
						{Tr("hotkeys.col_mod"), Tr("hotkeys.col_setting"), Tr("timemachine.col_after"), Tr("autoconfig.col_reason")},
						[](const AutoConfigChange& ch) {
							return std::array<std::string, 4>{
								ch.modName,
								ch.key + " (" + ch.beforeStr + ")",
								ch.afterStr,
								ch.reason
							};
						});
				}
			}
			smf::EndChild();
			if (generation != g_scanGen || smf::Button(Tr("hotkeys.cancel")) || smf::Pressed(ImGuiKey_Escape)) {
				api.igCloseCurrentPopup();
			} else if (!plan.empty()) {
				smf::SameLine();
				if (smf::Button(Tr("autoconfig.apply_btn")) && RequireClean()) {
					std::string err;
					const bool ok = ApplyAutoConfigPlan(g_mods, plan, err);
					InvalidateDirtyMetricsLocked();
					EnsureHotkeyIndexLocked();
					if (ok) {
						char msg[192]{};
						std::snprintf(msg, sizeof(msg), Tr("autoconfig.applied_ok"), plan.size());
						g_quickStatusText = msg;
						g_quickStatusIsError = false;
						g_quickStatusIsSuccess = true;
					} else {
						g_quickStatusText = std::string(Tr("autoconfig.applied_err")) + err;
						g_quickStatusIsError = true;
						g_quickStatusIsSuccess = false;
					}
					api.igCloseCurrentPopup();
				}
			}
			api.igEndPopup();
		}

		void DrawDialogs()
		{
			if (!smf::ModalReady()) {
				if (g_requestPalette || g_requestCapture || g_requestResolve || g_requestAutoConfig) g_notice = Tr("hotkeys.unavailable");
				g_requestPalette = g_requestCapture = g_requestResolve = g_requestAutoConfig = false;
				return;
			}
			DrawResolution();
			DrawAutoConfig();
			DrawCapture();
			DrawPalette();
		}

		void DrawHotkeysPageLocked()
		{
			EnsureHotkeyIndexLocked();

			const ImVec4 acc = AccentColorVec(1.0f);
			const ImVec4 mutedText(0.68f, 0.77f, 0.84f, 1.0f);
			const ImVec4 okCol = SeverityColor(DiagSeverity::Ok);
			const ImVec4 warnCol = SeverityColor(DiagSeverity::Warning);
			const ImVec4 critCol = SeverityColor(DiagSeverity::Critical);

			{
				const char* hkTitle = LocalFormat("nav.hotkeys");
				char hkSub[128]{};
				std::snprintf(hkSub, sizeof(hkSub), LocalFormat("ui.dx_scan_codes_across_mods", "%zu"), g_mods.size());
				WrapRow hdrRow(8.0f);
				hdrRow.Next(MeasureLabel(hkTitle));
				smf::TextColored(acc, "%s", hkTitle);
				hdrRow.Next(MeasureLabel(hkSub));
				TextColoredWrapped(mutedText, "%s", hkSub);
			}
			smf::Spacing();

			const float availW = std::max(200.0f, smf::GetContentRegionAvail().x);
			const float gap = 8.0f;
			const bool threeCol = availW >= 620.0f;
			const float cardW = threeCol ? (availW - gap * 2.0f) / 3.0f : availW;
			const float cardH = 74.0f;

			char bufBound[32]{}, bufConflicts[48]{}, bufUnbound[32]{};
			std::snprintf(bufBound, sizeof(bufBound), "%zu", g_hotkeyIndex.boundCount);
			std::snprintf(bufConflicts, sizeof(bufConflicts), LocalFormat("ui.keys", "%zu%zu"), g_hotkeyIndex.conflictKeyCount, g_hotkeyIndex.conflictEntryCount);
			std::snprintf(bufUnbound, sizeof(bufUnbound), "%zu", g_hotkeyIndex.unboundCount);

			const ImVec4 conflictCol = (g_hotkeyIndex.conflictKeyCount > 0) ? critCol : okCol;
			DrawMetricCard("##hk_kpi_bound", LocalFormat("ui.bound"), bufBound, IconId::Keyboard, ImVec4(0.46f, 0.84f, 0.76f, 1.0f), cardW, cardH);
			if (threeCol) smf::SameLine(0.0f, gap);
			DrawMetricCard("##hk_kpi_conflicts", LocalFormat("ui.conflicts"), bufConflicts, IconId::Shield, conflictCol, cardW, cardH);
			if (threeCol) smf::SameLine(0.0f, gap);
			DrawMetricCard("##hk_kpi_unbound", LocalFormat("common.unbound"), bufUnbound, IconId::Other, mutedText, cardW, cardH);

			smf::Spacing();

			char fConflictLbl[64]{}, fBoundLbl[64]{}, fUnboundLbl[64]{};
			std::snprintf(fConflictLbl, sizeof(fConflictLbl), LocalFormat("ui.conflicts_only", "%zu"), g_hotkeyIndex.conflictEntryCount);
			std::snprintf(fBoundLbl, sizeof(fBoundLbl), LocalFormat("ui.all_bound", "%zu"), g_hotkeyIndex.boundCount);
			std::snprintf(fUnboundLbl, sizeof(fUnboundLbl), LocalFormat("ui.unbound", "%zu"), g_hotkeyIndex.unboundCount);

			{
				WrapRow fltRow(8.0f);
				fltRow.Next(CalcIconPillWidth(fConflictLbl));
				if (DrawIconPillButton("##hk_flt_conflict", fConflictLbl, IconId::Shield, critCol, g_hotkeyFilter == 0)) {
					g_hotkeyFilter = 0;
				}
				fltRow.Next(CalcIconPillWidth(fBoundLbl));
				if (DrawIconPillButton("##hk_flt_bound", fBoundLbl, IconId::Keyboard, ImVec4(0.46f, 0.84f, 0.76f, 1.0f), g_hotkeyFilter == 1)) {
					g_hotkeyFilter = 1;
				}
				fltRow.Next(CalcIconPillWidth(fUnboundLbl));
				if (DrawIconPillButton("##hk_flt_unbound", fUnboundLbl, IconId::Other, mutedText, g_hotkeyFilter == 2)) {
					g_hotkeyFilter = 2;
				}
				const char* refreshLbl = LocalFormat("ui.refresh_hk");
				fltRow.Next(CalcButtonWidth(refreshLbl));
				if (smf::Button(refreshLbl)) {
					g_hotkeysDirty = true;
					EnsureHotkeyIndexLocked();
				}
			}

			{
				WrapRow hkActRow(8.0f);
				const char* resolveLbl = Tr("hotkeys.auto_resolve");
				const char* tmLbl = Tr("nav.time_machine");
				const char* saveLbl = Tr("common.save");
				hkActRow.Next(CalcButtonWidth(resolveLbl));
				if (smf::Button(resolveLbl)) g_requestResolve = true;
				hkActRow.Next(CalcButtonWidth(tmLbl));
				if (smf::Button(tmLbl)) g_activePage = NavPage::History;
				hkActRow.Next(CalcButtonWidth(saveLbl));
				if (smf::Button(saveLbl)) SaveAllDirtyModsLocked(g_hotkeyStatusText, g_hotkeyStatusIsError, g_hotkeyStatusIsSuccess);
			}
			if (!g_hotkeyStatusText.empty()) {
				smf::Spacing();
				const ImVec4 col = g_hotkeyStatusIsError ? critCol : (g_hotkeyStatusIsSuccess ? okCol : mutedText);
				TextColoredWrapped(col, "%s", g_hotkeyStatusText.c_str());
			}

			smf::Spacing();
			smf::Separator();

			const bool listOpen = smf::BeginChild("##hk_entries_list", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Border);
			if (listOpen) {
				std::size_t shown = 0;
				std::string jumpModId;
				std::string jumpKey;

				for (std::size_t i = 0; i < g_hotkeyIndex.entries.size(); ++i) {
					const HotkeyEntry& e = g_hotkeyIndex.entries[i];
					if (g_hotkeyFilter == 0 && !e.isConflict) {
						continue;
					}
					if (g_hotkeyFilter == 1 && e.scanCode <= 0) {
						continue;
					}
					if (g_hotkeyFilter == 2 && e.scanCode > 0) {
						continue;
					}
					++shown;

					const float rowW = std::max(260.0f, smf::GetContentRegionAvail().x);
					char keyBadge[48]{};
					if (e.scanCode > 0) {
						std::snprintf(keyBadge, sizeof(keyBadge), "%s (%d)", e.keyName.c_str(), e.scanCode);
					} else {
						std::snprintf(keyBadge, sizeof(keyBadge), LocalFormat("ui.unbound_175", "%d"), e.scanCode);
					}
					char openId[32]{};
					std::snprintf(openId, sizeof(openId), "Mod##hk_o_%zu", i);
					const char* capLbl = Tr("hotkeys.capture");
					const float openW = CalcButtonWidth(openId);
					const float capW = CalcButtonWidth(capLbl);
					const float btnGroupW = openW + 6.0f + capW;
					const float btnH = std::max(28.0f, MeasureSize(capLbl, true).y + 8.0f);
					const float badgeW = std::max(84.0f, MeasureLabel(keyBadge) + 18.0f);
					const bool stackBtns = rowW < (badgeW + btnGroupW + 170.0f);
					const float textXOff = 12.0f + badgeW + 12.0f;
					const float textMaxW = stackBtns
						? std::max(80.0f, rowW - textXOff - 12.0f)
						: std::max(80.0f, rowW - textXOff - btnGroupW - 22.0f);
					const std::string line1 = FitTextToWidth(e.modName + "  |  " + e.label, textMaxW);
					std::string line2Raw;
					if (e.isConflict) {
						std::string others;
						for (std::size_t oi = 0; oi < e.conflictMods.size(); ++oi) {
							if (oi > 0) others += ", ";
							others += e.conflictMods[oi];
						}
						line2Raw = std::string(LocalFormat("ui.conflict_with")) + others + "  [" + e.sectionName + "] " + e.key;
					} else {
						line2Raw = "[" + e.sectionName + "] " + e.key + "  |  " + SourceShortBadge(e.source);
					}
					const std::string line2 = FitTextToWidth(line2Raw, textMaxW);
					const float l1H = MeasureSize(line1.c_str(), true).y;
					const float l2H = MeasureSize(line2.c_str(), true).y;
					const float textBlockH = l1H + 4.0f + l2H;
					const float rowH = stackBtns
						? (10.0f + textBlockH + 8.0f + btnH + 10.0f)
						: std::max(66.0f, textBlockH + 22.0f);

					const ImVec2 localStart = smf::GetCursorPos();
					const ImVec2 screenStart = smf::GetCursorScreenPos();
					ImDrawList* dl = smf::GetWindowDrawList();

					const ImVec4 accentCol = e.isConflict ? warnCol : (e.scanCode > 0 ? acc : mutedText);
					const ImVec2 pMax(screenStart.x + rowW, screenStart.y + rowH);
					const ImU32 bg = e.isConflict
						? smf::ColorU32(0.10f, 0.15f, 0.20f, 0.84f)
						: smf::ColorU32(0.075f, 0.092f, 0.125f, 0.72f);
					const ImU32 border = smf::ColorU32(accentCol.x, accentCol.y, accentCol.z, e.isConflict ? 0.14f : 0.08f);

					smf::DrawListAddRectFilled(dl, screenStart, pMax, bg, 8.0f);
					smf::DrawListAddRect(dl, screenStart, pMax, border, 8.0f, ImDrawFlags_None, 1.0f);
					smf::DrawListAddRectFilled(
						dl,
						ImVec2(screenStart.x, screenStart.y + 8.0f),
						ImVec2(screenStart.x + 3.5f, screenStart.y + rowH - 8.0f),
						smf::ColorU32(accentCol),
						2.0f);
					DrawCenteredPill(
						dl,
						ImVec2(screenStart.x + 12.0f, screenStart.y + (stackBtns ? (10.0f + textBlockH * 0.5f) : (rowH * 0.5f))),
						false,
						screenStart.y + (stackBtns ? (10.0f + textBlockH * 0.5f) : (rowH * 0.5f)),
						keyBadge,
						accentCol,
						0.22f,
						0.68f,
						9.0f,
						4.0f,
						badgeW,
						6.0f);

					const float textTopY = stackBtns ? (screenStart.y + 10.0f) : (screenStart.y + (rowH - textBlockH) * 0.5f);
					DrawLabel(ImVec2(screenStart.x + textXOff, textTopY), ImVec4(0.96f, 0.94f, 0.98f, 1.0f), line1.c_str());
					DrawLabel(ImVec2(screenStart.x + textXOff, textTopY + l1H + 4.0f), e.isConflict ? warnCol : mutedText, line2.c_str());

					if (stackBtns) {
						smf::SetCursorPos(ImVec2(localStart.x + rowW - btnGroupW - 10.0f, localStart.y + rowH - btnH - 8.0f));
					} else {
						smf::SetCursorPos(ImVec2(localStart.x + rowW - btnGroupW - 10.0f, localStart.y + (rowH - btnH) * 0.5f));
					}

					if (smf::Button(openId)) {
						if (e.modIndex < g_mods.size()) {
							jumpModId = g_mods[e.modIndex].id;
							jumpKey = e.key;
						}
					}
					smf::SameLine(0.0f, 6.0f);
					smf::PushID(openId);
					if (smf::Button(capLbl)) {
						g_requestCapture = true;
						g_capture = e;
					}
					smf::PopID();

					smf::SetCursorPos(ImVec2(localStart.x, localStart.y + rowH + 4.0f));
				}

				if (shown == 0) {
					smf::Spacing();
					if (g_hotkeyFilter == 0) {
						TextColoredWrapped(okCol, "%s", LocalFormat("hotkeys.none_found"));
					} else {
						TextColoredWrapped(mutedText, "%s", LocalFormat("ui.no_hotkeys_match_this_filter"));
					}
				}

				if (!jumpModId.empty()) {
					JumpToModLocked(jumpModId, jumpKey);
				}
			}
			smf::EndChild();
		}

		bool FileExistsInData(const std::filesystem::path& a_relPath)
		{
			if (g_dataDir.empty()) {
				return false;
			}
			std::error_code ec;
			return std::filesystem::exists(g_dataDir / a_relPath, ec);
		}

		void DrawBridgeStatusRow(const char* a_name, const char* a_desc, bool a_present)
		{
			const ImVec4 col = a_present ? SeverityColor(DiagSeverity::Ok) : ImVec4(0.62f, 0.60f, 0.66f, 1.0f);
			const char* stLbl = a_present ? LocalFormat("ui.active_186") : LocalFormat("ui.missing");
			const ImVec2 stSz = MeasureSize(stLbl, true);
			const float lineH = std::max(18.0f, stSz.y);
			const float availW = std::max(220.0f, smf::GetContentRegionAvail().x);
			const float statusW = std::max(64.0f, stSz.x + 12.0f);
			const float nameX = 26.0f + statusW;
			const float nameW = std::min(200.0f, std::max(120.0f, availW * 0.30f));
			const float descX = nameX + nameW + 10.0f;
			const bool stackDesc = (availW - descX) < 160.0f;

			const ImVec2 hScreen = smf::GetCursorScreenPos();
			DrawVectorIcon(
				smf::GetWindowDrawList(),
				IconId::Shield,
				ImVec2(hScreen.x + 10.0f, hScreen.y + lineH * 0.5f),
				14.0f,
				smf::ColorU32(col),
				1.3f);
			DrawLabel(ImVec2(hScreen.x + 26.0f, hScreen.y), col, stLbl);
			DrawLabel(ImVec2(hScreen.x + nameX, hScreen.y), ImVec4(0.94f, 0.92f, 0.96f, 1.0f),
				FitTextToWidth(a_name, stackDesc ? std::max(80.0f, availW - nameX - 4.0f) : nameW).c_str());

			const float descMaxW = stackDesc ? std::max(80.0f, availW - 26.0f) : std::max(80.0f, availW - descX - 4.0f);
			const auto descLines = WrapTextLines(a_desc ? a_desc : "", descMaxW);
			float y = stackDesc ? (lineH + 2.0f) : 0.0f;
			const float x = stackDesc ? 26.0f : descX;
			for (const auto& ln : descLines) {
				DrawLabel(ImVec2(hScreen.x + x, hScreen.y + y), ImVec4(0.68f, 0.77f, 0.84f, 1.0f), ln.c_str());
				y += lineH + 1.0f;
			}
			const float totalH = std::max(lineH + 6.0f, y + 5.0f);
			smf::Dummy(ImVec2(0.0f, totalH));
		}

		std::size_t ApplyPresetSettingLocked(
			std::string_view a_fileMatchLower,
			std::string_view a_keyMatchLower,
			bool a_isBool,
			bool a_boolVal,
			bool a_isInt,
			int a_intVal,
			float a_floatVal)
		{
			std::size_t changed = 0;
			for (auto& m : g_mods) {
				const std::string fname = ToLowerAscii(DisplayPath(m.configPath.filename()));
				const std::string disp = ToLowerAscii(m.displayName);
				if (fname.find(a_fileMatchLower) == std::string::npos &&
				    disp.find(a_fileMatchLower) == std::string::npos) {
					continue;
				}
				for (auto& s : m.sections) {
					for (auto& it : s.items) {
						const std::string k = ToLowerAscii(it.iniKey.empty() ? it.key : it.iniKey);
						if (k != a_keyMatchLower) {
							continue;
						}
						if (a_isBool && it.type == SettingType::Bool && it.boolVal != a_boolVal) {
							it.boolVal = a_boolVal;
							it.dirty = true;
							m.dirty = true;
							++changed;
						} else if (a_isInt && it.type == SettingType::Int && it.intVal != a_intVal) {
							it.intVal = a_intVal;
							it.dirty = true;
							m.dirty = true;
							++changed;
						} else if (!a_isBool && !a_isInt && it.type == SettingType::Float && std::fabs(it.floatVal - a_floatVal) > 1e-4f) {
							it.floatVal = a_floatVal;
							it.dirty = true;
							m.dirty = true;
							++changed;
						}
					}
				}
			}
			return changed;
		}

		std::size_t ApplyNamedPackPresetLocked(int a_preset)
		{
			std::size_t n = 0;
			if (a_preset == 0) {
				n += ApplyPresetSettingLocked("cbpcsystem.ini", "actordistance", false, false, true, 1536, 0.0f);
				n += ApplyPresetSettingLocked("cbpcsystem.ini", "actorbouncedistance", false, false, true, 4096, 0.0f);
				n += ApplyPresetSettingLocked("cbpcsystem.ini", "actorangle", false, false, true, 360, 0.0f);
				n += ApplyPresetSettingLocked("fsmp", "maximumactiveskeletons", false, false, true, 24, 0.0f);
				n += ApplyPresetSettingLocked("fsmp", "budgetms", false, false, false, 0, 8.0f);
				n += ApplyPresetSettingLocked("fsmp", "numiterations", false, false, true, 24, 0.0f);
				n += ApplyPresetSettingLocked("fsmp", "disable1stpersonviewphysics", true, false, false, 0, 0.0f);
				n += ApplyPresetSettingLocked("multithreadedphysicsng.ini", "workers", false, false, true, 4, 0.0f);
				n += ApplyPresetSettingLocked("skyrimnanite.ini", "geometrypoolmb", false, false, true, 512, 0.0f);
				n += ApplyPresetSettingLocked("skyrimnanite.ini", "streambudgetmbperframe", false, false, true, 12, 0.0f);
				n += ApplyPresetSettingLocked("hardwaretexturestreaming.ini", "workerthreads", false, false, true, 4, 0.0f);
				n += ApplyPresetSettingLocked("crowdengine.ini", "irenderjobthreads", false, false, true, 4, 0.0f);
				n += ApplyPresetSettingLocked("smoothterrain.ini", "isubdivisions", false, false, true, 3, 0.0f);
			} else if (a_preset == 1) {
				n += ApplyPresetSettingLocked("cbpcsystem.ini", "actordistance", false, false, true, 768, 0.0f);
				n += ApplyPresetSettingLocked("cbpcsystem.ini", "actorbouncedistance", false, false, true, 2048, 0.0f);
				n += ApplyPresetSettingLocked("fsmp", "maximumactiveskeletons", false, false, true, 10, 0.0f);
				n += ApplyPresetSettingLocked("fsmp", "budgetms", false, false, false, 0, 4.0f);
				n += ApplyPresetSettingLocked("fsmp", "numiterations", false, false, true, 12, 0.0f);
				n += ApplyPresetSettingLocked("skyrimpaththrottle.ini", "ffpsthreshold", false, false, false, 0, 58.0f);
				n += ApplyPresetSettingLocked("skyrimpaththrottle.ini", "ffpsrecovery", false, false, false, 0, 60.0f);
				n += ApplyPresetSettingLocked("smoothterrain.ini", "isubdivisions", false, false, true, 2, 0.0f);
			} else if (a_preset == 2) {
				n += ApplyPresetSettingLocked("fsmp", "disable1stpersonviewphysics", true, false, false, 0, 0.0f);
				n += ApplyPresetSettingLocked("fsmp", "maximumactiveskeletons", false, false, true, 18, 0.0f);
				n += ApplyPresetSettingLocked("dinosoapeffect.ini", "maxcharacters", false, false, true, 8, 0.0f);
				n += ApplyPresetSettingLocked("dinosoapeffect.ini", "maxbodylumps", false, false, true, 320, 0.0f);
				n += ApplyPresetSettingLocked("dynamicbloodpoolframework.ini", "imaxbloodpools", false, false, true, 64, 0.0f);
				n += ApplyPresetSettingLocked("coreimpactframework.ini", "ispawnmult", false, false, true, 2, 0.0f);
				n += ApplyPresetSettingLocked("osnautotalk", "enabled", true, true, false, 0, 0.0f);
				n += ApplyPresetSettingLocked("osnat", "enabled", true, true, false, 0, 0.0f);
			} else if (a_preset == 3) {
				static constexpr std::array<const char*, 22> kNoisyPopupKeys = {
					"bshowdebugnotifications", "bshownotifications", "bshownotification",
					"bdebuglog", "bverboselogging", "bverboselog", "bdebug", "bdebuglogging",
					"bdebugmessages", "bdebugmode", "benabledebug", "benabledebuglog",
					"benabledebuglogging", "bshowdebug", "bshowdebuginfo", "bshowdebugoverlay",
					"bdisplaynotifications", "verbose", "verboselogging", "debuglog",
					"debuglogging", "shownotifications"
				};
				for (auto& m : g_mods) {
					const std::string pLower = ToLowerAscii(DisplayPath(m.configPath));
					if (pLower.find("unifieduihub") != std::string::npos) {
						continue;
					}
					for (auto& s : m.sections) {
						for (auto& it : s.items) {
							if (it.type != SettingType::Bool || !it.boolVal) {
								continue;
							}
							const std::string k = ToLowerAscii(it.iniKey.empty() ? it.key : it.iniKey);
							for (const char* noisy : kNoisyPopupKeys) {
								if (k == noisy) {
									it.boolVal = false;
									it.dirty = true;
									m.dirty = true;
									++n;
									break;
								}
							}
						}
					}
				}
			}
			if (n > 0) {
				for (auto& mod : g_mods) if (mod.dirty) RecomputeModDirty(mod);
			}
			return n;
		}

		void DrawQuickActionsPageLocked()
		{
			if (smf::Button(Tr("quick.open_time_machine"))) g_activePage = NavPage::History;
			const ImVec4 acc = AccentColorVec(1.0f);
			const ImVec4 mutedText(0.68f, 0.77f, 0.84f, 1.0f);
			const ImVec4 okCol = SeverityColor(DiagSeverity::Ok);
			const ImVec4 errCol = SeverityColor(DiagSeverity::Critical);
			const std::size_t dirtyCount = CountDirtyModsLocked();

			smf::TextColored(acc, LocalFormat("nav.quick_actions"));
			TextColoredWrapped(mutedText, "%s", LocalFormat("ui.manage_changes_and_profiles"));
			smf::Separator();
			smf::Spacing();

			smf::SeparatorText(LocalFormat("ui.batch_actions"));
			{
				WrapRow batchRow(8.0f);
				char saveAllBuf[96]{};
				std::snprintf(saveAllBuf, sizeof(saveAllBuf), LocalFormat("ui.save_all_changes", "%zu"), dirtyCount);
				batchRow.Next(CalcButtonWidth(saveAllBuf));
				DrawAccentButtonColor(dirtyCount > 0);
				if (smf::Button(saveAllBuf)) {
					SaveAllDirtyModsLocked(g_quickStatusText, g_quickStatusIsError, g_quickStatusIsSuccess);
				}
				PopAccentButtonColor(dirtyCount > 0);

				const char* discAllLbl = LocalFormat("ui.discard_all_changes");
				batchRow.Next(CalcButtonWidth(discAllLbl));
				if (smf::Button(discAllLbl)) {
					DiscardAllDirtyModsLocked(g_quickStatusText);
					g_quickStatusIsError = false;
					g_quickStatusIsSuccess = false;
				}
				const char* rescanAllLbl = LocalFormat("quick.rescan_all");
				batchRow.Next(CalcButtonWidth(rescanAllLbl));
				if (smf::Button(rescanAllLbl) && RequireClean()) {
					RescanModsLocked();
					g_quickStatusText = LocalFormat("ui.scan_complete");
					g_quickStatusIsError = false;
					g_quickStatusIsSuccess = true;
				}
			}

			smf::Spacing();
			smf::SeparatorText(Tr("autoconfig.title"));
			TextColoredWrapped(mutedText, "%s", Tr("autoconfig.desc"));
			{
				const std::filesystem::path appliedPath =
					g_dataDir / L"SKSE" / L"Plugins" / L"AetheriumHub" / L"applied_presets.json";
				const auto presets = DiscoverAuthorPresets(g_dataDir, g_mods, appliedPath);
				std::size_t met = 0;
				for (const auto& p : presets) {
					if (p.conditionsMet) ++met;
				}
				char pbuf[160]{};
				std::snprintf(pbuf, sizeof(pbuf), Tr("autoconfig.presets_detected"), presets.size(), met);
				TextColoredWrapped(acc, "%s", pbuf);
			}
			{
				WrapRow acOptRow(12.0f);
				const char* optPresetsLbl = Tr("autoconfig.opt_presets");
				const char* optDebugLbl = Tr("autoconfig.opt_debug");
				const char* optHotkeysLbl = Tr("autoconfig.opt_hotkeys");
				const char* optMcmLbl = Tr("autoconfig.opt_mcm_defaults");
				acOptRow.Next(CalcCheckboxWidth(optPresetsLbl));
				smf::Checkbox(optPresetsLbl, &g_autoConfigOpts.applyAuthorPresets);
				acOptRow.Next(CalcCheckboxWidth(optDebugLbl));
				smf::Checkbox(optDebugLbl, &g_autoConfigOpts.silenceDebugLogs);
				acOptRow.Next(CalcCheckboxWidth(optHotkeysLbl));
				smf::Checkbox(optHotkeysLbl, &g_autoConfigOpts.resolveHotkeyConflicts);
				acOptRow.Next(CalcCheckboxWidth(optMcmLbl));
				smf::Checkbox(optMcmLbl, &g_autoConfigOpts.enableMcmDefaults);
			}
			DrawAccentButtonColor(true);
			if (smf::Button(Tr("autoconfig.preview_btn"))) {
				g_requestAutoConfig = true;
			}
			PopAccentButtonColor(true);

			smf::Spacing();
			smf::SeparatorText(Tr("mcmrec.title"));
			{
				const auto recs = DiscoverMcmRecordings(g_dataDir);
				if (recs.empty()) {
					TextColoredWrapped(mutedText, "%s", Tr("mcmrec.none"));
				} else {
					for (std::size_t ri = 0; ri < recs.size(); ++ri) {
						const auto& rec = recs[ri];
						smf::PushID(rec.name.c_str());
						WrapRow recRow(10.0f);
						char rbuf[192]{};
						std::snprintf(rbuf, sizeof(rbuf), "%s (%s)", rec.name.c_str(), rec.version.empty() ? "1.0" : rec.version.c_str());
						recRow.Next(MeasureLabel(rbuf));
						smf::TextColored(acc, "%s", rbuf);
						char sbuf[96]{};
						std::snprintf(sbuf, sizeof(sbuf), Tr("mcmrec.steps"), rec.stepCount);
						recRow.Next(MeasureLabel(sbuf));
						smf::TextColored(mutedText, "%s", sbuf);
						bool autorun = rec.autorun;
						const char* autoLbl = Tr("mcmrec.autorun");
						recRow.Next(CalcCheckboxWidth(autoLbl));
						if (smf::Checkbox(autoLbl, &autorun)) {
							std::string recErr;
							if (SetMcmRecordingAutorun(rec.metaPath, autorun, recErr)) {
								g_quickStatusText = Tr("mcmrec.saved");
								g_quickStatusIsError = false;
								g_quickStatusIsSuccess = true;
							} else {
								g_quickStatusText = recErr.empty() ? Tr("mcmrec.err") : recErr;
								g_quickStatusIsError = true;
								g_quickStatusIsSuccess = false;
							}
						}
						smf::PopID();
					}
				}
			}

			smf::Spacing();
			smf::SeparatorText(Tr("overlap.title"));
			{
				if (g_cachedOverlapsGen != g_scanGen) {
					g_cachedOverlaps = DetectSystemOverlaps(g_dataDir, g_mods);
					g_cachedOverlapsGen = g_scanGen;
				}
				const auto& overlaps = g_cachedOverlaps;
				if (overlaps.empty()) {
					TextColoredWrapped(okCol, "%s", Tr("overlap.none"));
				} else {
					std::size_t harmCount = 0;
					for (const auto& ov : overlaps) {
						if (ov.harmonized) ++harmCount;
					}
					char obuf[192]{};
					std::snprintf(obuf, sizeof(obuf), Tr("overlap.summary"), overlaps.size(), harmCount, overlaps.size() - harmCount);
					TextColoredWrapped(acc, "%s", obuf);
					const char* fixLbl = Tr("autopilot.fix_now");
					const float fixW = CalcButtonWidth(fixLbl);
					const float fixH = std::max(26.0f, MeasureSize(fixLbl, true).y + 8.0f);
					for (std::size_t oi = 0; oi < overlaps.size(); ++oi) {
						const auto& ov = overlaps[oi];
						const ImVec4 col = ov.harmonized ? okCol : SeverityColor(DiagSeverity::Warning);
						const std::string lineText = std::string("[") + Tr(ov.harmonized ? "overlap.harmonized" : "overlap.needs_tuning") + "] " + ov.category;
						const float availRowW = std::max(180.0f, smf::GetContentRegionAvail().x);
						if (ov.harmonized) {
							TextColoredWrapped(col, "%s", lineText.c_str());
						} else {
							const bool sideBySide = availRowW >= (fixW + 180.0f);
							const float textMaxW = sideBySide ? std::max(100.0f, availRowW - fixW - 14.0f) : availRowW;
							const auto lines = WrapTextLines(lineText, textMaxW);
							const float lineH = std::max(18.0f, MeasureSize("Ay", true).y + 2.0f);
							const float textBlockH = static_cast<float>(std::max<std::size_t>(1, lines.size())) * lineH;
							const ImVec2 lStart = smf::GetCursorPos();
							const ImVec2 sStart = smf::GetCursorScreenPos();
							float ly = 0.0f;
							for (const auto& ln : lines) {
								DrawLabel(ImVec2(sStart.x, sStart.y + ly), col, ln.c_str());
								ly += lineH;
							}
							if (sideBySide) {
								smf::SetCursorPos(ImVec2(lStart.x + availRowW - fixW, lStart.y + (textBlockH > fixH ? (textBlockH - fixH) * 0.5f : 0.0f)));
							} else {
								smf::SetCursorPos(ImVec2(lStart.x, lStart.y + textBlockH + 2.0f));
							}
							smf::PushID(ov.category.c_str());
							if (smf::Button(fixLbl, ImVec2(fixW, fixH)) && RequireClean()) {
								ExecuteAutopilotLocked(g_quickStatusText, g_quickStatusIsError, g_quickStatusIsSuccess);
							}
							smf::PopID();
							const float rowH = sideBySide ? std::max(textBlockH, fixH) + 6.0f : textBlockH + fixH + 8.0f;
							smf::SetCursorPos(ImVec2(lStart.x, lStart.y + rowH));
						}
					}
				}
			}

			smf::Spacing();
			smf::SeparatorText(LocalFormat("ui.hardware_and_gameplay_presets"));
			{
				WrapRow presetRow(8.0f);
				const char* p0 = "Ultra 4K + Max Physics (9950X3D)";
				const char* p1 = "60+ FPS Smooth Combat";
				const char* p2 = LocalFormat("ui.ai_social");
				const char* p3 = LocalFormat("ui.minimal_hud");
				presetRow.Next(CalcButtonWidth(p0));
				if (smf::Button(p0)) {
					const std::size_t cnt = ApplyNamedPackPresetLocked(0);
					if (cnt > 0) {
						InvalidateDirtyMetricsLocked();
					}
					char msg[160]{};
					std::snprintf(msg, sizeof(msg), LocalFormat("ui.ultra_4k_settings_changed_save_to_apply", "%zu"), cnt);
					g_quickStatusText = msg;
					g_quickStatusIsError = false;
					g_quickStatusIsSuccess = true;
				}
				presetRow.Next(CalcButtonWidth(p1));
				if (smf::Button(p1)) {
					const std::size_t cnt = ApplyNamedPackPresetLocked(1);
					if (cnt > 0) {
						InvalidateDirtyMetricsLocked();
					}
					char msg[160]{};
					std::snprintf(msg, sizeof(msg), LocalFormat("ui.smooth_combat_settings_changed_save_to_apply", "%zu"), cnt);
					g_quickStatusText = msg;
					g_quickStatusIsError = false;
					g_quickStatusIsSuccess = true;
				}
				presetRow.Next(CalcButtonWidth(p2));
				if (smf::Button(p2)) {
					const std::size_t cnt = ApplyNamedPackPresetLocked(2);
					if (cnt > 0) {
						InvalidateDirtyMetricsLocked();
					}
					char msg[160]{};
					std::snprintf(msg, sizeof(msg), LocalFormat("ui.ai_social_settings_changed_save_to_apply", "%zu"), cnt);
					g_quickStatusText = msg;
					g_quickStatusIsError = false;
					g_quickStatusIsSuccess = true;
				}
				presetRow.Next(CalcButtonWidth(p3));
				if (smf::Button(p3)) {
					const std::size_t cnt = ApplyNamedPackPresetLocked(3);
					if (cnt > 0) {
						InvalidateDirtyMetricsLocked();
					}
					char msg[192]{};
					std::snprintf(msg, sizeof(msg), LocalFormat("ui.minimal_hud_flags_changed_save_to_apply", "%zu"), cnt);
					g_quickStatusText = msg;
					g_quickStatusIsError = false;
					g_quickStatusIsSuccess = true;
				}
			}

			smf::Spacing();
			smf::SeparatorText(LocalFormat("ui.profiles"));
			const std::filesystem::path profilePath = GetDefaultProfilePathLocked();
			TextColoredWrapped(mutedText, LocalFormat("ui.profile_path", "%s"), profilePath.empty() ? LocalFormat("ui.data_path_unavailable") : DisplayPath(profilePath).c_str());

			std::error_code ec;
			if (!profilePath.empty() && std::filesystem::exists(profilePath, ec)) {
				const auto sz = std::filesystem::file_size(profilePath, ec);
				TextColoredWrapped(okCol, LocalFormat("ui.existing_profile_kb", "%.1f"), static_cast<double>(sz) / 1024.0);
			} else {
				TextColoredWrapped(mutedText, "%s", LocalFormat("ui.no_saved_profile"));
			}
			smf::Spacing();

			{
				WrapRow profRow(8.0f);
				const char* expProfLbl = Tr("quick.export_profile");
				const char* impProfLbl = Tr("quick.import_profile");
				const char* impSaveLbl = Tr("ui.import_and_save");
				profRow.Next(CalcButtonWidth(expProfLbl));
				if (smf::Button(expProfLbl)) ProfileAction(false);
				profRow.Next(CalcButtonWidth(impProfLbl));
				if (smf::Button(impProfLbl)) ProfileAction(true);
				profRow.Next(CalcButtonWidth(impSaveLbl));
				if (smf::Button(impSaveLbl)) ProfileAction(true, true);
			}

			if (!g_quickStatusText.empty()) {
				smf::Spacing();
				const ImVec4 col = g_quickStatusIsError ? errCol : (g_quickStatusIsSuccess ? okCol : mutedText);
				TextColoredWrapped(col, "%s", g_quickStatusText.c_str());
			}

			smf::Spacing();
			smf::SeparatorText(LocalFormat("ui.framework_status"));
			if (g_cachedBridgeGen != g_scanGen) {
				g_cachedBridgePresent = {
					FileExistsInData(L"SKSE/Plugins/SkyrimNet.dll"),
					FileExistsInData(L"TT_OStimNet.esp"),
					FileExistsInData(L"OSNAutoTalk.esp"),
					false,
					FileExistsInData(L"SKSE/Plugins/MCMHelper.dll"),
					FileExistsInData(L"SkyUI_SE.esp"),
					FileExistsInData(L"SKSE/Plugins/OStim.dll"),
					FileExistsInData(L"SexLab.esm"),
					FileExistsInData(L"SKSE/Plugins/PapyrusUtil.dll"),
					FileExistsInData(L"SKSE/Plugins/JContainers64.dll")
				};
				g_cachedBridgeGen = g_scanGen;
			}

			TextColoredWrapped(mutedText, LocalFormat("ui.mcm_helper_ini_json_toml_yaml_classic_mcm_so", "%zu%zu%zu%zu%zu%zu"),
				g_cachedSourceMcm, g_cachedSourceIni, g_cachedSourceJsonToml, g_cachedSourceYaml, g_cachedSourceClassic, g_cachedOStimDomainCount);
			smf::Spacing();
			DrawBridgeStatusRow("SkyrimNet.dll", "AI-NPC Engine (TTS/STT/Memory)", g_cachedBridgePresent[0]);
			DrawBridgeStatusRow("TT_OStimNet.esp", LocalFormat("ui.skyrimnet_ai_bridge"), g_cachedBridgePresent[1]);
			DrawBridgeStatusRow("OSNAutoTalk.esp", LocalFormat("ui.automatic_ai_dialogue"), g_cachedBridgePresent[2]);
			smf::Spacing();

			DrawBridgeStatusRow("SKSEMenuFramework", "Native ImGui Host-Bridge (v3.8+)", smf::IsReady());
			DrawBridgeStatusRow("MCMHelper.dll", LocalFormat("ui.json_configuration"), g_cachedBridgePresent[4]);
			DrawBridgeStatusRow("SkyUI_SE.esp", LocalFormat("ui.classic_mcm_host_in_the_pause_menu"), g_cachedBridgePresent[5]);
			DrawBridgeStatusRow("OStim.dll", "OStim Standalone Framework & Addons", g_cachedBridgePresent[6]);
			DrawBridgeStatusRow("SexLab.esm", LocalFormat("ui.framework_integration"), g_cachedBridgePresent[7]);
			DrawBridgeStatusRow("PapyrusUtil.dll", "JSON/Papyrus Persistence Bridge", g_cachedBridgePresent[8]);
			DrawBridgeStatusRow("JContainers64.dll", LocalFormat("ui.mcm_data_storage"), g_cachedBridgePresent[9]);

			smf::Spacing();
			smf::TextWrapped(
				LocalFormat("ui.external_files_are_saved_directly_use_skyui_")
				
				);
		}

		void DrawDiagnosticsPageLocked()
		{
			if (!g_diagLoaded) {
				RefreshDiagnosticsLocked();
			}

			const ImVec4 acc = AccentColorVec(1.0f);
			const ImVec4 mutedText(0.68f, 0.77f, 0.84f, 1.0f);
			const ImVec4 okCol = SeverityColor(DiagSeverity::Ok);
			const ImVec4 warnCol = SeverityColor(DiagSeverity::Warning);
			const ImVec4 critCol = SeverityColor(DiagSeverity::Critical);

			std::size_t okCount = 0, warnCount = 0, critCount = 0;
			CountDiagnosticsLocked(okCount, warnCount, critCount);
			const std::size_t total = g_diagItems.size();
			const float healthFrac = (total > 0) ? static_cast<float>(okCount) / static_cast<float>(total) : 1.0f;

			{
				const char* dTitle = LocalFormat("diag.title");
				char dSub[128]{};
				std::snprintf(dSub, sizeof(dSub), LocalFormat("ui.checks_in_skyrim_data", "%zu"), total);
				WrapRow hdrRow(8.0f);
				hdrRow.Next(MeasureLabel(dTitle));
				smf::TextColored(acc, "%s", dTitle);
				hdrRow.Next(MeasureLabel(dSub));
				TextColoredWrapped(mutedText, "%s", dSub);
			}
			smf::Spacing();

			{
				char okTxt[32]{}, warnTxt[32]{}, critTxt[32]{};
				std::snprintf(okTxt, sizeof(okTxt), LocalFormat("ui.ok", "%zu"), okCount);
				std::snprintf(warnTxt, sizeof(warnTxt), LocalFormat("ui.warn_309", "%zu"), warnCount);
				std::snprintf(critTxt, sizeof(critTxt), LocalFormat("ui.crit_310", "%zu"), critCount);

				WrapRow sumRow(12.0f);
				const char* runLbl = LocalFormat("diag.run");
				sumRow.Next(CalcButtonWidth(runLbl));
				if (smf::Button(runLbl)) {
					RefreshDiagnosticsLocked();
					CountDiagnosticsLocked(okCount, warnCount, critCount);
				}

				auto drawShieldCount = [&](const char* txt, const ImVec4& col) {
					const ImVec2 ts = MeasureSize(txt, true);
					const float itemW = 24.0f + ts.x + 8.0f;
					const float itemH = std::max(24.0f, ts.y + 6.0f);
					sumRow.Next(itemW);
					const ImVec2 p = smf::GetCursorScreenPos();
					smf::Dummy(ImVec2(itemW, itemH));
					ImDrawList* dl = smf::GetWindowDrawList();
					DrawVectorIcon(dl, IconId::Shield, ImVec2(p.x + 9.0f, p.y + itemH * 0.5f), 15.0f, smf::ColorU32(col), 1.3f);
					DrawLabel(ImVec2(p.x + 22.0f, p.y + (itemH - ts.y) * 0.5f), col, txt);
				};
				drawShieldCount(okTxt, okCol);
				drawShieldCount(warnTxt, warnCol);
				drawShieldCount(critTxt, critCol);
			}

			smf::Spacing();
			{
				const ImVec4 healthCol = (critCount > 0) ? critCol : ((warnCount > 0) ? warnCol : okCol);
				char overlayBuf[96]{};
				std::snprintf(overlayBuf, sizeof(overlayBuf), LocalFormat("ui.health_ok", "%.0f%%%zu%zu"), static_cast<double>(healthFrac * 100.0f), okCount, total);
				TextColoredWrapped(healthCol, "%s", overlayBuf);
				const float barW = std::max(120.0f, smf::GetContentRegionAvail().x);
				const float barH = 14.0f;
				const ImVec2 bMin = smf::GetCursorScreenPos();
				const ImVec2 bMax(bMin.x + barW, bMin.y + barH);
				ImDrawList* bdl = smf::GetWindowDrawList();
				smf::DrawListAddRectFilled(bdl, bMin, bMax, smf::ColorU32(0.10f, 0.13f, 0.18f, 0.90f), 7.0f);
				const float fillW = std::clamp(healthFrac, 0.0f, 1.0f) * barW;
				if (fillW > 2.0f) {
					smf::DrawListAddRectFilled(bdl, bMin, ImVec2(bMin.x + fillW, bMax.y), smf::ColorU32(healthCol), 7.0f);
				}
				smf::DrawListAddRect(bdl, bMin, bMax, smf::ColorU32(healthCol.x, healthCol.y, healthCol.z, 0.45f), 7.0f, ImDrawFlags_None, 1.0f);
				smf::Dummy(ImVec2(barW, barH + 2.0f));
			}

			smf::Spacing();
			smf::Separator();

			const bool diagOpen = smf::BeginChild("##diag_cards_list", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Border);
			if (diagOpen) {
				if (g_diagItems.empty()) {
					TextColoredWrapped(mutedText, "%s", LocalFormat("ui.no_diagnostic_results"));
				} else {
					for (std::size_t i = 0; i < g_diagItems.size(); ++i) {
						const DiagnosticItem& d = g_diagItems[i];
						const ImVec4 sevCol = SeverityColor(d.severity);
						const char* sLbl = SeverityLabel(d.severity);
						const ImVec2 sTs = MeasureSize(sLbl, true);
						const float pillW = std::max(54.0f, sTs.x + 20.0f);
						const float rowW = std::max(260.0f, smf::GetContentRegionAvail().x);
						const float textMaxW = std::max(90.0f, rowW - 52.0f - pillW - 24.0f);

						const auto titleLines = WrapTextLines(d.title, textMaxW);
						const auto detailLines = WrapTextLines(d.detail, textMaxW);
						const float lineH = std::max(18.0f, MeasureSize("Ay", true).y + 2.0f);
						const float titleH = static_cast<float>(std::max<std::size_t>(1, titleLines.size())) * lineH;
						const float detailH = static_cast<float>(detailLines.size()) * lineH;
						const float rowH = std::max(66.0f, 12.0f + titleH + (detailLines.empty() ? 0.0f : (4.0f + detailH)) + 12.0f);

						const ImVec2 screenStart = smf::GetCursorScreenPos();
						char dummyId[32]{};
						std::snprintf(dummyId, sizeof(dummyId), "##diag_row_%zu", i);
						smf::InvisibleButton(dummyId, ImVec2(rowW, rowH));
						const bool hovered = smf::IsItemHovered();

						ImDrawList* rdl = smf::GetWindowDrawList();
						const ImVec2 pMax(screenStart.x + rowW, screenStart.y + rowH);
						const ImU32 bg = hovered
							? smf::ColorU32(sevCol.x * 0.16f + 0.12f, sevCol.y * 0.16f + 0.10f, sevCol.z * 0.16f + 0.14f, 0.90f)
							: smf::ColorU32(0.075f, 0.092f, 0.125f, 0.72f);
						const ImU32 border = smf::ColorU32(sevCol.x, sevCol.y, sevCol.z, hovered ? 0.65f : 0.30f);

						smf::DrawListAddRectFilled(rdl, screenStart, pMax, bg, 8.0f);
						smf::DrawListAddRect(rdl, screenStart, pMax, border, 8.0f, ImDrawFlags_None, 1.0f);
						smf::DrawListAddRectFilled(
							rdl,
							ImVec2(screenStart.x, screenStart.y + 8.0f),
							ImVec2(screenStart.x + 3.5f, screenStart.y + rowH - 8.0f),
							smf::ColorU32(sevCol),
							2.0f);

						DrawIconBadge(
							rdl,
							IconId::Shield,
							ImVec2(screenStart.x + 12.0f, screenStart.y + (rowH - 30.0f) * 0.5f),
							30.0f,
							smf::ColorU32(sevCol.x, sevCol.y, sevCol.z, 0.18f),
							smf::ColorU32(sevCol.x, sevCol.y, sevCol.z, 0.52f),
							smf::ColorU32(sevCol),
							7.0f,
							0.60f,
							1.4f);

						float ty = screenStart.y + (rowH - (titleH + (detailLines.empty() ? 0.0f : (4.0f + detailH)))) * 0.5f;
						for (const auto& ln : titleLines) {
							DrawLabel(ImVec2(screenStart.x + 52.0f, ty), ImVec4(0.96f, 0.94f, 0.98f, 1.0f), ln.c_str());
							ty += lineH;
						}
						if (!detailLines.empty()) {
							ty += 4.0f;
							for (const auto& ln : detailLines) {
								DrawLabel(ImVec2(screenStart.x + 52.0f, ty), mutedText, ln.c_str());
								ty += lineH;
							}
						}

						DrawCenteredPill(
							rdl,
							ImVec2(pMax.x - 10.0f, screenStart.y + rowH * 0.5f),
							true,
							screenStart.y + rowH * 0.5f,
							sLbl,
							sevCol,
							0.22f,
							0.72f,
							10.0f,
							4.0f,
							54.0f,
							10.0f);
					}
				}
			}
			smf::EndChild();
		}

		void DrawThemeSettingsBody()
		{
			ThemeConfig& cfg = GetThemeConfig();
			const ImVec4 accent = AccentColorVec(1.0f);
			const ImVec4 mutedText(0.68f, 0.77f, 0.84f, 1.0f);
			const ImVec4 successCol = SeverityColor(DiagSeverity::Ok);
			const ImVec4 errorCol = SeverityColor(DiagSeverity::Critical);

			smf::TextColored(accent, LocalFormat("nav.theme_hook"));
			TextColoredWrapped(mutedText, "%s", LocalFormat("ui.customize_aetherium_hub_and_skse_menu_framew"));
			smf::Separator();
			smf::Spacing();

			DrawLanguage();
			bool changed = false;
			{
				const std::string densItems =
					std::string(Tr("theme.density.compact")) + '\0' +
					Tr("theme.density.balanced") + '\0' +
					Tr("theme.density.spacious") + '\0';
				int dIdx = std::clamp(cfg.uiDensity, 0, 2);
				if (smf::Combo(Tr("theme.density"), &dIdx, densItems.c_str())) {
					cfg.uiDensity = dIdx;
					changed = true;
				}
			}

			smf::SeparatorText(LocalFormat("ui.presets"));
			static constexpr std::array<ImVec4, kThemePresetCount> kSwatches = {
				ImVec4(0.88f, 0.52f, 0.58f, 1.0f),
				ImVec4(0.18f, 0.78f, 0.88f, 1.0f),
				ImVec4(0.48f, 0.72f, 0.94f, 1.0f),
				ImVec4(0.26f, 0.59f, 0.98f, 1.0f),
				ImVec4(.831f,.635f,.298f,1)
			};
			{
				WrapRow presetRow(8.0f);
				for (int i = 0; i < kThemePresetCount; ++i) {
					const bool active = (cfg.presetIndex == i);
					char pid[32]{};
					std::snprintf(pid, sizeof(pid), "##preset_%d", i);
					const auto presetKey = "theme.preset." + std::to_string(i);
					const char* pLbl = Tr(presetKey.c_str());
					presetRow.Next(CalcIconPillWidth(pLbl));
					if (DrawIconPillButton(pid, pLbl, IconId::Palette, kSwatches[static_cast<std::size_t>(i)], active)) {
						ApplyPresetDefaults(cfg, i);
						changed = true;
					}
				}
			}

			smf::Spacing();
			smf::SeparatorText(LocalFormat("ui.global_theme"));

			if (smf::Checkbox(LocalFormat("theme.apply_globally"), &cfg.applyGlobally)) {
				if (cfg.applyGlobally) {
					ApplyAfterglowStyle(cfg);
				} else {
					RestoreOriginalStyle();
				}
			}
			if (smf::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
				smf::SetTooltip(LocalFormat("ui.applies_the_selected_theme_to_all_skse_menu_"));
			}

			if (g_overlay) {
				bool open = g_overlay->IsOpen.load();
				if (smf::Checkbox(LocalFormat("ui.show_floating_overlay"), &open)) g_overlay->IsOpen = open;
			}

			smf::Spacing();
			smf::SeparatorText(LocalFormat("ui.fine_tuning"));

			if (smf::ColorEdit4(
					LocalFormat("theme.accent_color"),
					cfg.accentColor,
					ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_DisplayRGB)) {
				changed = true;
			}
			if (smf::SliderFloat(LocalFormat("theme.window_rounding"), &cfg.windowRounding, 0.0f, 24.0f, "%.1f px")) {
				changed = true;
			}
			if (smf::SliderFloat(LocalFormat("theme.frame_rounding"), &cfg.frameRounding, 0.0f, 16.0f, "%.1f px")) {
				changed = true;
			}
			if (smf::SliderFloat(LocalFormat("theme.window_alpha"), &cfg.windowAlpha, 0.35f, 1.00f, "%.2f")) {
				changed = true;
			}

			if (changed && cfg.applyGlobally) {
				ApplyAfterglowStyle(cfg);
			}

			smf::Spacing();
			smf::Separator();
			smf::Spacing();

			{
				WrapRow thBtnRow(8.0f);
				const char* saveLbl = LocalFormat("theme.save");
				const char* resetLbl = LocalFormat("theme.reset");
				thBtnRow.Next(CalcButtonWidth(saveLbl));
				DrawAccentButtonColor(true);
				if (smf::Button(saveLbl)) {
					cfg.language = CurrentLanguage();
					const std::filesystem::path& iniPath = GetThemeIniPath();
					if (iniPath.empty()) {
						g_themeStatusText = LocalFormat("ui.no_ini_path_configured");
						g_themeStatusIsError = true;
						g_themeStatusIsSuccess = false;
					} else if (SaveThemeConfig(iniPath, cfg)) {
						g_themeStatusText = LocalFormat("ui.saved") + DisplayPath(iniPath);
						g_themeStatusIsError = false;
						g_themeStatusIsSuccess = true;
					} else {
						g_themeStatusText = LocalFormat("ui.save_failed") + DisplayPath(iniPath);
						g_themeStatusIsError = true;
						g_themeStatusIsSuccess = false;
					}
				}
				PopAccentButtonColor(true);

				thBtnRow.Next(CalcButtonWidth(resetLbl));
				if (smf::Button(resetLbl)) {
					ApplyPresetDefaults(cfg, cfg.presetIndex);
					ApplyAfterglowStyleIfGlobal();
					g_themeStatusText = LocalFormat("ui.preset_reset_save_to_keep_the_changes");
					g_themeStatusIsError = false;
					g_themeStatusIsSuccess = false;
				}
			}

			if (!g_themeStatusText.empty()) {
				smf::Spacing();
				const ImVec4 col = g_themeStatusIsError ? errorCol : (g_themeStatusIsSuccess ? successCol : mutedText);
				TextColoredWrapped(col, "%s", g_themeStatusText.c_str());
			}

			smf::Spacing();
			if (!smf::CollapsingHeader(LocalFormat("ui.runtime"))) return;
			TextColoredWrapped(mutedText, "%s", LocalFormat("ui.aetherium_hub_v3_0_0_0x03000000"));
			TextColoredWrapped(mutedText, "SKSEMenuFramework Version: %.2f", smf::GetMenuFrameworkVersion());
			TextColoredWrapped(mutedText, "Theme INI: %s", DisplayPath(GetThemeIniPath()).c_str());
			TextColoredWrapped(mutedText, LocalFormat("ui.saved_favorites", "%zu"), cfg.favorites.size());
			{
				EnsureMetricsCacheLocked();
				TextColoredWrapped(mutedText, LocalFormat("ui.data_path", "%s"), DisplayPath(g_dataDir).c_str());
				TextColoredWrapped(mutedText, "plugins.txt: %s", DisplayPath(g_pluginsTxtPath).c_str());
				TextColoredWrapped(mutedText, LocalFormat("ui.loaded_mods_settings", "%zu%zu"), g_mods.size(), CountTotalSettingsLocked());
			}
		}

		void DrawAllInOneShell()
		{
			std::lock_guard<std::mutex> lock(g_uiMutex);
			if (!g_hasScanned) {
				RescanModsLocked();
			}
			EnsureMetricsCacheLocked();
			EnsureHotkeyIndexLocked();

			DrawHubHeader();
			const bool railOpen = smf::BeginChild("##uuih_nav_rail", ImVec2(smf::GetContentRegionAvail().x>950?232.f:184.f, 0.0f), ImGuiChildFlags_Border);
			if (railOpen) {
				DrawNavRailLocked();
			}
			smf::EndChild();

			smf::SameLine(0.0f, 10.0f);

			const bool contentOpen = smf::BeginChild("##uuih_main_content", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Border);
			if (contentOpen) {
				switch (g_activePage) {
				case NavPage::Dashboard:
					DrawDashboardPageLocked();
					break;
				case NavPage::ModHub:
					DrawModHubPageLocked();
					break;
				case NavPage::RaceMenu:
					DrawRaceMenuStudioPageLocked();
					break;
				case NavPage::GlobalSearch:
					DrawGlobalSearchPageLocked();
					break;
				case NavPage::Hotkeys:
					DrawHotkeysPageLocked();
					break;
				case NavPage::QuickActions:
					DrawQuickActionsPageLocked();
					break;
				case NavPage::Diagnostics:
					DrawDiagnosticsPageLocked();
					break;
				case NavPage::History:
					DrawHistory();
					break;
				case NavPage::ThemeHook:
					DrawThemeSettingsBody();
					break;
				}
			}
			smf::EndChild();
			DrawDialogs();
		}

		struct HubStyleScope
		{
			HubStyleScope()
			{
				ApplyAfterglowStyle(GetThemeConfig());
			}

			~HubStyleScope()
			{
				if (!GetThemeConfig().applyGlobally) RestoreOriginalStyle();
			}
		};

		void __stdcall RenderModConfigHubSection() noexcept try
		{
			if (!smf::CanRender()) return;
			HubStyleScope style;
			if (g_overlay && g_overlay->IsOpen.load()) {
				smf::Spacing();
				smf::TextColored(AccentColorVec(1.0f), "Aetherium Hub v3.7.3");
				smf::Spacing();
				if (smf::Button(LocalFormat("ui.close_overlay"))) {
					g_overlay->IsOpen = false;
				}
				return;
			}
			DrawAllInOneShell();
		} catch (...) {
			::OutputDebugStringA("AetheriumHub: hub rendering failed\n");
		}

		void __stdcall RenderThemeSettingsSection() noexcept try
		{
			if (!smf::CanRender()) return;
			std::lock_guard<std::mutex> lock(g_uiMutex);
			HubStyleScope style;
			DrawThemeSettingsBody();
		} catch (...) {
			::OutputDebugStringA("AetheriumHub: theme rendering failed\n");
		}

		void __stdcall RenderGlobalHookAndOverlay() noexcept try
		{
			if (!smf::CanRender()) return;
			HubStyleScope style;

			if (!g_overlay || !g_overlay->IsOpen.load()) {
				return;
			}

			if (ImGuiViewport* vp = smf::GetMainViewport()) {
				smf::SetNextWindowPos(
					ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f),
					ImGuiCond_FirstUseEver,
					ImVec2(0.5f, 0.5f));
			}
			smf::SetNextWindowSize(ImVec2(1380.0f, 820.0f), ImGuiCond_FirstUseEver);

			bool open = true;
			const bool visible = smf::Begin("Aetherium Hub v3.7.3", &open, ImGuiWindowFlags_NoCollapse);
			if (!open) g_overlay->IsOpen = false;
			try {
				if (visible) DrawAllInOneShell();
			} catch (...) {
				smf::End();
				throw;
			}
			smf::End();
		} catch (...) {
			::OutputDebugStringA("AetheriumHub: overlay rendering failed\n");
		}
	}

	void SetDialogLog(const std::filesystem::path& path) { dialogLog = path; }

	void SetScanPaths(
		const std::filesystem::path& a_dataDir,
		const std::filesystem::path& a_pluginsTxtPath)
	{
		std::lock_guard<std::mutex> lock(g_uiMutex);
		g_dataDir = a_dataDir;
		g_pluginsTxtPath = a_pluginsTxtPath;
	}

	std::size_t RescanMods()
	{
		std::lock_guard<std::mutex> lock(g_uiMutex);
		if (!RequireClean()) return g_mods.size();
		return RescanModsLocked();
	}

	std::size_t GetLastMcmHelperCount() noexcept
	{
		return g_mcmCount;
	}

	std::size_t GetLastClassicMcmCount() noexcept
	{
		return g_classicMcmCount;
	}

	std::size_t RunStartupAutoPresets()
	{
		std::lock_guard<std::mutex> lock(g_uiMutex);
		if (g_dataDir.empty() || g_mods.empty()) {
			return 0;
		}
		EnsureHotkeyIndexLocked();
		const std::filesystem::path appliedPath =
			g_dataDir / L"SKSE" / L"Plugins" / L"AetheriumHub" / L"applied_presets.json";
		const auto res = RunFullAutopilot(g_dataDir, g_mods, g_hotkeyIndex, appliedPath);
		if (res.changesApplied > 0) {
			InvalidateDirtyMetricsLocked();
			EnsureHotkeyIndexLocked();
			g_cachedOverlapsGen = 0;
		}
		return res.changesApplied;
	}

	bool RegisterUI()
	{
		if (g_uiRegistered) {
			return true;
		}
		if (!smf::IsReady()) {
			return false;
		}

		smf::AddSectionItem("Aetherium Hub/Mod Config Hub", RenderModConfigHubSection);
		smf::AddSectionItem("Aetherium Hub/Theme & Hook", RenderThemeSettingsSection);
		g_overlay = smf::AddWindow(RenderGlobalHookAndOverlay);

		g_uiRegistered = true;
		return true;
	}

	bool IsUIRegistered() noexcept
	{
		return g_uiRegistered;
	}
}
