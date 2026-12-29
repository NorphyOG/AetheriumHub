#pragma once

#include "ModCategorizer.h"
#include "SMFBridge.h"

namespace hub
{
	enum class IconId
	{
		Home,
		Body,
		OStim,
		Combat,
		Graphics,
		Ui,
		Core,
		Other,
		Star,
		StarFilled,
		Bolt,
		Shield,
		Palette,
		Search,
		Keyboard
	};

	IconId DomainIcon(ModDomain a_domain) noexcept;
	ImVec4 DomainColor(ModDomain a_domain, float a_alpha = 1.0f) noexcept;
	const char* DomainShortLabel(ModDomain a_domain) noexcept;

	// Draws a crisp vector icon centered at a_center inside a square of side a_size (typically 14-22 px).
	// Uses strictly smf::DrawList* C-API wrappers; zero C++ ImGui linkage.
	void DrawVectorIcon(
		ImDrawList* a_dl,
		IconId a_icon,
		ImVec2 a_center,
		float a_size,
		ImU32 a_col,
		float a_thickness = 1.5f) noexcept;

	// Draws a rounded square badge containing a centered vector icon.
	void DrawIconBadge(
		ImDrawList* a_dl,
		IconId a_icon,
		ImVec2 a_topLeft,
		float a_boxSize,
		ImU32 a_bgCol,
		ImU32 a_borderCol,
		ImU32 a_iconCol,
		float a_rounding = 5.0f,
		float a_iconScale = 0.62f,
		float a_thickness = 1.4f) noexcept;
}  // namespace hub
