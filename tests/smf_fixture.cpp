#include "imgui.h"
#include "frame_capture.h"
#include <atomic>
#include <cstdio>
#include <cstring>

namespace
{
    using Callback = void(__stdcall*)();
    struct Window
    {
        std::atomic<bool> open{false};
        std::atomic<bool> block{true};
    } floating;
    Callback hub{}, theme{}, overlay{};
}

extern "C" __declspec(dllexport) float GetMenuFrameworkVersion() { return 3.8f; }
extern "C" __declspec(dllexport) void AddSectionItem(const char* path, Callback callback)
{
    if (std::strstr(path, "Theme")) theme = callback;
    else hub = callback;
}
extern "C" __declspec(dllexport) Window* AddWindow(Callback callback)
{
    overlay = callback;
    return &floating;
}
extern "C" __declspec(dllexport) int TestFrames()
{
    if (!hub || !theme || !overlay) return 1;
    hub();
    theme();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    if (GetFileAttributesW(L"C:\\Windows\\Fonts\\segoeui.ttf") != INVALID_FILE_ATTRIBUTES)
        io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf", 18.0f);
    unsigned char* pixels{};
    int w{}, h{};
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    if (!pixels) return 2;
    for (int i = 0; i < 42; ++i) {
        io.DisplaySize = i >= 6 && i < 12 ? ImVec2(800,600) : ImVec2(1536,940);
        for (int start : {1, 14, 24}) {
            if (i != start && i != start + 1) continue;
            io.AddKeyEvent(ImGuiMod_Ctrl, i == start);
            io.AddKeyEvent(ImGuiKey_LeftCtrl, i == start);
            io.AddKeyEvent(ImGuiKey_K, i == start);
        }
        if (i == 3 || i == 4 || i == 21 || i == 22) io.AddKeyEvent(ImGuiKey_Escape, i == 3 || i == 21);
        if (i == 16 || i == 17) io.AddKeyEvent(ImGuiKey_DownArrow, i == 16);
        if (i == 18 || i == 19 || i == 28 || i == 29) io.AddKeyEvent(ImGuiKey_Enter, i == 18 || i == 28);
        if (i == 26) io.AddInputCharactersUTF8("Deutsch");
        if (i >= 32) {
            io.AddMousePosEvent(i < 35 ? 120.f : 410.f, i < 35 ? 154.f : 408.f);
            io.AddMouseButtonEvent(0,i == 33 || i == 36);
        }
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(16,16));
        ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x - 32, io.DisplaySize.y - 32));
        if (ImGui::Begin("Norphy     /     Aetherium Hub     /     Standalone preview with demo data",nullptr,ImGuiWindowFlags_NoCollapse)) {
            if (i == 5 || i == 8) theme();
            else hub();
        }
        ImGui::End();
        if (i >= 9 && i < 12) {
            floating.open = true;
            overlay();
        }
        if (i == 11) floating.open = false;
        ImGui::Render();
        if (i == 13 && !CaptureFrame("dashboard.png")) return 7;
        if (i == 15 && !CaptureFrame("palette.png")) return 7;
        if (i == 20 && !CaptureFrame("conflicts.png")) return 7;
        if (i == 23 && !CaptureFrame("hotkeys.png")) return 7;
        if (i == 7 && !CaptureFrame("narrow.png")) return 7;
        if (i == 31 && !CaptureFrame("language.png")) return 7;
        if (i == 39 && !CaptureFrame("mcm.png")) return 7;
        const bool modal = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
        if (i == 2 && !modal) return 5;
        if (i == 4 && modal) return 6;
        if (i == 20 && !modal) return 13;
        if (i == 23 && modal) return 14;
        if (!ImGui::GetDrawData() || ImGui::GetDrawData()->TotalVtxCount < 50) return 3;
        if (ImGui::GetStyle().WindowRounding != 4.0f) return 4;
        std::printf("frame %d: %d vertices\n", i, ImGui::GetDrawData()->TotalVtxCount);
    }
    ImGui::DestroyContext();
    return 0;
}
