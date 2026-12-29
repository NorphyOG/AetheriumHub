#pragma once

#include "ConfigScanner.h"
#include <span>

namespace hub
{
	struct Change
	{
		std::string modId, path, section, key, before, after;
	};

	struct Snapshot
	{
		std::string timestamp, reason;
		std::vector<Change> changes;
	};

	void SetSnapshotDirectory(const std::filesystem::path& directory);
	const std::filesystem::path& SnapshotDirectory();
	std::vector<Change> PendingChanges(std::span<const ModEntry> mods);
	std::vector<Snapshot> SnapshotHistory();
	bool CaptureSnapshot(std::span<const ModEntry> mods, std::string_view reason);
	bool SaveBatch(std::span<ModEntry> mods, std::string_view reason);
	bool RollbackSnapshot(const Snapshot& snapshot, std::vector<ModEntry>& mods);

	namespace detail
	{
		bool MatchesRevision(const ModEntry& mod) noexcept;
		bool PrepareMod(ModEntry& mod);
	}
}
