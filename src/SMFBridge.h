#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#	define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <windows.h>

#include <cstdarg>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

// Use Dear ImGui v1.90.8 header strictly for struct layouts and enums.
// No C++ ImGui functions are linked; all calls go through SKSEMenuFramework.dll exports.
#ifdef IMGUI_API
#	undef IMGUI_API
#endif
#define IMGUI_API
#include "../third_party/imgui_docking/imgui.h"

namespace smf
{
	using RenderCallback = void(__stdcall*)();

	// SKSEMenuFramework 3.8 exports
	using FnAddSectionItem = void(__cdecl*)(const char* path, RenderCallback fn);
	struct WindowInterface
	{
		std::atomic<bool> IsOpen{false};
		std::atomic<bool> BlockUserInput{true};
	};
	using FnAddWindow = WindowInterface*(__cdecl*)(RenderCallback fn);
	using FnGetMenuFrameworkVersion = float(__cdecl*)();
	using FnOpenMainMenu = bool(__cdecl*)();
	using FnCloseMainMenu = bool(__cdecl*)();

	// cimgui (Dear ImGui 1.90.8) exports verified against SKSEMenuFramework.dll
	// Win64 ABI note: ImVec2 (8 bytes) is passed by value in a GPR;
	// ImVec4 (16 bytes) / const ImVec4& is passed by pointer in a GPR.
	using FnGetStyle = ImGuiStyle*(__cdecl*)();
	using FnBegin = bool(__cdecl*)(const char* name, bool* p_open, ImGuiWindowFlags flags);
	using FnEnd = void(__cdecl*)();
	using FnBeginChildStr = bool(__cdecl*)(const char* str_id, ImVec2 size, ImGuiChildFlags child_flags, ImGuiWindowFlags window_flags);
	using FnEndChild = void(__cdecl*)();
	using FnBeginTabBar = bool(__cdecl*)(const char* str_id, ImGuiTabBarFlags flags);
	using FnEndTabBar = void(__cdecl*)();
	using FnBeginTabItem = bool(__cdecl*)(const char* label, bool* p_open, ImGuiTabItemFlags flags);
	using FnEndTabItem = void(__cdecl*)();
	using FnButton = bool(__cdecl*)(const char* label, ImVec2 size);
	using FnCheckbox = bool(__cdecl*)(const char* label, bool* v);
	using FnSliderFloat = bool(__cdecl*)(const char* label, float* v, float v_min, float v_max, const char* format, ImGuiSliderFlags flags);
	using FnSliderInt = bool(__cdecl*)(const char* label, int* v, int v_min, int v_max, const char* format, ImGuiSliderFlags flags);
	using FnInputText = bool(__cdecl*)(const char* label, char* buf, std::size_t buf_size, ImGuiInputTextFlags flags, ImGuiInputTextCallback callback, void* user_data);
	using FnInputTextWithHint = bool(__cdecl*)(const char* label, const char* hint, char* buf, std::size_t buf_size, ImGuiInputTextFlags flags, ImGuiInputTextCallback callback, void* user_data);
	using FnComboStr = bool(__cdecl*)(const char* label, int* current_item, const char* items_separated_by_zeros, int popup_max_height_in_items);
	using FnColorEdit4 = bool(__cdecl*)(const char* label, float col[4], ImGuiColorEditFlags flags);
	using FnText = void(__cdecl*)(const char* fmt, ...);
	using FnTextColored = void(__cdecl*)(ImVec4 col, const char* fmt, ...);
	using FnTextWrapped = void(__cdecl*)(const char* fmt, ...);
	using FnSeparator = void(__cdecl*)();
	using FnSeparatorText = void(__cdecl*)(const char* label);
	using FnSameLine = void(__cdecl*)(float offset_from_start_x, float spacing);
	using FnSpacing = void(__cdecl*)();
	using FnDummy = void(__cdecl*)(ImVec2 size);
	using FnPushStyleColorVec4 = void(__cdecl*)(ImGuiCol idx, ImVec4 col);
	using FnPopStyleColor = void(__cdecl*)(int count);
	using FnPushStyleVarFloat = void(__cdecl*)(ImGuiStyleVar idx, float val);
	using FnPushStyleVarVec2 = void(__cdecl*)(ImGuiStyleVar idx, ImVec2 val);
	using FnPopStyleVar = void(__cdecl*)(int count);
	using FnSetNextWindowPos = void(__cdecl*)(ImVec2 pos, ImGuiCond cond, ImVec2 pivot);
	using FnSetNextWindowSize = void(__cdecl*)(ImVec2 size, ImGuiCond cond);
	using FnGetMainViewport = ImGuiViewport*(__cdecl*)();
	using FnIsItemHovered = bool(__cdecl*)(ImGuiHoveredFlags flags);
	using FnSetTooltip = void(__cdecl*)(const char* fmt, ...);
	using FnPushIDStr = void(__cdecl*)(const char* str_id);
	using FnPopID = void(__cdecl*)();

