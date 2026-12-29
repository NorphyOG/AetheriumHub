#pragma once

#include <filesystem>
#include <string_view>

namespace hub
{
	bool WriteFileAtomic(const std::filesystem::path& target, std::string_view bytes) noexcept;
}
