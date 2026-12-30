#include "RaceMenuHook.h"

#ifndef WIN32_LEAN_AND_MEAN
#	define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

namespace hub
{
	namespace
	{
		using FnBSFixedStringCtor = void(__fastcall*)(void* a_self, const char* a_str);
		using FnUIIsMenuOpen = bool(__fastcall*)(const void* a_ui, const void* a_menuName);

		std::atomic<bool> g_hookReady{false};
		std::atomic<bool> g_fixedStrReady{false};
		std::uintptr_t g_exeBase = 0;
		RaceMenuHookAddresses g_addrs{};
		alignas(8) std::uint64_t g_raceSexFixedStr = 0;
		std::string g_status = "Not initialized";

		template <typename T>
		bool ReadVal(const std::uint8_t* a_data, std::size_t a_size, std::size_t& a_pos, T& a_out) noexcept
		{
			if (a_pos + sizeof(T) > a_size) {
				return false;
			}
			std::memcpy(&a_out, a_data + a_pos, sizeof(T));
			a_pos += sizeof(T);
			return true;
		}

		bool RecordIfMatch(
			std::uint64_t a_curId,
			std::uint64_t a_curOff,
			std::uint64_t a_idUi,
			std::uint64_t a_idCtor,
			std::uint64_t a_idOpen,
			RaceMenuHookAddresses& a_out) noexcept
		{
			if (a_curOff == 0 || a_curOff > 0xFFFFFFFFull) {
				return false;
			}
			const auto rva = static_cast<std::uint32_t>(a_curOff);
			if (a_curId == a_idUi) {
				a_out.uiSingletonRva = rva;
			} else if (a_curId == a_idCtor) {
				a_out.bsFixedStringCtorRva = rva;
			} else if (a_curId == a_idOpen) {
				a_out.uiIsMenuOpenRva = rva;
			}
			return a_out.ok();
		}

		bool ParseFormat2(
			const std::uint8_t* a_data,
			std::size_t a_size,
			std::uint64_t a_idUi,
			std::uint64_t a_idCtor,
			std::uint64_t a_idOpen,
			RaceMenuHookAddresses& a_out) noexcept
		{
			std::size_t pos = 20;  // after fmt, v1, v2, v3, v4
			std::int32_t nameLen = 0;
			if (!ReadVal(a_data, a_size, pos, nameLen) || nameLen < 0) {
				return false;
			}
			if (pos + static_cast<std::size_t>(nameLen) > a_size) {
				return false;
			}
			pos += static_cast<std::size_t>(nameLen);

			std::int32_t ptrSize = 0;
			std::int32_t count = 0;
			if (!ReadVal(a_data, a_size, pos, ptrSize) || !ReadVal(a_data, a_size, pos, count)) {
				return false;
			}
			if (ptrSize <= 0 || count <= 0) {
				return false;
			}

			std::uint64_t prevId = 0;
			std::uint64_t prevOff = 0;
			const auto uPtrSize = static_cast<std::uint64_t>(ptrSize);

			for (std::int32_t i = 0; i < count; ++i) {
				std::uint8_t type = 0;
				if (!ReadVal(a_data, a_size, pos, type)) {
					return false;
				}
				const std::uint8_t low = type & 0x0Fu;
				const std::uint8_t high = static_cast<std::uint8_t>(type >> 4);

				std::uint64_t curId = 0;
				switch (low) {
				case 0:
					if (!ReadVal(a_data, a_size, pos, curId)) return false;
					break;
				case 1:
					curId = prevId + 1;
					break;
				case 2: {
					std::uint8_t d = 0;
					if (!ReadVal(a_data, a_size, pos, d)) return false;
					curId = prevId + d;
					break;
				}
				case 3: {
					std::uint8_t d = 0;
					if (!ReadVal(a_data, a_size, pos, d)) return false;
					curId = prevId - d;
					break;
				}
				case 4: {
					std::uint16_t d = 0;
					if (!ReadVal(a_data, a_size, pos, d)) return false;
					curId = prevId + d;
					break;
				}
				case 5: {
					std::uint16_t d = 0;
					if (!ReadVal(a_data, a_size, pos, d)) return false;
					curId = prevId - d;
					break;
				}
				case 6: {
					std::uint16_t d = 0;
					if (!ReadVal(a_data, a_size, pos, d)) return false;
					curId = d;
					break;
				}
				case 7: {
					std::uint32_t d = 0;
					if (!ReadVal(a_data, a_size, pos, d)) return false;
					curId = d;
					break;
				}
				default:
					return false;
				}

				const std::uint64_t tmpPrev = (high & 8u) ? (prevOff / uPtrSize) : prevOff;
				std::uint64_t curOff = 0;
				switch (high & 7u) {
				case 0:
					if (!ReadVal(a_data, a_size, pos, curOff)) return false;
					break;
				case 1:
					curOff = tmpPrev + 1;
					break;
				case 2: {
					std::uint8_t d = 0;
					if (!ReadVal(a_data, a_size, pos, d)) return false;
					curOff = tmpPrev + d;
					break;
				}
				case 3: {
					std::uint8_t d = 0;
					if (!ReadVal(a_data, a_size, pos, d)) return false;
					curOff = tmpPrev - d;
					break;
				}
				case 4: {
					std::uint16_t d = 0;
					if (!ReadVal(a_data, a_size, pos, d)) return false;
					curOff = tmpPrev + d;
					break;
				}
				case 5: {
					std::uint16_t d = 0;
					if (!ReadVal(a_data, a_size, pos, d)) return false;
					curOff = tmpPrev - d;
					break;
				}
				case 6: {
					std::uint16_t d = 0;
					if (!ReadVal(a_data, a_size, pos, d)) return false;
					curOff = d;
					break;
				}
				case 7: {
					std::uint32_t d = 0;
					if (!ReadVal(a_data, a_size, pos, d)) return false;
					curOff = d;
					break;
				}
				default:
					return false;
				}

				if (high & 8u) {
					curOff *= uPtrSize;
				}
				if (RecordIfMatch(curId, curOff, a_idUi, a_idCtor, a_idOpen, a_out)) {
					return true;
				}
				prevId = curId;
				prevOff = curOff;
			}
			return a_out.ok();
		}