	// v2.0 cimgui exports verified via dumpbin /EXPORTS & /DISASM on SKSEMenuFramework.dll
	// ImVec2-returning cimgui wrappers use non-UDT out-pointer ABI: void(ImVec2* pOut).
	using FnDrawListAddRectFilled = void(__cdecl*)(ImDrawList* self, ImVec2 p_min, ImVec2 p_max, ImU32 col, float rounding, ImDrawFlags flags);
	using FnDrawListAddRect = void(__cdecl*)(ImDrawList* self, ImVec2 p_min, ImVec2 p_max, ImU32 col, float rounding, ImDrawFlags flags, float thickness);
	using FnDrawListAddCircleFilled = void(__cdecl*)(ImDrawList* self, ImVec2 center, float radius, ImU32 col, int num_segments);
	using FnDrawListAddCircle = void(__cdecl*)(ImDrawList* self, ImVec2 center, float radius, ImU32 col, int num_segments, float thickness);
	using FnDrawListAddTriangleFilled = void(__cdecl*)(ImDrawList* self, ImVec2 p1, ImVec2 p2, ImVec2 p3, ImU32 col);
	using FnDrawListAddLine = void(__cdecl*)(ImDrawList* self, ImVec2 p1, ImVec2 p2, ImU32 col, float thickness);
	using FnGetWindowDrawList = ImDrawList*(__cdecl*)();
	using FnGetCursorScreenPos = void(__cdecl*)(ImVec2* pOut);
	using FnGetContentRegionAvail = void(__cdecl*)(ImVec2* pOut);
	using FnGetCursorPos = void(__cdecl*)(ImVec2* pOut);
	using FnSetCursorPos = void(__cdecl*)(ImVec2 local_pos);
	using FnInvisibleButton = bool(__cdecl*)(const char* str_id, ImVec2 size, ImGuiButtonFlags flags);
	using FnSelectableBool = bool(__cdecl*)(const char* label, bool selected, ImGuiSelectableFlags flags, ImVec2 size);
	using FnCollapsingHeaderTreeNodeFlags = bool(__cdecl*)(const char* label, ImGuiTreeNodeFlags flags);
	using FnProgressBar = void(__cdecl*)(float fraction, ImVec2 size_arg, const char* overlay);
	using FnIsItemClicked = bool(__cdecl*)(ImGuiMouseButton mouse_button);
	using FnGetScrollY = float(__cdecl*)();
	using FnGetWindowHeight = float(__cdecl*)();

	struct API
	{
		void (__cdecl* titleText)(ImDrawList*, const ImFont*, float, ImVec2, ImU32, const char*, const char*, float, const ImVec4*) = nullptr;
        void (__cdecl* measure)(ImVec2*, const char*, const char*, bool, float) = nullptr;
        void (__cdecl* drawText)(ImDrawList*, ImVec2, ImU32, const char*, const char*) = nullptr;
		const char* (__cdecl* igGetVersion)() = nullptr;
		ImGuiContext* (__cdecl* igGetCurrentContext)() = nullptr;
		const ImVec4* (__cdecl* igGetStyleColorVec4)(ImGuiCol) = nullptr;
		bool (__cdecl* igIsKeyPressed)(ImGuiKey, bool) = nullptr;
		bool (__cdecl* igIsKeyDown)(ImGuiKey) = nullptr;
		void (__cdecl* igOpenPopup)(const char*, ImGuiPopupFlags) = nullptr;
		bool (__cdecl* igBeginPopupModal)(const char*, bool*, ImGuiWindowFlags) = nullptr;
		void (__cdecl* igCloseCurrentPopup)() = nullptr;
		void (__cdecl* igEndPopup)() = nullptr;
		void (__cdecl* igSetKeyboardFocusHere)(int) = nullptr;
		void (__cdecl* igSetNextItemWidth)(float) = nullptr;
		void (__cdecl* igSetScrollHereY)(float) = nullptr;
		int (__cdecl* igGetFrameCount)() = nullptr;
		bool (__cdecl* igBeginTable)(const char*, int, ImGuiTableFlags, ImVec2, float) = nullptr;
		bool (__cdecl* igTableNextColumn)() = nullptr;
		void (__cdecl* igEndTable)() = nullptr;
		bool ready = false;
		HMODULE module = nullptr;

		FnAddSectionItem AddSectionItem = nullptr;
		FnAddWindow AddWindow = nullptr;
		FnGetMenuFrameworkVersion GetMenuFrameworkVersion = nullptr;
		FnOpenMainMenu OpenMainMenu = nullptr;
		FnCloseMainMenu CloseMainMenu = nullptr;

