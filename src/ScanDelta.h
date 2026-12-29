#pragma once

#include "ConfigScanner.h"

#include <cstddef>
#include <map>
#include <tuple>

namespace hub
{
	enum class ScanState { Added, Removed, Changed };

	struct ScanDeltaRow
	{
		std::string id;
		std::string displayName;
		ScanState state;
		std::size_t changedSettings;
	};

	struct ScanDelta
	{
		std::size_t added = 0;
		std::size_t removed = 0;
		std::size_t changed = 0;
		std::vector<ScanDeltaRow> rows;
	};

	namespace scan_detail
	{
		inline bool SameValue(const SettingItem& a, const SettingItem& b)
		{
			if (a.type != b.type) return false;
			switch (a.type) {
			case SettingType::Bool: return a.boolVal == b.boolVal;
			case SettingType::Int: return a.intVal == b.intVal;
			case SettingType::Enum: return a.intVal == b.intVal && a.options == b.options;
			case SettingType::Float: return a.floatVal == b.floatVal;
			case SettingType::String: return a.stringVal == b.stringVal;
			}
			return false;
		}

		inline std::size_t CountSettings(const ModEntry& mod)
		{
			std::size_t total = 0;
			for (const auto& section : mod.sections) total += section.items.size();
			return total;
		}

		inline std::size_t CountChanges(const ModEntry& before, const ModEntry& after)
		{
			using Key = std::tuple<std::string_view, std::string_view, std::string_view, std::string_view>;
			std::multimap<Key, const SettingItem*> remaining;
			for (const auto& section : before.sections) {
				for (const auto& item : section.items) {
					remaining.emplace(Key{ section.name, item.key, item.jsonPath, item.iniKey }, &item);
				}
			}
			std::size_t changes = 0;
			for (const auto& section : after.sections) {
				for (const auto& item : section.items) {
					const auto old = remaining.find(Key{ section.name, item.key, item.jsonPath, item.iniKey });
					if (old == remaining.end()) {
						++changes;
					} else {
						if (!SameValue(*old->second, item)) ++changes;
						remaining.erase(old);
					}
				}
			}
			return changes + remaining.size();
		}
	}

	inline ScanDelta CompareScan(const std::vector<ModEntry>& before, const std::vector<ModEntry>& after)
	{
		ScanDelta delta;
		using Identity = std::pair<std::string_view, std::basic_string_view<std::filesystem::path::value_type>>;
		std::multimap<Identity, const ModEntry*> previous;
		for (const auto& mod : before) {
			previous.emplace(Identity{ mod.id, mod.configPath.native() }, &mod);
		}
		for (const auto& mod : after) {
			const auto match = previous.find(Identity{ mod.id, mod.configPath.native() });
			if (match == previous.end()) {
				++delta.added;
				delta.rows.push_back({ mod.id, mod.displayName, ScanState::Added, scan_detail::CountSettings(mod) });
				continue;
			}
			const auto& old = *match->second;
			previous.erase(match);
			const auto changes = scan_detail::CountChanges(old, mod);
			if (changes || old.isActivePlugin != mod.isActivePlugin || old.sourceBytes != mod.sourceBytes ||
				old.menuBytes != mod.menuBytes || old.defaultsBytes != mod.defaultsBytes || old.menuNotes != mod.menuNotes ||
				old.displayName != mod.displayName || old.source != mod.source || old.settingsIniPath != mod.settingsIniPath) {
				++delta.changed;
				delta.rows.push_back({ mod.id, mod.displayName, ScanState::Changed, changes });
			}
		}
		for (const auto& entry : previous) {
			const auto& mod = *entry.second;
			++delta.removed;
			delta.rows.push_back({ mod.id, mod.displayName, ScanState::Removed, scan_detail::CountSettings(mod) });
		}
		return delta;
	}
}
