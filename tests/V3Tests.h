#pragma once
#include "Localization.h"
#include "Palette.h"
#include "TimeMachine.h"
#include <nlohmann/json.hpp>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

void TestStorage();
void TestDomain();
void TestThemeV3();
void TestRaceMenuStudio();

inline void TestLocalizationEnDeParity(const std::filesystem::path& temp)
{
    using namespace hub;
    const auto release = std::filesystem::current_path() / "release";
    const auto dir = release / "translations";
    auto en = nlohmann::json::parse(std::ifstream(dir / "en.json"));
    auto de = nlohmann::json::parse(std::ifstream(dir / "de.json"));
    if (!en.is_object() || en.empty() || en.size() != de.size()) throw std::runtime_error("Language parity");
    LoadTranslations(release);
    for (auto& [key, val] : en.items()) {
        for (auto code : {"en", "de"}) {
            const auto& text = (code[0] == 'e' ? val : de.at(key)).get_ref<const std::string&>();
            if (text.empty() || !SetLanguage(code) || Tr(key.c_str()) != text) throw std::runtime_error(key);
        }
    }
    const auto extra = temp / "translations";
    std::filesystem::create_directories(extra);
    std::filesystem::copy_file(dir / "en.json", extra / "en.json");
    std::filesystem::copy_file(dir / "de.json", extra / "de.json");
    std::ofstream(temp / "language.txt") << " DE \r\n";
    std::ofstream(extra / "fr.json") << R"({"hello":"bonjour"})";
    std::ofstream(extra / "bad.json") << "{";
    LoadTranslations(temp);
    if (CurrentLanguage() != "de" || !SetLanguage("fr") || SetLanguage("bad") ||
        std::string(Tr("hello")) != "bonjour" || std::string(Tr("nav.dashboard")) != "Dashboard" ||
        std::string(Tr("unknown")) != "unknown" || !Tr(nullptr)) throw std::runtime_error("Fallback");
    LoadTranslations(temp, "en");
    if (CurrentLanguage() != "en") throw std::runtime_error("INI override");
    LoadTranslations(release);
    std::cout << "[PASS] TestLocalizationEnDeParity " << en.size() << " keys, extra language, override and fallback\n";
}

inline void TestPalette(const std::vector<hub::ModEntry>& mods)
{
    hub::Palette palette;
    palette.Build(mods);
    for (auto query : {"", "dwemer theme", "dwmr", "zzzz_no_hit_5k token2", "toggle", "deutsch", "profile import"}) {
        const auto start = std::chrono::steady_clock::now();
        auto hits = palette.Search(query);
        const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        std::cout << "  Palette '" << query << "' " << hits.size() << " results in " << ms << " ms\n";
        if (hits.size() > 40 || hits.empty() != (query[0] == 'z')) throw std::runtime_error("Palette search");
    }
}