		FnGetStyle igGetStyle = nullptr;
		FnBegin igBegin = nullptr;
		FnEnd igEnd = nullptr;
		FnBeginChildStr igBeginChild_Str = nullptr;
		FnEndChild igEndChild = nullptr;
		FnBeginTabBar igBeginTabBar = nullptr;
		FnEndTabBar igEndTabBar = nullptr;
		FnBeginTabItem igBeginTabItem = nullptr;
		FnEndTabItem igEndTabItem = nullptr;
		FnButton igButton = nullptr;
		FnCheckbox igCheckbox = nullptr;
		FnSliderFloat igSliderFloat = nullptr;
		FnSliderInt igSliderInt = nullptr;
		FnInputText igInputText = nullptr;
		FnInputTextWithHint igInputTextWithHint = nullptr;
		FnComboStr igCombo_Str = nullptr;
		FnColorEdit4 igColorEdit4 = nullptr;
		FnText igText = nullptr;
		FnTextColored igTextColored = nullptr;
		FnTextWrapped igTextWrapped = nullptr;
		FnSeparator igSeparator = nullptr;
		FnSeparatorText igSeparatorText = nullptr;
		FnSameLine igSameLine = nullptr;
		FnSpacing igSpacing = nullptr;
		FnDummy igDummy = nullptr;
		FnPushStyleColorVec4 igPushStyleColor_Vec4 = nullptr;
		FnPopStyleColor igPopStyleColor = nullptr;
		FnPushStyleVarFloat igPushStyleVar_Float = nullptr;
		FnPushStyleVarVec2 igPushStyleVar_Vec2 = nullptr;
		FnPopStyleVar igPopStyleVar = nullptr;
		FnSetNextWindowPos igSetNextWindowPos = nullptr;
		FnSetNextWindowSize igSetNextWindowSize = nullptr;
		FnGetMainViewport igGetMainViewport = nullptr;
		FnIsItemHovered igIsItemHovered = nullptr;
		FnSetTooltip igSetTooltip = nullptr;
		FnPushIDStr igPushID_Str = nullptr;
		FnPopID igPopID = nullptr;

		// v2.0 draw-list & layout exports
		FnDrawListAddRectFilled ImDrawList_AddRectFilled = nullptr;
		FnDrawListAddRect ImDrawList_AddRect = nullptr;
		FnDrawListAddCircleFilled ImDrawList_AddCircleFilled = nullptr;
		FnDrawListAddCircle ImDrawList_AddCircle = nullptr;
		FnDrawListAddTriangleFilled ImDrawList_AddTriangleFilled = nullptr;
		FnDrawListAddLine ImDrawList_AddLine = nullptr;
		FnGetWindowDrawList igGetWindowDrawList = nullptr;
		FnGetCursorScreenPos igGetCursorScreenPos = nullptr;
		FnGetContentRegionAvail igGetContentRegionAvail = nullptr;
		FnGetCursorPos igGetCursorPos = nullptr;
		FnSetCursorPos igSetCursorPos = nullptr;
		FnInvisibleButton igInvisibleButton = nullptr;
		FnSelectableBool igSelectable_Bool = nullptr;
		FnCollapsingHeaderTreeNodeFlags igCollapsingHeader_TreeNodeFlags = nullptr;
		FnProgressBar igProgressBar = nullptr;
		FnIsItemClicked igIsItemClicked = nullptr;

		// Optional v2.2 viewport culling exports (not required for api.ready)
		FnGetScrollY igGetScrollY = nullptr;
		FnGetWindowHeight igGetWindowHeight = nullptr;
	};

	inline API& GetAPI() noexcept
	{
		static API api{};
		return api;
	}

	
	inline bool ModalReady() noexcept
	{
		auto& api = GetAPI();
		return api.igIsKeyPressed && api.igIsKeyDown && api.igOpenPopup &&
			api.igBeginPopupModal && api.igCloseCurrentPopup && api.igEndPopup &&
			api.igSetKeyboardFocusHere;
	}

	inline bool Pressed(ImGuiKey key, bool repeat = false) noexcept
	{
		return GetAPI().igIsKeyPressed && GetAPI().igIsKeyPressed(key, repeat);
	}

	inline bool IsReady() noexcept
	{
		return GetAPI().ready;
	}

	inline bool Compatible(const API& api) noexcept
	{
		const char* version = api.igGetVersion ? api.igGetVersion() : nullptr;
		return version && std::strcmp(version, IMGUI_VERSION) == 0 && api.igGetCurrentContext &&
			api.GetMenuFrameworkVersion && api.GetMenuFrameworkVersion() == 3.8f;
	}

	inline bool CanRender() noexcept
	{
		const auto& api = GetAPI();
		if (!api.ready || !Compatible(api) || !api.igGetCurrentContext() || !api.igGetStyle ||
			!api.igGetStyleColorVec4) return false;
		const auto* style = api.igGetStyle();
		return style && api.igGetStyleColorVec4(ImGuiCol_Text) == &style->Colors[ImGuiCol_Text];
	}

	namespace detail
	{
		template <typename T>
		inline bool Resolve(HMODULE a_mod, const char* a_name, T& a_out) noexcept
		{
			a_out = reinterpret_cast<T>(::GetProcAddress(a_mod, a_name));
			return a_out != nullptr;
		}

		inline std::string FormatV(const char* a_fmt, va_list a_args)
		{
			if (!a_fmt) {
				return {};
			}
			va_list copy;
			va_copy(copy, a_args);
			const int needed = std::vsnprintf(nullptr, 0, a_fmt, copy);
			va_end(copy);
			if (needed <= 0) {
				return {};
			}
			std::string out(static_cast<std::size_t>(needed) + 1, '\0');
			std::vsnprintf(out.data(), out.size(), a_fmt, a_args);
			out.pop_back();
			return out;
		}
	}  // namespace detail

