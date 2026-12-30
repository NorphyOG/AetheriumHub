#include "SKSEAbi.h"
#include "DialogSummary.h"
#include "SMFBridge.h"
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <bit>

namespace
{
    skse::SKSEMessagingInterface bus{};
    skse::SKSEMessagingInterface::EventCallback* listener = nullptr;
    uint32_t query = 0;
    void Require(bool ok, const char* message)
    {
        if (!ok) throw std::runtime_error(message);
    }
}

void TestHost(const std::filesystem::path& fixture)
{
    hub::DialogSummary summary;
    for (auto line : {"AetheriumHub:dialog:bindings:1", "AetheriumHub:dialog:standard:2", "AetheriumHub:dialog:arcane:0", "AetheriumHub:dialog:standard:1x", "AetheriumHub:dialog:other:2"}) summary.Accept(line);
    Require(summary.messages == 2 && summary.bindings == 1 && summary.choices == 1, "Dialog categories and invalid markers");
    auto& api = smf::GetAPI();
    api.ready = true;
    api.GetMenuFrameworkVersion = [] { return 3.8f; };
    api.igGetVersion = [] { return "1.90.8"; };
    api.igGetCurrentContext = []() -> ImGuiContext* { return nullptr; };
    api.igGetStyle = []() -> ImGuiStyle* { std::terminate(); };
    api.igGetStyleColorVec4 = [](ImGuiCol) -> const ImVec4* { std::terminate(); };
    Require(!smf::CanRender() && !smf::GetStyle(), "Null ImGui context");
    api.igGetVersion = [] { return "1.91.0"; };
    Require(!smf::Compatible(api), "Incompatible ImGui version");
    api.igGetVersion = [] { return "1.90.8"; };
    api.GetMenuFrameworkVersion = [] { return 3.7f; };
    Require(!smf::Compatible(api), "Unknown SMF layout");
    api = {};
    Require(SetEnvironmentVariableW(L"USERPROFILE", fixture.c_str()) != 0, "Isolate host profile");
    Require(SetEnvironmentVariableW(L"LOCALAPPDATA", fixture.c_str()) != 0, "Isolate host app data");
    auto file = std::filesystem::current_path() / "build/Release/AetheriumHub.dll";
    HMODULE dll = LoadLibraryExW(file.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    Require(dll != nullptr, "Load release DLL");
    const auto* metadata = std::bit_cast<const skse::SKSEPluginVersionData*>(GetProcAddress(dll, "SKSEPlugin_Version"));
    Require(metadata && metadata->pluginVersion == 0x03090000 && std::strcmp(metadata->author, "Norphy") == 0, "Verify Norphy release metadata");
    using Load = bool (*)(const skse::SKSELoadInterface*);
    auto load = std::bit_cast<Load>(GetProcAddress(dll, "SKSEPlugin_Load"));
    Require(load && !load(nullptr), "Reject null SKSE host");
    skse::SKSELoadInterface host{};
    host.QueryInterface = [](uint32_t id) -> void* { query = id; return id == 5 ? &bus : nullptr; };
    host.GetPluginHandle = [] { return UINT32_MAX; };
    Require(!load(&host) && !query, "Reject invalid plugin handle");
    host.GetPluginHandle = [] { return 37u; };
    bus.RegisterListener = [](uint32_t handle, const char* sender, skse::SKSEMessagingInterface::EventCallback* fn) {
        if (handle != 37 || std::strcmp(sender, "SKSE") != 0 || !fn) return false;
        listener = fn;
        return true;
    };
    bus.interfaceVersion = 1;
    Require(!load(&host) && query == 5 && !listener, "Reject incompatible messaging interface");
    bus.interfaceVersion = 2;
    Require(load(&host) && query == 5 && listener, "Register with SKSE messaging interface 5");
    for (auto type : {0u, 1u, 8u}) {
        skse::SKSEMessagingInterface::Message message{"SKSE", type, 0, nullptr};
        listener(&message);
    }
    listener = nullptr;
    Require(FreeLibrary(dll) != 0, "Unload release DLL");
    std::cout << "[PASS] DLL synthetic SKSE host, messaging 5, no SMF, context and version guards\n";
}
