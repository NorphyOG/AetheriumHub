#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace hub
{
	struct RaceMenuHookAddresses
	{
		std::uint32_t uiSingletonRva = 0;
		std::uint32_t bsFixedStringCtorRva = 0;
		std::uint32_t uiIsMenuOpenRva = 0;

		bool ok() const noexcept
		{
			return uiSingletonRva != 0 &&
			       bsFixedStringCtorRva != 0 &&
			       uiIsMenuOpenRva != 0;
		}
	};

	bool ParseAddressLibraryBuffer(
		const std::uint8_t* a_data,
		std::size_t a_size,
		std::uint64_t a_idUiSingleton,
		std::uint64_t a_idBsFixedStringCtor,
		std::uint64_t a_idUiIsMenuOpen,
		RaceMenuHookAddresses& a_out) noexcept;

	bool InitRaceMenuHook(
		const std::filesystem::path& a_dataDir,
		std::uint32_t a_skseRuntimeVersion,
		std::string& a_diagOut);

	bool IsRaceSexMenuOpen() noexcept;
	bool IsRaceMenuHookReady() noexcept;
	const std::string& GetRaceMenuHookStatus() noexcept;
}  // namespace hub
