#pragma once

#include <filesystem>

namespace hub
{
	void SetDialogLog(const std::filesystem::path& path);
	void SetScanPaths(
		const std::filesystem::path& a_dataDir,
		const std::filesystem::path& a_pluginsTxtPath);

	// Thread-safe scan of MCM Helper, SKSE INIs, JSON/TOML, and plugins.txt.
	std::size_t RescanMods();
	std::size_t GetLastMcmHelperCount() noexcept;
	std::size_t GetLastClassicMcmCount() noexcept;

	// Runs matching autoApplyOnStartup author presets once after initial load.
	std::size_t RunStartupAutoPresets();

	// Registers SKSEMenuFramework sections and the global theme hook window callback.
	bool RegisterUI();
	bool IsUIRegistered() noexcept;
}  // namespace hub