	inline bool Init() noexcept
	{
		API& api = GetAPI();
		if (api.ready) {
			return true;
		}

		HMODULE mod = ::GetModuleHandleW(L"SKSEMenuFramework.dll");
		if (!mod) {
			return false;
		}
		api = {};
		api.module = mod;
		if (!detail::Resolve(mod, "igGetVersion", api.igGetVersion) ||
			!detail::Resolve(mod, "igGetCurrentContext", api.igGetCurrentContext) ||
			!detail::Resolve(mod, "igGetStyleColorVec4", api.igGetStyleColorVec4) ||
			!::GetProcAddress(mod, "igDockSpace")) return false;

		bool ok = true;
		// SKSEMenuFramework exports
		ok &= detail::Resolve(mod, "AddSectionItem", api.AddSectionItem);
		ok &= detail::Resolve(mod, "AddWindow", api.AddWindow);
		ok &= detail::Resolve(mod, "GetMenuFrameworkVersion", api.GetMenuFrameworkVersion);
		if (!ok || !Compatible(api)) return false;
		// Optional menu open/close helpers (present on SMF 3.8+)
		detail::Resolve(mod, "OpenMainMenu", api.OpenMainMenu);
		detail::Resolve(mod, "CloseMainMenu", api.CloseMainMenu);

		// cimgui exports
		detail::Resolve(mod, "igIsKeyPressed_Bool", api.igIsKeyPressed);
		detail::Resolve(mod, "igIsKeyDown_Nil", api.igIsKeyDown);
		detail::Resolve(mod, "igOpenPopup_Str", api.igOpenPopup);
		detail::Resolve(mod, "igBeginPopupModal", api.igBeginPopupModal);
		detail::Resolve(mod, "igCloseCurrentPopup", api.igCloseCurrentPopup);
		detail::Resolve(mod, "igEndPopup", api.igEndPopup);
		detail::Resolve(mod, "igSetKeyboardFocusHere", api.igSetKeyboardFocusHere);
		detail::Resolve(mod, "igSetNextItemWidth", api.igSetNextItemWidth);
		detail::Resolve(mod, "igSetScrollHereY", api.igSetScrollHereY);
		detail::Resolve(mod, "igGetFrameCount", api.igGetFrameCount);
		detail::Resolve(mod, "igBeginTable", api.igBeginTable);
		detail::Resolve(mod, "igTableNextColumn", api.igTableNextColumn);
		detail::Resolve(mod, "igEndTable", api.igEndTable);
		ok &= detail::Resolve(mod, "igGetStyle", api.igGetStyle);
		ok &= detail::Resolve(mod, "igBegin", api.igBegin);
		ok &= detail::Resolve(mod, "igEnd", api.igEnd);
		ok &= detail::Resolve(mod, "igBeginChild_Str", api.igBeginChild_Str);
		ok &= detail::Resolve(mod, "igEndChild", api.igEndChild);
		ok &= detail::Resolve(mod, "igBeginTabBar", api.igBeginTabBar);
		ok &= detail::Resolve(mod, "igEndTabBar", api.igEndTabBar);
		ok &= detail::Resolve(mod, "igBeginTabItem", api.igBeginTabItem);
		ok &= detail::Resolve(mod, "igEndTabItem", api.igEndTabItem);
		ok &= detail::Resolve(mod, "igButton", api.igButton);
		ok &= detail::Resolve(mod, "igCheckbox", api.igCheckbox);
		ok &= detail::Resolve(mod, "igSliderFloat", api.igSliderFloat);
		ok &= detail::Resolve(mod, "igSliderInt", api.igSliderInt);
		ok &= detail::Resolve(mod, "igInputText", api.igInputText);
		ok &= detail::Resolve(mod, "igInputTextWithHint", api.igInputTextWithHint);
		ok &= detail::Resolve(mod, "igCombo_Str", api.igCombo_Str);
		ok &= detail::Resolve(mod, "igColorEdit4", api.igColorEdit4);
		ok &= detail::Resolve(mod, "igText", api.igText);
		ok &= detail::Resolve(mod, "igTextColored", api.igTextColored);
		ok &= detail::Resolve(mod, "igTextWrapped", api.igTextWrapped);
		ok &= detail::Resolve(mod, "igSeparator", api.igSeparator);
		ok &= detail::Resolve(mod, "igSeparatorText", api.igSeparatorText);
		ok &= detail::Resolve(mod, "igSameLine", api.igSameLine);
		ok &= detail::Resolve(mod, "igSpacing", api.igSpacing);
		ok &= detail::Resolve(mod, "igDummy", api.igDummy);
		ok &= detail::Resolve(mod, "igPushStyleColor_Vec4", api.igPushStyleColor_Vec4);
		ok &= detail::Resolve(mod, "igPopStyleColor", api.igPopStyleColor);
		ok &= detail::Resolve(mod, "igPushStyleVar_Float", api.igPushStyleVar_Float);
		ok &= detail::Resolve(mod, "igPushStyleVar_Vec2", api.igPushStyleVar_Vec2);
		ok &= detail::Resolve(mod, "igPopStyleVar", api.igPopStyleVar);
		ok &= detail::Resolve(mod, "igSetNextWindowPos", api.igSetNextWindowPos);
		ok &= detail::Resolve(mod, "igSetNextWindowSize", api.igSetNextWindowSize);
		ok &= detail::Resolve(mod, "igGetMainViewport", api.igGetMainViewport);
		ok &= detail::Resolve(mod, "igIsItemHovered", api.igIsItemHovered);
		ok &= detail::Resolve(mod, "igSetTooltip", api.igSetTooltip);
		ok &= detail::Resolve(mod, "igPushID_Str", api.igPushID_Str);
		ok &= detail::Resolve(mod, "igPopID", api.igPopID);

		// v2.0 cimgui draw-list & layout exports
		ok &= detail::Resolve(mod, "ImDrawList_AddRectFilled", api.ImDrawList_AddRectFilled);
		ok &= detail::Resolve(mod, "ImDrawList_AddRect", api.ImDrawList_AddRect);
		ok &= detail::Resolve(mod, "ImDrawList_AddCircleFilled", api.ImDrawList_AddCircleFilled);
		ok &= detail::Resolve(mod, "ImDrawList_AddCircle", api.ImDrawList_AddCircle);
		ok &= detail::Resolve(mod, "ImDrawList_AddTriangleFilled", api.ImDrawList_AddTriangleFilled);
		ok &= detail::Resolve(mod, "ImDrawList_AddLine", api.ImDrawList_AddLine);
		detail::Resolve(mod, "ImDrawList_AddText_FontPtr", api.titleText);
        detail::Resolve(mod, "igCalcTextSize", api.measure);
        ok &= detail::Resolve(mod, "ImDrawList_AddText_Vec2", api.drawText);
		ok &= detail::Resolve(mod, "igGetWindowDrawList", api.igGetWindowDrawList);
		ok &= detail::Resolve(mod, "igGetCursorScreenPos", api.igGetCursorScreenPos);
		ok &= detail::Resolve(mod, "igGetContentRegionAvail", api.igGetContentRegionAvail);
		ok &= detail::Resolve(mod, "igGetCursorPos", api.igGetCursorPos);
		ok &= detail::Resolve(mod, "igSetCursorPos", api.igSetCursorPos);
		ok &= detail::Resolve(mod, "igInvisibleButton", api.igInvisibleButton);
		ok &= detail::Resolve(mod, "igSelectable_Bool", api.igSelectable_Bool);
		ok &= detail::Resolve(mod, "igCollapsingHeader_TreeNodeFlags", api.igCollapsingHeader_TreeNodeFlags);
		ok &= detail::Resolve(mod, "igProgressBar", api.igProgressBar);
		ok &= detail::Resolve(mod, "igIsItemClicked", api.igIsItemClicked);

		// Optional scroll/viewport queries for O(visible) row culling at 2,000+ mods
		detail::Resolve(mod, "igGetScrollY", api.igGetScrollY);
		detail::Resolve(mod, "igGetWindowHeight", api.igGetWindowHeight);

		api.ready = ok;
		return ok;
	}

