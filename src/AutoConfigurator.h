#pragma once

#include "ConfigScanner.h"
#include "ModCategorizer.h"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace hub
{
	struct AuthorPresetCondition
	{
		std::vector<std::string> requiresFiles;
		std::vector<std::string> conflictsWithFiles;
		std::vector<std::string> requiresMods;
	};

	struct AuthorPresetSetting
	{
		std::string modId;
		std::string section;
		std::string key;
		SettingType valueType = SettingType::String;
		bool boolVal = false;
		int intVal = 0;
		float floatVal = 0.0f;
		std::string stringVal;
	};

	struct AuthorPreset
	{
		std::string id;
		std::string name;
		std::string author;
		std::string description;
		int priority = 0;
		bool autoApplyOnStartup = false;
		AuthorPresetCondition conditions;
		std::vector<AuthorPresetSetting> settings;
		std::filesystem::path sourcePath;
		bool conditionsMet = false;
		bool alreadyApplied = false;
	};

	struct AutoConfigOptions
	{
		bool applyAuthorPresets = true;
		bool silenceDebugLogs = true;
		bool resolveHotkeyConflicts = true;
		bool harmonizeOverlaps = true;
		bool enableMcmDefaults = true;
	};

	struct AutoConfigChange
	{
		std::size_t modIndex = 0;
		std::size_t sectionIndex = 0;
		std::size_t itemIndex = 0;
		std::string modName;
		std::string sectionName;
		std::string key;
		std::string beforeStr;
		std::string afterStr;
		std::string reason;
		SettingType valueType = SettingType::String;
		bool boolVal = false;
		int intVal = 0;
		float floatVal = 0.0f;
		std::string stringVal;
	};

	std::vector<AuthorPreset> DiscoverAuthorPresets(
		const std::filesystem::path& a_dataDir,
		const std::vector<ModEntry>& a_mods,
		const std::filesystem::path& a_appliedIdsPath);

	std::vector<AutoConfigChange> BuildAutoConfigPlan(
		const std::vector<ModEntry>& a_mods,
		const HotkeyIndex& a_hotkeyIndex,
		const std::vector<AuthorPreset>& a_presets,
		const AutoConfigOptions& a_opts,
		const std::filesystem::path& a_dataDir = {});

	bool ApplyAutoConfigPlan(
		std::vector<ModEntry>& a_mods,
		const std::vector<AutoConfigChange>& a_plan,
		std::string& a_outError);

	std::size_t ApplyStartupAuthorPresets(
		const std::filesystem::path& a_dataDir,
		std::vector<ModEntry>& a_mods,
		const std::filesystem::path& a_appliedIdsPath,
		std::string& a_outError);

	bool ExportModAuthorPreset(
		const ModEntry& a_mod,
		const std::filesystem::path& a_outPath,
		std::string& a_outError);

	// System Overlap & Synergy Arbiter (v3.2.0)
	struct SystemOverlap
	{
		std::string category;
		std::vector<std::string> mods;
		std::string recommendation;
		bool harmonized = false;
	};

	std::vector<SystemOverlap> DetectSystemOverlaps(
		const std::filesystem::path& a_dataDir,
		const std::vector<ModEntry>& a_mods);

	// MCM Recorder integration (v3.5.0)
	struct McmRecordingInfo
	{
		std::string name;
		std::string version;
		std::string author;
		std::size_t stepCount = 0;
		bool autorun = false;
		std::filesystem::path metaPath;
	};

	std::vector<McmRecordingInfo> DiscoverMcmRecordings(
		const std::filesystem::path& a_dataDir);

	bool SetMcmRecordingAutorun(
		const std::filesystem::path& a_metaPath,
		bool a_autorun,
		std::string& a_outError);

	// Zero-Friction Autopilot (v3.3.0)
	struct AutopilotResult
	{
		std::size_t changesApplied = 0;
		std::size_t presetsApplied = 0;
		std::size_t hotkeysFixed = 0;
		std::size_t debugSilenced = 0;
		std::size_t synergiesHarmonized = 0;
		bool ok = true;
		std::string error;
	};

	AutopilotResult RunFullAutopilot(
		const std::filesystem::path& a_dataDir,
		std::vector<ModEntry>& a_mods,
		const HotkeyIndex& a_hotkeyIndex,
		const std::filesystem::path& a_appliedIdsPath);
}  // namespace hub