		bool ParseFormat5(
			const std::uint8_t* a_data,
			std::size_t a_size,
			std::uint64_t a_idUi,
			std::uint64_t a_idCtor,
			std::uint64_t a_idOpen,
			RaceMenuHookAddresses& a_out) noexcept
		{
			// Layout verified against versionlib-1-7-104-0.bin:
			// [0..20): fmt=5, v1..v4 (int32[5])
			// [20..84): fixed 64-byte module name
			// [84..92): uint64 ptrSize
			// [92..100): uint64 count
			// [100..): 1-based uint32 RVA array => offset = 96 + id * 4
			if (a_size < 104) {
				return false;
			}
			std::uint64_t ptrSize = 0;
			std::uint64_t count = 0;
			std::memcpy(&ptrSize, a_data + 84, sizeof(ptrSize));
			std::memcpy(&count, a_data + 92, sizeof(count));
			if (ptrSize != 8 || count == 0) {
				return false;
			}

			auto fetch = [&](std::uint64_t id, std::uint32_t& outRva) noexcept -> bool {
				if (id == 0 || id > count) {
					return false;
				}
				const std::size_t off = static_cast<std::size_t>(96 + id * 4);
				if (off + sizeof(std::uint32_t) > a_size) {
					return false;
				}
				std::memcpy(&outRva, a_data + off, sizeof(std::uint32_t));
				return outRva != 0;
			};

			return fetch(a_idUi, a_out.uiSingletonRva) &&
			       fetch(a_idCtor, a_out.bsFixedStringCtorRva) &&
			       fetch(a_idOpen, a_out.uiIsMenuOpenRva);
		}
	}  // namespace

	bool ParseAddressLibraryBuffer(
		const std::uint8_t* a_data,
		std::size_t a_size,
		std::uint64_t a_idUiSingleton,
		std::uint64_t a_idBsFixedStringCtor,
		std::uint64_t a_idUiIsMenuOpen,
		RaceMenuHookAddresses& a_out) noexcept
	{
		a_out = {};
		if (!a_data || a_size < 24) {
			return false;
		}
		std::int32_t fmt = 0;
		std::memcpy(&fmt, a_data, sizeof(fmt));
		if (fmt == 2) {
			return ParseFormat2(a_data, a_size, a_idUiSingleton, a_idBsFixedStringCtor, a_idUiIsMenuOpen, a_out);
		}
		if (fmt == 5) {
			return ParseFormat5(a_data, a_size, a_idUiSingleton, a_idBsFixedStringCtor, a_idUiIsMenuOpen, a_out);
		}
		return false;
	}

