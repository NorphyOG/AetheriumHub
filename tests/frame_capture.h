#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "imgui.h"
#include <Windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace capture
{
    struct Apartment
    {
        HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); }
    };

    inline bool Save(const char* filename, UINT w, UINT h, std::vector<BYTE>& bgra)
    {
        using Microsoft::WRL::ComPtr;
        Apartment com;
        if (FAILED(com.result) && com.result != RPC_E_CHANGED_MODE) return false;
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        auto format = GUID_WICPixelFormat32bppBGRA;
        return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
            SUCCEEDED(factory->CreateStream(&stream)) &&
            SUCCEEDED(stream->InitializeFromFilename(std::filesystem::path(filename).c_str(), GENERIC_WRITE)) &&
            SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
            SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) &&
            SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
            SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(w, h)) &&
            SUCCEEDED(frame->SetPixelFormat(&format)) && format == GUID_WICPixelFormat32bppBGRA &&
            SUCCEEDED(frame->WritePixels(h, 4*w, static_cast<UINT>(bgra.size()), bgra.data())) &&
            SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
    }

    inline float Edge(ImVec2 a, ImVec2 b, ImVec2 p)
    {
        return (b.x-a.x)*(p.y-a.y) - (b.y-a.y)*(p.x-a.x);
    }

    inline bool Inside(float e, ImVec2 a, ImVec2 b)
    {
        return e > 0 || (e == 0 && (b.y < a.y || (b.y == a.y && b.x > a.x)));
    }

    struct Atlas
    {
        BYTE* pixels{};
        int w{}, h{};

        float Alpha(float u, float v) const
        {
            const float x = std::clamp(u*w - 0.5f, 0.f, float(w-1));
            const float y = std::clamp(v*h - 0.5f, 0.f, float(h-1));
            const int ix = int(x), iy = int(y);
            auto row = [&](int j) {
                const BYTE* start = pixels + 4*(j*w) + 3;
                return std::lerp(float(start[ix*4]), float(start[std::min(w-1, ix+1)*4]), x-ix);
            };
            return std::lerp(row(iy), row(std::min(h-1, iy+1)), y-iy) / 255.f;
        }
    };
}

inline bool CaptureFrame(const char* filename)
{
    using namespace capture;
    const auto* data = ImGui::GetDrawData();
    if (!data || !data->Valid || !filename) return false;
    const int w = int(data->DisplaySize.x * data->FramebufferScale.x);
    const int h = int(data->DisplaySize.y * data->FramebufferScale.y);
    if (w < 1 || h < 1 || w > 8192 || h > 8192) return false;
    Atlas atlas;
    auto* fonts = ImGui::GetIO().Fonts;
    fonts->GetTexDataAsRGBA32(&atlas.pixels, &atlas.w, &atlas.h);
    if (!atlas.pixels || !atlas.w || !atlas.h) return false;
    std::vector<BYTE> image(w*h*4);
    for (int i = 0; i < w*h*4; i += 4) {
        image[i] = 23;
        image[i+1] = 17;
        image[i+2] = 14;
        image[i+3] = 255;
    }
    auto sx = [&](float x) { return (x - data->DisplayPos.x) * data->FramebufferScale.x; };
    auto sy = [&](float y) { return (y - data->DisplayPos.y) * data->FramebufferScale.y; };
    for (const auto* list : data->CmdLists) {
        for (const auto& cmd : list->CmdBuffer) {
            if (cmd.UserCallback == ImDrawCallback_ResetRenderState) continue;
            if (cmd.UserCallback || cmd.GetTexID() != fonts->TexID || cmd.ElemCount % 3) return false;
            const auto clip = cmd.ClipRect;
            const int l = std::max(0, int(sx(clip.x))), r = std::min(w, int(sx(clip.z)));
            const int t = std::max(0, int(sy(clip.y))), btm = std::min(h, int(sy(clip.w)));
            auto get = [&](unsigned i) {
                auto vertex = list->VtxBuffer[cmd.VtxOffset + list->IdxBuffer[cmd.IdxOffset + i]];
                vertex.pos = {sx(vertex.pos.x), sy(vertex.pos.y)};
                return vertex;
            };
            for (unsigned i = 0; i < cmd.ElemCount; i += 3) {
                auto a = get(i), b = get(i+1), c = get(i+2);
                float area = Edge(a.pos, b.pos, c.pos);
                if (area == 0) continue;
                if (area < 0) {
                    std::swap(b,c);
                    area = -area;
                }
                const int startX = std::max(l, int(std::floor(std::min({a.pos.x,b.pos.x,c.pos.x}))));
                const int startY = std::max(t, int(std::floor(std::min({a.pos.y,b.pos.y,c.pos.y}))));
                const int endX = std::min(r, int(std::ceil(std::max({a.pos.x,b.pos.x,c.pos.x}))));
                const int endY = std::min(btm, int(std::ceil(std::max({a.pos.y,b.pos.y,c.pos.y}))));
                for (int y = startY; y < endY; ++y) {
                    for (int x = startX; x < endX; ++x) {
                        const ImVec2 p(x+0.5f,y+0.5f);
                        const float ea = Edge(b.pos,c.pos,p), eb = Edge(c.pos,a.pos,p), ec = Edge(a.pos,b.pos,p);
                        if (!Inside(ea,b.pos,c.pos) || !Inside(eb,c.pos,a.pos) || !Inside(ec,a.pos,b.pos)) continue;
                        auto mix = [&](float u, float v, float z) { return (ea*u + eb*v + ec*z) / area; };
                        auto color = [&](int shift) {
                            return mix(float((a.col >> shift)&255),float((b.col >> shift)&255),float((c.col >> shift)&255));
                        };
                        const float alpha = atlas.Alpha(mix(a.uv.x,b.uv.x,c.uv.x),mix(a.uv.y,b.uv.y,c.uv.y)) * color(IM_COL32_A_SHIFT) / 255.f;
                        auto* pixel = &image[4*(y*w+x)];
                        for (const int shift : {IM_COL32_B_SHIFT,IM_COL32_G_SHIFT,IM_COL32_R_SHIFT}) {
                            *pixel = static_cast<BYTE>(std::clamp(std::lerp(float(*pixel),color(shift),alpha)+0.5f,0.f,255.f));
                            ++pixel;
                        }
                    }
                }
            }
        }
    }
    return Save(filename,w,h,image);
}
