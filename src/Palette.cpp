#include "Palette.h"
#include "Localization.h"
#include "AfterglowTheme.h"
#include <algorithm>
#include <array>

namespace hub
{
    namespace
    {
        std::string Fold(std::string_view input)
        {
            std::string text(input);
            for (char& ch : text)
                if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
            return text;
        }

        bool Subsequence(std::string_view text, std::string_view term)
        {
            for (const char c : term) {
                auto pos = text.find(c);
                if (pos == text.npos) return false;
                text.remove_prefix(pos + 1);
            }
            return true;
        }
    }

    void Palette::Build(const std::vector<ModEntry>& mods)
    {
        entries.clear();
        normalized.clear();
        auto add = [&](CommandKind kind, std::string label, size_t index = 0,
                       size_t section = 0, size_t item = 0, std::string_view alias = {}) {
            normalized.push_back(Fold(label));
            if (!alias.empty()) normalized.back() += " " + Fold(alias);
            entries.push_back({kind, index, section, item, std::move(label)});
        };
        using enum CommandKind;
        add(Rescan, Tr("quick.rescan_all"));
        add(AutoConfig, Tr("autoconfig.command"));
        add(Resolve, Tr("quick.resolve_hotkeys"));
        add(History, Tr("quick.open_time_machine"));
        add(Export, Tr("quick.export_profile"));
        add(Import, Tr("quick.import_profile"));
        add(Diagnostics, Tr("quick.run_diagnostics"));
        for (int i = 0; i < kThemePresetCount; ++i) {
            std::string key = "theme.preset." + std::to_string(i);
            add(Theme, std::string(Tr("palette.action_theme")) + ": " + Tr(key.c_str()), i);
        }
        for (size_t i = 0; i < Languages().size(); ++i)
            add(Language, std::string(Tr("palette.action_language")) + ": " + LanguageName(Languages()[i]), i);
        std::string jump = std::string(Tr("palette.action_jump")) + ": ";
        std::string toggle = std::string(Tr("palette.action_toggle")) + ": ";
        std::string on = Tr("common.on"), off = Tr("common.off");
        std::array<std::string, 2> states{" [" + off + " -> " + on + "]", " [" + on + " -> " + off + "]"};
        for (size_t i = 0; i < mods.size(); ++i) {
            const auto& mod = mods[i];
            add(Mod, jump + mod.displayName, i, 0, 0, mod.id);
            for (size_t s = 0; s < mod.sections.size(); ++s) {
                const auto& items = mod.sections[s].items;
                for (size_t j = 0; j < items.size(); ++j) {
                    const auto& setting = items[j];
                    if (setting.type != SettingType::Bool) continue;
                    auto& name = setting.label.empty() ? setting.key : setting.label;
                    add(Toggle, toggle + name + " - " + mod.displayName + states[setting.boolVal],
                        i, s, j, setting.key);
                }
            }
        }
    }

    std::vector<const Command*> Palette::Search(std::string_view query) const
    {
        const auto text = Fold(query);
        std::vector<std::string_view> terms;
        for (size_t i = 0; i < text.size();) {
            i = text.find_first_not_of(" \t", i);
            if (i == text.npos) break;
            auto end = text.find_first_of(" \t", i);
            terms.emplace_back(text.data() + i, std::min(end, text.size()) - i);
            i = end;
        }
        std::vector<const Command*> results;
        results.reserve(40);
        for (int pass = 0; pass < 2; ++pass) {
            for (size_t i = 0; i < normalized.size(); ++i) {
                const auto& haystack = normalized[i];
                bool match = true, fuzzy = false;
                for (auto term : terms) {
                    if (haystack.find(term) != text.npos) continue;
                    if (!pass || !Subsequence(haystack, term)) {
                        match = false;
                        break;
                    }
                    fuzzy = true;
                }
                if (match && fuzzy == (pass == 1)) results.push_back(&entries[i]);
                if (results.size() == 40) return results;
            }
        }
        return results;
    }
}