	bool InitRaceMenuHook(
		const std::filesystem::path& a_dataDir,
		std::uint32_t a_skseRuntimeVersion,
		std::string& a_diagOut)
	{
		g_hookReady.store(false, std::memory_order_release);
		g_fixedStrReady.store(false, std::memory_order_release);
		g_raceSexFixedStr = 0;
		g_addrs = {};

		const std::uint32_t major = (a_skseRuntimeVersion >> 24) & 0xFFu;
		const std::uint32_t minor = (a_skseRuntimeVersion >> 16) & 0xFFu;
		const std::uint32_t build = (a_skseRuntimeVersion >> 4) & 0xFFFu;
		const std::uint32_t sub = a_skseRuntimeVersion & 0xFu;

		if (major == 0) {
			a_diagOut = "RaceMenu hook skipped: runtime version unavailable.";
			g_status = a_diagOut;
			return false;
		}

		const std::filesystem::path pluginsDir = a_dataDir / L"SKSE" / L"Plugins";
		char verFile[96]{};
		if (minor == 5) {
			std::snprintf(verFile, sizeof(verFile), "version-%u-%u-%u-%u.bin", major, minor, build, sub);
		} else {
			std::snprintf(verFile, sizeof(verFile), "versionlib-%u-%u-%u-%u.bin", major, minor, build, sub);
		}
		std::filesystem::path binPath = pluginsDir / verFile;
		std::error_code ec;
		if (!std::filesystem::exists(binPath, ec) || ec) {
			char altFile[96]{};
			std::snprintf(altFile, sizeof(altFile), "versionlib-%u-%u-%u-%u.bin", major, minor, build, sub);
			binPath = pluginsDir / altFile;
		}

		std::ifstream ifs(binPath, std::ios::binary | std::ios::ate);
		if (!ifs.is_open()) {
			a_diagOut = std::string("RaceMenu hook inactive: missing Address Library file ") + verFile;
			g_status = a_diagOut;
			return false;
		}
		const std::streamsize sz = ifs.tellg();
		if (sz <= 0 || sz > 32 * 1024 * 1024) {
			a_diagOut = "RaceMenu hook inactive: invalid Address Library size.";
			g_status = a_diagOut;
			return false;
		}
		std::vector<std::uint8_t> buf(static_cast<std::size_t>(sz));
		ifs.seekg(0, std::ios::beg);
		if (!ifs.read(reinterpret_cast<char*>(buf.data()), sz)) {
			a_diagOut = "RaceMenu hook inactive: failed reading Address Library.";
			g_status = a_diagOut;
			return false;
		}

		// SE (1.5.x) vs AE (1.6.x / 1.7.x) Address Library IDs
		const std::uint64_t idUi = (minor == 5) ? 514178ull : 400327ull;
		const std::uint64_t idCtor = (minor == 5) ? 67819ull : 69161ull;
		const std::uint64_t idOpen = (minor == 5) ? 79937ull : 82074ull;

		RaceMenuHookAddresses resolved{};
		if (!ParseAddressLibraryBuffer(buf.data(), buf.size(), idUi, idCtor, idOpen, resolved) || !resolved.ok()) {
			a_diagOut = std::string("RaceMenu hook inactive: failed parsing IDs from ") + verFile;
			g_status = a_diagOut;
			return false;
		}

		g_exeBase = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
		if (g_exeBase == 0) {
			a_diagOut = "RaceMenu hook inactive: GetModuleHandleW(nullptr) failed.";
			g_status = a_diagOut;
			return false;
		}
		g_addrs = resolved;
		g_hookReady.store(true, std::memory_order_release);

		char msg[256]{};
		std::snprintf(
			msg,
			sizeof(msg),
			"RaceMenu auto-hook active (%s): UI=0x%X, BSFixedString=0x%X, IsMenuOpen=0x%X",
			verFile,
			resolved.uiSingletonRva,
			resolved.bsFixedStringCtorRva,
			resolved.uiIsMenuOpenRva);
		a_diagOut = msg;
		g_status = a_diagOut;
		return true;
	}

	bool IsRaceSexMenuOpen() noexcept
	{
		if (!g_hookReady.load(std::memory_order_acquire) || g_exeBase == 0 || !g_addrs.ok()) {
			return false;
		}
		try {
			void* const* uiSlot = reinterpret_cast<void* const*>(g_exeBase + g_addrs.uiSingletonRva);
			if (!uiSlot) {
				return false;
			}
			const void* ui = *uiSlot;
			if (!ui) {
				return false;
			}
			if (!g_fixedStrReady.load(std::memory_order_acquire)) {
				auto ctor = reinterpret_cast<FnBSFixedStringCtor>(g_exeBase + g_addrs.bsFixedStringCtorRva);
				ctor(&g_raceSexFixedStr, "RaceSex Menu");
				g_fixedStrReady.store(true, std::memory_order_release);
			}
			if (g_raceSexFixedStr == 0) {
				return false;
			}
			auto isMenuOpen = reinterpret_cast<FnUIIsMenuOpen>(g_exeBase + g_addrs.uiIsMenuOpenRva);
			return isMenuOpen(ui, &g_raceSexFixedStr);
		} catch (...) {
			return false;
		}
	}

	bool IsRaceMenuHookReady() noexcept
	{
		return g_hookReady.load(std::memory_order_acquire);
	}

	const std::string& GetRaceMenuHookStatus() noexcept
	{
		return g_status;
	}
}  // namespace hub
