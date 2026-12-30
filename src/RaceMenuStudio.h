#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace hub
{
	enum class MorphCategory
	{
		Body,
		Face,
		HairSMP,
		EyesBrows,
		MakeupOverlays,
		Other
	};

	const char* MorphCategoryLabel(MorphCategory category, bool german = false) noexcept;

	struct MorphKey
	{
		std::string key;
		double value = 0.0;
	};

	struct MorphEntry
	{
		std::string name;
		std::vector<MorphKey> keys;
		MorphCategory category = MorphCategory::Other;

		double PrimaryValue() const noexcept;
		bool IsActive(double eps = 0.001) const noexcept;
	};

	struct RaceMenuPreset
	{
		std::string name;
		std::filesystem::path filePath;
		std::string bodyType = "Vanilla";
		bool hasSmpHair = false;
		std::string hairTypeLabel = "Static";
		double weight = 0.0;
		std::uint32_t hairColor = 0;
		std::string headTexture;
		std::size_t totalMorphs = 0;
		std::size_t activeMorphs = 0;
		std::size_t totalKeyEntries = 0;
		std::vector<MorphEntry> bodyMorphs;
		std::vector<std::string> headParts;
		std::string rawJson;
	};

	struct RaceMenuHealthItem
	{
		std::string key;
		std::string current;
		std::string recommended;
		std::string reason;
		bool ok = true;
	};

	struct RaceMenuHealthReport
	{
		std::filesystem::path skeeIniPath;
		std::filesystem::path nogginIniPath;
		bool skeeFound = false;
		bool nogginConflict = false;
		int pendingFixes = 0;
		std::vector<RaceMenuHealthItem> items;
	};

	MorphCategory CategorizeMorph(std::string_view name) noexcept;

	RaceMenuPreset ParsePresetJson(std::string_view json, const std::filesystem::path& path);

	std::vector<RaceMenuPreset> ScanRaceMenuPresets(const std::filesystem::path& dataDir);

	std::vector<std::size_t> FilterMorphs(
		const RaceMenuPreset& preset,
		int categoryFilter /* -1 = All */,
		bool activeOnly,
		std::string_view search);

	bool SavePresetAtomic(
		const RaceMenuPreset& preset,
		const std::filesystem::path& outPath,
		std::string& error);

	RaceMenuHealthReport AnalyzeRaceMenuSetup(const std::filesystem::path& dataDir);

	bool ApplyNextGenRaceMenuPreset(const std::filesystem::path& dataDir, std::string& summary);

	// Next-Gen Character Editor operations (v3.6.0)
	void BlendPresets(
		RaceMenuPreset& target,
		const RaceMenuPreset& source,
		double alpha,
		int categoryFilter /* -1 = All */);

	void ApplyArchetypeScale(
		RaceMenuPreset& preset,
		int categoryFilter /* -1 = All */,
		double multiplier);

	void ResetCategoryMorphs(
		RaceMenuPreset& preset,
		int categoryFilter /* -1 = All */);

	struct StudioViewportMetrics
	{
		float shoulderScale = 1.0f;
		float waistScale = 1.0f;
		float hipScale = 1.0f;
		float headScale = 1.0f;
		float hairVolume = 1.0f;
		std::array<std::size_t, 6> activeByCategory{}; // indexed by static_cast<std::size_t>(MorphCategory)
		std::string primaryHairName;
	};

	struct HeadPartEntry
	{
		std::string rawName;
		std::string displayName;
		std::string kind; // "Hair", "Head", "Eyes", "Brows", "Mouth", "Other"
		bool isSmp = false;
	};

	StudioViewportMetrics ComputeViewportMetrics(const RaceMenuPreset& preset) noexcept;

	std::vector<HeadPartEntry> ClassifyHeadParts(const RaceMenuPreset& preset);

	void SetHairColorRgb(
		RaceMenuPreset& preset,
		std::uint8_t r,
		std::uint8_t g,
		std::uint8_t b) noexcept;
}  // namespace hub
