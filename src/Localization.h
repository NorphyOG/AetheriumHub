#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace hub
{
    void LoadTranslations(const std::filesystem::path&, std::string_view = {});
    bool SetLanguage(std::string_view language);
    const std::string& CurrentLanguage() noexcept;
    const std::vector<std::string>& Languages() noexcept;
    const char* LanguageName(const std::string&) noexcept;
    const char* Tr(const char*) noexcept;
}