	// Null-safe SKSEMenuFramework wrappers
	inline void AddSectionItem(const char* a_path, RenderCallback a_fn)
	{
		if (auto fn = GetAPI().AddSectionItem; fn && a_path && a_fn) {
			fn(a_path, a_fn);
		}
	}

	inline WindowInterface* AddWindow(RenderCallback a_fn)
	{
		if (auto fn = GetAPI().AddWindow; fn && a_fn) {
			return fn(a_fn);
		}
		return nullptr;
	}

	inline float GetMenuFrameworkVersion()
	{
		if (auto fn = GetAPI().GetMenuFrameworkVersion) {
			return fn();
		}
		return 0.0f;
	}

	// Null-safe Dear ImGui 1.90.8 (cimgui) wrappers
	inline ImGuiStyle* GetStyle()
	{
		if (auto fn = GetAPI().igGetStyle; fn && CanRender()) {
			return fn();
		}
		return nullptr;
	}

	inline bool Begin(const char* a_name, bool* a_open = nullptr, ImGuiWindowFlags a_flags = 0)
	{
		if (auto fn = GetAPI().igBegin; fn && a_name) {
			return fn(a_name, a_open, a_flags);
		}
		return false;
	}

	inline void End()
	{
		if (auto fn = GetAPI().igEnd) {
			fn();
		}
	}

	inline bool BeginChild(const char* a_strId, ImVec2 a_size = ImVec2(0.0f, 0.0f), ImGuiChildFlags a_childFlags = 0, ImGuiWindowFlags a_windowFlags = 0)
	{
		if (auto fn = GetAPI().igBeginChild_Str; fn && a_strId) {
			return fn(a_strId, a_size, a_childFlags, a_windowFlags);
		}
		return false;
	}

