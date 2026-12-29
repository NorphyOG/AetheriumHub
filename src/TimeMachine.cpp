#include "TimeMachine.h"
#include "AtomicWrite.h"

#include <nlohmann/json.hpp>
#include <Windows.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <mutex>

namespace hub
{
	namespace
	{
		namespace fs = std::filesystem;
		using Json = nlohmann::json;
		fs::path directory = "Data/SKSE/Plugins/AetheriumHub/snapshots";
		std::mutex commitLock;
		constexpr size_t limit = 30;

		const fs::path& Target(const ModEntry& mod)
		{
			return mod.source == ModSourceType::McmHelper ? mod.settingsIniPath : mod.configPath;
		}

		std::string PathKey(const ModEntry& mod)
		{
			auto bytes = Target(mod).generic_u8string();
			return {bytes.begin(), bytes.end()};
		}

		std::string Value(const SettingItem& item, bool original)
		{
			switch (item.type) {
			case SettingType::Bool: return (original ? item.origBoolVal : item.boolVal) ? "true" : "false";
			case SettingType::String: return original ? item.origStringVal : item.stringVal;
			case SettingType::Float: {
				char buffer[64];
				const auto result = std::to_chars(buffer, buffer + sizeof(buffer), original ? item.origFloatVal : item.floatVal);
				return {buffer, result.ptr};
			}
			default: return std::to_string(original ? item.origIntVal : item.intVal);
			}
		}

		bool RestoreValue(SettingItem& item, const std::string& value)
		{
			const auto end = value.data() + value.size();
			switch (item.type) {
			case SettingType::Bool:
				item.boolVal = value == "true";
				return item.boolVal || value == "false";
			case SettingType::String:
				if (value.find_first_of("\r\n") != std::string::npos || value.find('\0') != std::string::npos) {
					return false;
				}
				item.stringVal = value;
				return true;
			case SettingType::Float: {
				auto result = std::from_chars(value.data(), end, item.floatVal);
				return result.ec == std::errc{} && result.ptr == end && std::isfinite(item.floatVal);
			}
			default: {
				auto result = std::from_chars(value.data(), end, item.intVal);
				return result.ec == std::errc{} && result.ptr == end;
			}
			}
		}

		std::vector<fs::path> Files()
		{
			std::vector<fs::path> files;
			if (!fs::exists(directory)) {
				return files;
			}
			for (const auto& entry : fs::directory_iterator(directory)) {
				const auto name = entry.path().filename().string();
				if (name.size() < 28 || !name.ends_with(".json") || name[8] != '_' || name[15] != '_' || name[22] != '_') {
					continue;
				}
				if (name.substr(0, 23).find_first_not_of("0123456789_") == std::string::npos && entry.is_regular_file() && !entry.is_symlink()) {
					files.push_back(entry.path());
				}
			}
			std::sort(files.rbegin(), files.rend());
			return files;
		}

		void Prune() noexcept
		{
			try {
				auto files = Files();
				for (size_t i = limit; i < files.size(); ++i) {
					std::error_code ec;
					fs::remove(files[i], ec);
				}
			} catch (...) {
				return;
			}
		}

		bool Store(const std::vector<Change>& changes, std::string_view reason, fs::path& created)
		{
			if (changes.empty()) {
				return true;
			}
			SYSTEMTIME now{};
			GetLocalTime(&now);
			char stamp[32];
			std::snprintf(stamp, sizeof(stamp), "%04d%02d%02d_%02d%02d%02d", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
			const std::string prefix = std::string(stamp) + "_";
			auto files = Files();
			int sequence = 0;
			for (const auto& path : files) {
				auto name = path.filename().string();
				if (name.starts_with(prefix)) {
					sequence = std::stoi(name.substr(16, 6)) + 1;
					break;
				}
			}
			char serial[16];
			std::snprintf(serial, sizeof(serial), "%06d_", sequence);
			std::string label;
			for (char c : reason.substr(0, 36)) {
				label += ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) ? c : '_';
			}
			const auto file = directory / (prefix + serial + label + ".json");
			Json values = Json::array();
			for (const auto& c : changes) {
				values.push_back({{"modId", c.modId}, {"path", c.path}, {"section", c.section}, {"key", c.key},
					{"before", c.before}, {"after", c.after}});
			}
			Json doc = {{"timestamp", stamp}, {"reason", std::string(reason)}, {"changes", std::move(values)}};
			const auto bytes = doc.dump();
			created = file;
			if (bytes.size() > 32 * 1024 * 1024 || fs::exists(file) || !WriteFileAtomic(file, bytes)) {
				return false;
			}
			return true;
		}
	}

	void SetSnapshotDirectory(const std::filesystem::path& path)
	{
		directory = path;
	}

	const std::filesystem::path& SnapshotDirectory()
	{
		return directory;
	}

	std::vector<Change> PendingChanges(std::span<const ModEntry> mods)
	{
		std::vector<Change> result;
		for (const auto& mod : mods) {
			for (const auto& section : mod.sections) {
				for (const auto& item : section.items) {
					if (!item.dirty) {
						continue;
					}
					const auto before = Value(item, true);
					const auto after = Value(item, false);
					if (before != after) {
						result.push_back({mod.id, PathKey(mod), item.section, item.key, before, after});
					}
				}
			}
		}
		return result;
	}

