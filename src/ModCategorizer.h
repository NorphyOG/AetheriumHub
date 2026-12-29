#pragma once

#include "ConfigScanner.h"

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace hub
{
	enum class ModDomain
	{
		BodyPhysics,
		OStimLoversLab,
		CombatGameplay,
		GraphicsWorld,
		UiHud,
		CorePerf,
		Other
	};

	const char* DomainLabel(ModDomain a_domain) noexcept;

	ModDomain ClassifyMod(const ModEntry& a_mod);

	struct GlobalSettingMatch
	{
		std::size_t modIndex = 0;
		std::size_t sectionIndex = 0;
		std::size_t itemIndex = 0;
		std::string modName;
		std::string sectionName;
		std::string label;
		std::string key;
		ModDomain domain = ModDomain::Other;
		ModSourceType source = ModSourceType::SkseIni;
	};

	std::vector<GlobalSettingMatch> SearchAllSettings(
		const std::vector<ModEntry>& a_mods,
		std::string_view a_query,
		std::size_t a_maxResults = 150);

	std::vector<GlobalSettingMatch> SearchAllSettings(
		const std::vector<ModEntry>& a_mods,
		const std::vector<ModDomain>& a_precomputedDomains,
		std::string_view a_query,
		std::size_t a_maxResults = 150);

	bool ExportConfigProfile(
		const std::vector<ModEntry>& a_mods,
		const std::filesystem::path& a_profilePath,
		std::string& a_outError);

	std::size_t ImportConfigProfile(
		std::vector<ModEntry>& a_mods,
		const std::filesystem::path& a_profilePath,
		std::string& a_outError);

	enum class DiagSeverity
	{
		Ok,
		Warning,
		Critical
	};

	struct DiagnosticItem
	{
		std::string title;
		std::string detail;
		DiagSeverity severity = DiagSeverity::Ok;
	};

	std::vector<DiagnosticItem> RunLiveDiagnostics(const std::filesystem::path& a_dataDir);

	const char* DecodeDXScanCode(int a_code) noexcept;

	bool IsHotkeySetting(const SettingItem& a_item) noexcept;

	struct HotkeyEntry
	{
		std::size_t modIndex = 0;
		std::size_t sectionIndex = 0;
		std::size_t itemIndex = 0;
		std::string modName;
		std::string sectionName;
		std::string label;
		std::string key;
		int scanCode = 0;
		std::string keyName;
		bool isConflict = false;
		std::vector<std::string> conflictMods;
		ModDomain domain = ModDomain::Other;
		ModSourceType source = ModSourceType::SkseIni;
	};

	struct HotkeyIndex
	{
		std::vector<HotkeyEntry> entries;
		std::size_t boundCount = 0;
		std::size_t conflictEntryCount = 0;
		std::size_t conflictKeyCount = 0;
		std::size_t unboundCount = 0;
	};

	struct HotkeyResolutionPlan
	{
		std::size_t modIndex = 0;
		std::size_t sectionIndex = 0;
		std::size_t itemIndex = 0;
		std::string modName;
		std::string label;
		int oldScanCode = 0;
		int proposedScanCode = 0;
	};

	std::vector<HotkeyResolutionPlan> PlanHotkeyConflictResolution(
		const HotkeyIndex& a_index,
		const std::vector<ModEntry>& a_mods);

	HotkeyIndex BuildHotkeyIndex(
		const std::vector<ModEntry>& a_mods,
		const std::vector<ModDomain>& a_precomputedDomains);
}  // namespace hub
