#pragma once
#include <array>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace hub {
struct DialogSummary {
    unsigned messages{}, choices{}, bindings{}, arcane{}, skyrimnet{};

    void Accept(std::string_view line) {
        constexpr std::string_view prefix = "AetheriumHub:dialog:";
        if (!line.starts_with(prefix)) return;
        line.remove_prefix(prefix.size());
        if (line.ends_with('\r')) line.remove_suffix(1);
        const auto colon = line.find(':');
        if (colon == line.npos) return;
        const auto kind = line.substr(0, colon);
        line.remove_prefix(colon + 1);
        unsigned buttons{};
        const auto last = line.data() + line.size();
        const auto parsed = std::from_chars(line.data(), last, buttons);
        if (parsed.ec != std::errc{} || parsed.ptr != last || buttons == 0 || buttons > 255) return;
        if (kind == "bindings") ++bindings;
        else if (kind == "arcane") ++arcane;
        else if (kind == "skyrimnet") ++skyrimnet;
        else if (kind != "standard") return;
        ++messages;
        if (buttons > 1) ++choices;
    }
};

inline DialogSummary ReadDialogs(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    DialogSummary result;
    if (!file) return result;
    const auto size = file.tellg();
    if (size <= 0) return result;
    constexpr std::streamoff limit = 1024 * 1024;
    const auto bytes = (std::min)(static_cast<std::streamoff>(size), limit);
    file.seekg(size - bytes);
    std::string buffer(static_cast<size_t>(bytes), '\0');
    file.read(buffer.data(), bytes);
    std::string_view data(buffer.data(), static_cast<size_t>(file.gcount()));
    bool partial = size > limit;
    while (!data.empty()) {
        auto end = data.find('\n');
        if (end == data.npos) break;
        if (!partial) result.Accept(data.substr(0, end));
        partial = false;
        data.remove_prefix(end + 1);
    }
    return result;
}
}