	inline void EndChild()
	{
		if (auto fn = GetAPI().igEndChild) {
			fn();
		}
	}

	inline bool BeginTabBar(const char* a_strId, ImGuiTabBarFlags a_flags = 0)
	{
		if (auto fn = GetAPI().igBeginTabBar; fn && a_strId) {
			return fn(a_strId, a_flags);
		}
		return false;
	}

	inline void EndTabBar()
	{
		if (auto fn = GetAPI().igEndTabBar) {
			fn();
		}
	}

	inline bool BeginTabItem(const char* a_label, bool* a_open = nullptr, ImGuiTabItemFlags a_flags = 0)
	{
		if (auto fn = GetAPI().igBeginTabItem; fn && a_label) {
			return fn(a_label, a_open, a_flags);
		}
		return false;
	}

	inline void EndTabItem()
	{
		if (auto fn = GetAPI().igEndTabItem) {
			fn();
		}
	}

	inline bool Button(const char* a_label, ImVec2 a_size = ImVec2(0.0f, 0.0f))
	{
		if (auto fn = GetAPI().igButton; fn && a_label) {
			return fn(a_label, a_size);
		}
		return false;
	}

	inline bool Checkbox(const char* a_label, bool* a_v)
	{
		if (auto fn = GetAPI().igCheckbox; fn && a_label && a_v) {
			return fn(a_label, a_v);
		}
		return false;
	}

	inline bool SliderFloat(const char* a_label, float* a_v, float a_min, float a_max, const char* a_format = "%.3f", ImGuiSliderFlags a_flags = 0)
	{
		if (auto fn = GetAPI().igSliderFloat; fn && a_label && a_v) {
			return fn(a_label, a_v, a_min, a_max, a_format, a_flags);
		}
		return false;
	}

	inline bool SliderInt(const char* a_label, int* a_v, int a_min, int a_max, const char* a_format = "%d", ImGuiSliderFlags a_flags = 0)
	{
		if (auto fn = GetAPI().igSliderInt; fn && a_label && a_v) {
			return fn(a_label, a_v, a_min, a_max, a_format, a_flags);
		}
		return false;
	}

	inline bool InputText(const char* a_label, char* a_buf, std::size_t a_bufSize, ImGuiInputTextFlags a_flags = 0, ImGuiInputTextCallback a_callback = nullptr, void* a_userData = nullptr)
	{
		if (auto fn = GetAPI().igInputText; fn && a_label && a_buf && a_bufSize > 0) {
			return fn(a_label, a_buf, a_bufSize, a_flags, a_callback, a_userData);
		}
		return false;
	}

	inline bool InputTextWithHint(const char* a_label, const char* a_hint, char* a_buf, std::size_t a_bufSize, ImGuiInputTextFlags a_flags = 0, ImGuiInputTextCallback a_callback = nullptr, void* a_userData = nullptr)
	{
		if (auto fn = GetAPI().igInputTextWithHint; fn && a_label && a_buf && a_bufSize > 0) {
			return fn(a_label, a_hint, a_buf, a_bufSize, a_flags, a_callback, a_userData);
		}
		return false;
	}

	inline bool Combo(const char* a_label, int* a_currentItem, const char* a_itemsSeparatedByZeros, int a_popupMaxHeightInItems = -1)
	{
		if (auto fn = GetAPI().igCombo_Str; fn && a_label && a_currentItem && a_itemsSeparatedByZeros) {
			return fn(a_label, a_currentItem, a_itemsSeparatedByZeros, a_popupMaxHeightInItems);
		}
		return false;
	}

	inline bool ColorEdit4(const char* a_label, float a_col[4], ImGuiColorEditFlags a_flags = 0)
	{
		if (auto fn = GetAPI().igColorEdit4; fn && a_label && a_col) {
			return fn(a_label, a_col, a_flags);
		}
		return false;
	}

	inline void Text(const char* a_fmt, ...)
	{
		auto fn = GetAPI().igText;
		if (!fn || !a_fmt) {
			return;
		}
		va_list args;
		va_start(args, a_fmt);
		const std::string text = detail::FormatV(a_fmt, args);
		va_end(args);
		fn("%s", text.c_str());
	}

	inline void TextUnformatted(const char* a_text)
	{
		if (auto fn = GetAPI().igText; fn && a_text) {
			fn("%s", a_text);
		}
	}

	inline void TextColored(const ImVec4& a_col, const char* a_fmt, ...)
	{
		auto fn = GetAPI().igTextColored;
		if (!fn || !a_fmt) {
			return;
		}
		va_list args;
		va_start(args, a_fmt);
		const std::string text = detail::FormatV(a_fmt, args);
		va_end(args);
		fn(a_col, "%s", text.c_str());
	}

	inline void TextWrapped(const char* a_fmt, ...)
	{
		auto fn = GetAPI().igTextWrapped;
		if (!fn || !a_fmt) {
			return;
		}
		va_list args;
		va_start(args, a_fmt);
		const std::string text = detail::FormatV(a_fmt, args);
		va_end(args);
		fn("%s", text.c_str());
	}

