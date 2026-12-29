#pragma once

#include <Windows.h>
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace hub
{
	inline std::vector<std::string> DiscoverMenus(const std::filesystem::path& dataDir)
	{
		namespace fs = std::filesystem;
		std::vector<std::string> menus;
		const auto safeDirectory = [](const fs::path& path) {
			const DWORD attributes = ::GetFileAttributesW(path.c_str());
			return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) &&
				!(attributes & FILE_ATTRIBUTE_REPARSE_POINT);
		};
		if (dataDir.empty() || !safeDirectory(dataDir)) return menus;

		enum class Kind { InterfaceFile, Script, Bindings };
		const auto scan = [&](const fs::path& base, Kind kind, unsigned maxDepth) {
			unsigned remaining = 32768;
			unsigned folders = 512;
			const auto limit = menus.size() + 2048;
			const auto visit = [&](auto&& recurse, const fs::path& dir, unsigned depth) -> void {
				if (!folders || !remaining || menus.size() >= limit || !safeDirectory(dir)) return;
				--folders;
				std::error_code ec;
				for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
					if (!remaining || menus.size() >= limit) break;
					--remaining;
					const auto& path = it->path();
					auto name = path.filename().wstring();
					std::transform(name.begin(), name.end(), name.begin(), [](wchar_t c) {
						return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c;
					});
					const char* label = nullptr;
					if (kind == Kind::InterfaceFile && name.ends_with(L".swf")) label = "SWF";
					if (kind == Kind::Script && name.ends_with(L".pex") &&
						(name.find(L"mcm") != std::wstring::npos || name.find(L"configmenu") != std::wstring::npos))
						label = "MCM candidate";
					if (kind == Kind::Bindings && depth == 1 && name == L"keybinds.json") label = "Keybinds";
					if (!label && depth == maxDepth) continue;
					const DWORD attrs = ::GetFileAttributesW(path.c_str());
					if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
					if (attrs & FILE_ATTRIBUTE_DIRECTORY) {
						if (depth < maxDepth) recurse(recurse, path, depth + 1);
					} else if (label) {
						try {
							const auto relative = path.lexically_relative(dataDir).generic_u8string();
							menus.emplace_back(std::string(label) + "  /  " +
								std::string(reinterpret_cast<const char*>(relative.data()), relative.size()));
						} catch (const std::system_error&) {}
					}
				}
			};
			visit(visit, base, 0);
		};
		scan(dataDir / L"Interface", Kind::InterfaceFile, 8);
		scan(dataDir / L"Scripts", Kind::Script, 0);
		const auto mcm = dataDir / L"MCM";
		if (safeDirectory(mcm)) scan(mcm / L"Config", Kind::Bindings, 1);
		std::sort(menus.begin(), menus.end());
		return menus;
	}
}