	std::vector<Snapshot> SnapshotHistory()
	{
		const std::lock_guard lock(commitLock);
		std::vector<Snapshot> history;
		try {
			for (const auto& file : Files()) {
				try {
					if (fs::file_size(file) > 32 * 1024 * 1024) {
						continue;
					}
					std::ifstream stream(file, std::ios::binary);
					auto doc = Json::parse(stream);
					Snapshot snapshot{doc.at("timestamp").get<std::string>(), doc.at("reason").get<std::string>(), {}};
					for (const auto& c : doc.at("changes")) {
						snapshot.changes.push_back({c.at("modId").get<std::string>(), c.at("path").get<std::string>(),
							c.at("section").get<std::string>(), c.at("key").get<std::string>(),
							c.at("before").get<std::string>(), c.at("after").get<std::string>()});
					}
					if (!snapshot.changes.empty()) {
						history.push_back(std::move(snapshot));
					}
					if (history.size() >= limit) {
						break;
					}
				} catch (const std::exception&) {
					continue;
				}
			}
		} catch (const std::exception&) {
			return {};
		}
		return history;
	}

	bool CaptureSnapshot(std::span<const ModEntry> mods, std::string_view reason)
	{
		const std::lock_guard lock(commitLock);
		try {
			fs::path created;
			if (!Store(PendingChanges(mods), reason, created)) return false;
			if (!created.empty()) Prune();
			return true;
		} catch (...) {
			return false;
		}
	}

	bool SaveModEntry(ModEntry& mod, std::string_view reason)
	{
		return SaveBatch({&mod, 1}, reason);
	}

	bool SaveBatch(std::span<ModEntry> mods, std::string_view reason)
	{
		const std::lock_guard lock(commitLock);
		struct Edit
		{
			ModEntry* target;
			ModEntry staged;
		};
		std::vector<Edit> edits;
		try {
			for (auto& mod : mods) {
				if (!mod.dirty) {
					continue;
				}
				const auto& path = Target(mod);
				if (std::any_of(edits.begin(), edits.end(), [&](const Edit& edit) {
					return Target(*edit.target) == path;
				})) {
					mod.lastError = "Duplicate write target";
					return false;
				}
				auto& edit = edits.emplace_back(&mod, mod);
				if (!detail::PrepareMod(edit.staged)) {
					mod.lastError = std::move(edit.staged.lastError);
					return false;
				}
			}
			if (edits.empty()) return true;
			fs::path created;
			if (!Store(PendingChanges(mods), reason, created)) {
				for (auto& edit : edits) edit.target->lastError = "Snapshot failed";
				return false;
			}
			for (auto it = edits.begin(); it != edits.end(); ++it) {
				if (!detail::MatchesRevision(*it->target) ||
					!WriteFileAtomic(Target(it->staged), *it->staged.sourceBytes)) {
					auto& failed = *it->target;
					bool restored = true;
					while (it != edits.begin()) {
						--it;
						const auto& path = Target(*it->target);
						const auto& original = it->target->sourceBytes;
						std::error_code ec;
						if (!detail::MatchesRevision(it->staged) ||
							!(original ? WriteFileAtomic(path, *original) : fs::remove(path, ec))) {
							restored = false;
						}
					}
					if (restored && !created.empty()) {
						std::error_code ec;
						fs::remove(created, ec);
					}
					failed.lastError = restored ? "Configuration changed or write failed" : "Partial write; rescan required";
					return false;
				}
			}
			for (auto& edit : edits) {
				*edit.target = std::move(edit.staged);
			}
			if (!created.empty()) Prune();
			return true;
		} catch (...) {
			return false;
		}
	}

	bool RollbackSnapshot(const Snapshot& snapshot, std::vector<ModEntry>& mods)
	{
		if (snapshot.changes.empty()) {
			return false;
		}
		try {
			std::vector<ModEntry> staged;
			std::map<size_t, size_t> indices;
			for (const auto& change : snapshot.changes) {
				const auto match = std::find_if(mods.begin(), mods.end(), [&](const auto& mod) {
					return mod.id == change.modId && PathKey(mod) == change.path;
				});
				if (match == mods.end() || match->dirty) {
					return false;
				}
				const auto [position, inserted] = indices.emplace(static_cast<size_t>(match - mods.begin()), staged.size());
				if (inserted) {
					staged.push_back(*match);
				}
				auto& dest = staged[position->second];
				SettingItem* found = nullptr;
				for (auto& section : dest.sections) {
					for (auto& item : section.items) {
						if (item.section == change.section && item.key == change.key) {
							if (found || item.dirty) {
								return false;
							}
							found = &item;
						}
					}
				}
				if (!found || Value(*found, false) != change.after || !RestoreValue(*found, change.before)) {
					return false;
				}
				found->dirty = true;
				dest.dirty = true;
			}
			if (!SaveBatch(staged, "rollback")) {
				return false;
			}
			for (auto [index, slot] : indices) {
				mods[index] = std::move(staged[slot]);
			}
			return true;
		} catch (...) {
			return false;
		}
	}
}