	inline void Separator()
	{
		if (auto fn = GetAPI().igSeparator) {
			fn();
		}
	}

	inline void SeparatorText(const char* a_label)
	{
		if (auto fn = GetAPI().igSeparatorText; fn && a_label) {
			fn(a_label);
		}
	}

	inline void SameLine(float a_offsetFromStartX = 0.0f, float a_spacing = -1.0f)
	{
		if (auto fn = GetAPI().igSameLine) {
			fn(a_offsetFromStartX, a_spacing);
		}
	}

	inline void Spacing()
	{
		if (auto fn = GetAPI().igSpacing) {
			fn();
		}
	}

	inline void Dummy(ImVec2 a_size)
	{
		if (auto fn = GetAPI().igDummy) {
			fn(a_size);
		}
	}

	inline void PushStyleColor(ImGuiCol a_idx, const ImVec4& a_col)
	{
		if (auto fn = GetAPI().igPushStyleColor_Vec4) {
			fn(a_idx, a_col);
		}
	}

	inline void PopStyleColor(int a_count = 1)
	{
		if (auto fn = GetAPI().igPopStyleColor) {
			fn(a_count);
		}
	}

	inline void PushStyleVar(ImGuiStyleVar a_idx, float a_val)
	{
		if (auto fn = GetAPI().igPushStyleVar_Float) {
			fn(a_idx, a_val);
		}
	}

	inline void PushStyleVar(ImGuiStyleVar a_idx, ImVec2 a_val)
	{
		if (auto fn = GetAPI().igPushStyleVar_Vec2) {
			fn(a_idx, a_val);
		}
	}

	inline void PopStyleVar(int a_count = 1)
	{
		if (auto fn = GetAPI().igPopStyleVar) {
			fn(a_count);
		}
	}

	inline void SetNextWindowPos(ImVec2 a_pos, ImGuiCond a_cond = 0, ImVec2 a_pivot = ImVec2(0.0f, 0.0f))
	{
		if (auto fn = GetAPI().igSetNextWindowPos) {
			fn(a_pos, a_cond, a_pivot);
		}
	}

	inline void SetNextWindowSize(ImVec2 a_size, ImGuiCond a_cond = 0)
	{
		if (auto fn = GetAPI().igSetNextWindowSize) {
			fn(a_size, a_cond);
		}
	}

	inline ImGuiViewport* GetMainViewport()
	{
		if (auto fn = GetAPI().igGetMainViewport) {
			return fn();
		}
		return nullptr;
	}

	inline bool IsItemHovered(ImGuiHoveredFlags a_flags = 0)
	{
		if (auto fn = GetAPI().igIsItemHovered) {
			return fn(a_flags);
		}
		return false;
	}

	inline void SetTooltip(const char* a_fmt, ...)
	{
		auto fn = GetAPI().igSetTooltip;
		if (!fn || !a_fmt) {
			return;
		}
		va_list args;
		va_start(args, a_fmt);
		const std::string text = detail::FormatV(a_fmt, args);
		va_end(args);
		fn("%s", text.c_str());
	}

	inline void PushID(const char* a_strId)
	{
		if (auto fn = GetAPI().igPushID_Str; fn && a_strId) {
			fn(a_strId);
		}
	}

	inline void PopID()
	{
		if (auto fn = GetAPI().igPopID) {
			fn();
		}
	}

	// Color packing helper (ImGui IM_COL32 RGBA byte order: R | G<<8 | B<<16 | A<<24)
	inline ImU32 ColorU32(float a_r, float a_g, float a_b, float a_a = 1.0f) noexcept
	{
		const auto toByte = [](float a_v) noexcept -> ImU32 {
			const float clamped = (a_v < 0.0f) ? 0.0f : ((a_v > 1.0f) ? 1.0f : a_v);
			return static_cast<ImU32>(clamped * 255.0f + 0.5f);
		};
		return (toByte(a_a) << 24) | (toByte(a_b) << 16) | (toByte(a_g) << 8) | toByte(a_r);
	}

	inline ImU32 ColorU32(const ImVec4& a_col) noexcept
	{
		return ColorU32(a_col.x, a_col.y, a_col.z, a_col.w);
	}

	// Null-safe SKSEMenuFramework v2.0 menu controls
	inline bool OpenMainMenu()
	{
		if (auto fn = GetAPI().OpenMainMenu) {
			return fn();
		}
		return false;
	}

	inline bool CloseMainMenu()
	{
		if (auto fn = GetAPI().CloseMainMenu) {
			return fn();
		}
		return false;
	}

	// Null-safe v2.0 layout & widget wrappers
	inline ImDrawList* GetWindowDrawList()
	{
		if (auto fn = GetAPI().igGetWindowDrawList) {
			return fn();
		}
		return nullptr;
	}

	inline ImVec2 GetCursorScreenPos()
	{
		ImVec2 out(0.0f, 0.0f);
		if (auto fn = GetAPI().igGetCursorScreenPos) {
			fn(&out);
		}
		return out;
	}

