#pragma once
#include "ConfigScanner.h"
#include <string_view>

namespace hub
{
    enum class CommandKind { Mod, Toggle, Theme, Language, Rescan, Resolve, AutoConfig, History, Export, Import, Diagnostics };
    struct Command
    {
        CommandKind kind;
        size_t index, section, item;
        std::string label;
    };

    class Palette
    {
    public:
        void Build(const std::vector<ModEntry>&);
        std::vector<const Command*> Search(std::string_view) const;
    private:
        std::vector<Command> entries;
        std::vector<std::string> normalized;
    };
}
