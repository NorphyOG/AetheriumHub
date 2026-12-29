#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hub
{
	enum class ModSourceType
	{
		McmHelper,
		SkseIni,
		SkseJson,
		SkseToml,
		SkseYaml,
		ClassicMcm
	};

	enum class SettingType
	{
		Bool,
		Int,
		Float,
		String,
		Enum
	};

	struct SettingItem
	{
		std::string key;
		std::string section;
		std::string label;
		std::string tooltip;
		SettingType type = SettingType::String;
		bool boolVal = false;
		int intVal = 0;
		float floatVal = 0.0f;
		std::string stringVal;
		float minVal = 0.0f;
		float maxVal = 100.0f;
		float stepVal = 1.0f;
		std::vector<std::string> options;
		std::string jsonPath;
		std::string iniKey;
		bool dirty = false;

		// Snapshot used by DiscardModChanges and updated on SaveModEntry
		bool origBoolVal = false;
		int origIntVal = 0;
		float origFloatVal = 0.0f;
		std::string origStringVal;
	};

	struct SettingSection
	{
		std::string name;
		std::vector<SettingItem> items;
	};

	struct ModEntry
	{
		std::string id;
		std::string displayName;
		ModSourceType source = ModSourceType::SkseIni;
		std::filesystem::path configPath;
		std::filesystem::path settingsIniPath;
		std::vector<SettingSection> sections;
		bool dirty = false;
		std::string lastError;
		bool isActivePlugin = false;
		std::optional<std::string> sourceBytes;
		std::vector<std::string> menuNotes;
		std::optional<std::string> menuBytes;
		std::optional<std::string> defaultsBytes;
	};

	const char* SourceTypeLabel(ModSourceType a_type) noexcept;

	std::vector<ModEntry> ScanAllMods(
		const std::filesystem::path& a_dataDir,
		const std::filesystem::path& a_pluginsTxtPath);

	bool SaveModEntry(ModEntry& a_mod, std::string_view reason = "save");

	void DiscardModChanges(ModEntry& a_mod);
}  // namespace hub
