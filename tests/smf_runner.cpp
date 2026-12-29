#include "SKSEAbi.h"
#include <Windows.h>
#include <bit>
#include <filesystem>
#include <cstdio>

int main()
{
    auto dir = std::filesystem::current_path();
    if (!SetEnvironmentVariableW(L"USERPROFILE", dir.c_str()) || !SetEnvironmentVariableW(L"LOCALAPPDATA", dir.c_str())) return 1;
    auto framework = LoadLibraryW((dir / "SKSEMenuFramework.dll").c_str());
    auto plugin = LoadLibraryW((dir / "../Release/AetheriumHub.dll").c_str());
    if (!framework || !plugin) return 2;
    using Load = bool (*)(const skse::SKSELoadInterface*);
    auto load = std::bit_cast<Load>(GetProcAddress(plugin, "SKSEPlugin_Load"));
    static skse::SKSEMessagingInterface bus{};
    static skse::SKSEMessagingInterface::EventCallback* listener{};
    bus.interfaceVersion = 2;
    bus.RegisterListener = [](uint32_t, const char*, auto* fn) -> bool { listener = fn; return true; };
    skse::SKSELoadInterface host{};
    host.GetPluginHandle = [] { return 12u; };
    host.QueryInterface = [](uint32_t id) -> void* { return id == 5 ? &bus : nullptr; };
    if (!load || !load(&host) || !listener) return 3;
    for (auto type : {0u, 1u, 8u}) {
        skse::SKSEMessagingInterface::Message msg{"SKSE",type,0,nullptr};
        listener(&msg);
    }
    auto frames = std::bit_cast<int(*)()>(GetProcAddress(framework, "TestFrames"));
    if (!frames) return 4;
    int result = frames();
    std::printf("Synthetic SMF host / upstream ImGui docking: %d\n",result);
    return result;
}