	inline ImVec2 GetContentRegionAvail()
	{
		ImVec2 out(0.0f, 0.0f);
		if (auto fn = GetAPI().igGetContentRegionAvail) {
			fn(&out);
		}
		return out;
	}

	inline ImVec2 GetCursorPos()
	{
		ImVec2 out(0.0f, 0.0f);
		if (auto fn = GetAPI().igGetCursorPos) {
			fn(&out);
		}
		return out;
	}

	inline void SetCursorPos(ImVec2 a_localPos)
	{
		if (auto fn = GetAPI().igSetCursorPos) {
			fn(a_localPos);
		}
	}

	inline bool InvisibleButton(const char* a_strId, ImVec2 a_size, ImGuiButtonFlags a_flags = 0)
	{
		if (auto fn = GetAPI().igInvisibleButton; fn && a_strId) {
			return fn(a_strId, a_size, a_flags);
		}
		return false;
	}

	inline bool Selectable(const char* a_label, bool a_selected = false, ImGuiSelectableFlags a_flags = 0, ImVec2 a_size = ImVec2(0.0f, 0.0f))
	{
		if (auto fn = GetAPI().igSelectable_Bool; fn && a_label) {
			return fn(a_label, a_selected, a_flags, a_size);
		}
		return false;
	}

	inline bool CollapsingHeader(const char* a_label, ImGuiTreeNodeFlags a_flags = 0)
	{
		if (auto fn = GetAPI().igCollapsingHeader_TreeNodeFlags; fn && a_label) {
			return fn(a_label, a_flags);
		}
		return false;
	}

	inline void ProgressBar(float a_fraction, ImVec2 a_sizeArg = ImVec2(-1.0f, 0.0f), const char* a_overlay = nullptr)
	{
		if (auto fn = GetAPI().igProgressBar) {
			fn(a_fraction, a_sizeArg, a_overlay);
		}
	}

	inline bool IsItemClicked(ImGuiMouseButton a_mouseButton = 0)
	{
		if (auto fn = GetAPI().igIsItemClicked) {
			return fn(a_mouseButton);
		}
		return false;
	}

	inline bool HasScrollQuery() noexcept
	{
		const API& api = GetAPI();
		return api.igGetScrollY != nullptr && api.igGetWindowHeight != nullptr;
	}

	inline float GetScrollY()
	{
		if (auto fn = GetAPI().igGetScrollY) {
			return fn();
		}
		return 0.0f;
	}

	inline float GetWindowHeight()
	{
		if (auto fn = GetAPI().igGetWindowHeight) {
			return fn();
		}
		return 0.0f;
	}

	// Null-safe v2.0 ImDrawList primitives
	inline void DrawListAddRectFilled(ImDrawList* a_dl, ImVec2 a_pMin, ImVec2 a_pMax, ImU32 a_col, float a_rounding = 0.0f, ImDrawFlags a_flags = 0)
	{
		if (auto fn = GetAPI().ImDrawList_AddRectFilled; fn && a_dl) {
			fn(a_dl, a_pMin, a_pMax, a_col, a_rounding, a_flags);
		}
	}

	inline void DrawListAddRect(ImDrawList* a_dl, ImVec2 a_pMin, ImVec2 a_pMax, ImU32 a_col, float a_rounding = 0.0f, ImDrawFlags a_flags = 0, float a_thickness = 1.0f)
	{
		if (auto fn = GetAPI().ImDrawList_AddRect; fn && a_dl) {
			fn(a_dl, a_pMin, a_pMax, a_col, a_rounding, a_flags, a_thickness);
		}
	}

	inline void DrawListAddCircleFilled(ImDrawList* a_dl, ImVec2 a_center, float a_radius, ImU32 a_col, int a_numSegments = 0)
	{
		if (auto fn = GetAPI().ImDrawList_AddCircleFilled; fn && a_dl) {
			fn(a_dl, a_center, a_radius, a_col, a_numSegments);
		}
	}

	inline void DrawListAddCircle(ImDrawList* a_dl, ImVec2 a_center, float a_radius, ImU32 a_col, int a_numSegments = 0, float a_thickness = 1.0f)
	{
		if (auto fn = GetAPI().ImDrawList_AddCircle; fn && a_dl) {
			fn(a_dl, a_center, a_radius, a_col, a_numSegments, a_thickness);
		}
	}

	inline void DrawListAddTriangleFilled(ImDrawList* a_dl, ImVec2 a_p1, ImVec2 a_p2, ImVec2 a_p3, ImU32 a_col)
	{
		if (auto fn = GetAPI().ImDrawList_AddTriangleFilled; fn && a_dl) {
			fn(a_dl, a_p1, a_p2, a_p3, a_col);
		}
	}

	inline void DrawListAddLine(ImDrawList* a_dl, ImVec2 a_p1, ImVec2 a_p2, ImU32 a_col, float a_thickness = 1.0f)
	{
		if (auto fn = GetAPI().ImDrawList_AddLine; fn && a_dl) {
			fn(a_dl, a_p1, a_p2, a_col, a_thickness);
		}
	}
}  // namespace smf
