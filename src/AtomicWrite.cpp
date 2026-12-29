#include "AtomicWrite.h"

#include <Windows.h>
#include <mutex>
#include <limits>

namespace hub
{
	bool WriteFileAtomic(const std::filesystem::path& target, std::string_view bytes) noexcept
	{
		try {
			static std::mutex writer;
			const std::lock_guard lock(writer);
			if (target.empty() || bytes.size() > std::numeric_limits<DWORD>::max()) {
				return false;
			}
			if (target.has_parent_path()) {
				std::filesystem::create_directories(target.parent_path());
			}
			auto tmp = target;
			tmp += L".aetherium.tmp";
			auto file = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (file == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_EXISTS) {
				tmp += L"." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(GetTickCount64());
				file = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			}
			if (file == INVALID_HANDLE_VALUE) {
				return false;
			}
			DWORD written = 0;
			const bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr)
				&& written == bytes.size() && FlushFileBuffers(file);
			if (CloseHandle(file) && ok &&
				MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
				return true;
			}
			DeleteFileW(tmp.c_str());
			return false;
		} catch (...) {
			return false;
		}
	}
}
