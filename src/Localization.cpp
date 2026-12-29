#include "Localization.h"
#include "English.h"
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>

namespace hub
{
    namespace
    {
        using Dictionary = std::map<std::string, std::string, std::less<>>;
        std::map<std::string, Dictionary, std::less<>> catalog;
        std::vector<std::string> codes;
        std::string current = "en";

        std::string Normalize(std::string_view value)
        {
            constexpr auto space = " \t\r\n";
            auto first = value.find_first_not_of(space);
            if (first == value.npos) return {};
            std::string result(value.substr(first, value.find_last_not_of(space) - first + 1));
            for (char& ch : result)
                if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
            return result;
        }
    }

    void LoadTranslations(const std::filesystem::path& folder, std::string_view language)
    {
        catalog.clear();
        catalog["en"] = nlohmann::json::parse(kEnglish).get<Dictionary>();
        current = "en";
        std::error_code ec;
        for (std::filesystem::directory_iterator it(folder / "translations", ec), end;
             !ec && it != end; it.increment(ec)) {
            try {
                auto path = it->path();
                if (path.extension() != ".json" || !it->is_regular_file() || it->file_size() > 4194304) continue;
                auto code = Normalize(path.stem().string());
                if (code.empty()) continue;
                std::ifstream input(path, std::ios::binary);
                auto data = nlohmann::json::parse(input, nullptr, false);
                if (!data.is_object()) continue;
                Dictionary dict;
                for (auto& [key, val] : data.items()) {
                    if (!val.is_string()) continue;
                    auto text = val.get<std::string>();
                    if (!text.empty() && text.find('\0') == text.npos) dict.emplace(key, std::move(text));
                }
                if (!dict.empty()) {
                    auto& target = catalog[code];
                    for (auto& [key, value] : dict) target.insert_or_assign(key, std::move(value));
                }
            } catch (const std::exception&) {
                continue;
            }
        }
        codes.clear();
        for (const auto& entry : catalog) codes.push_back(entry.first);
        std::ifstream file(folder / "language.txt");
        std::string marker;
        std::getline(file, marker);
        if (marker.starts_with("\xEF\xBB\xBF")) marker.erase(0, 3);
        marker = Normalize(marker);
        if (!SetLanguage(language) && (marker == "de" || marker == "en")) SetLanguage(marker);
    }

    bool SetLanguage(std::string_view language)
    {
        auto code = Normalize(language);
        if (!catalog.contains(code)) return false;
        current = code;
        return true;
    }

    const std::string& CurrentLanguage() noexcept { return current; }
    const std::vector<std::string>& Languages() noexcept { return codes; }
    const char* LanguageName(const std::string& code) noexcept
    {
        return code == "en" ? "English" : code == "de" ? "Deutsch" : code.c_str();
    }

    const char* Tr(const char* key) noexcept
    {
        if (!key) return "";
        for (std::string_view lang : {std::string_view(current), std::string_view("en")}) {
            auto dict = catalog.find(lang);
            if (dict == catalog.end()) continue;
            auto hit = dict->second.find(key);
            if (hit != dict->second.end()) return hit->second.c_str();
        }
        if (std::string_view(key) == "domain.social_frameworks") return "Social & Frameworks";
        return key;
    }
}
