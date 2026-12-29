#include "VectorIcons.h"

#include <cmath>

namespace hub
{
	namespace
	{
		constexpr float kPi = 3.14159265358979323846f;

		ImVec2 Pt(ImVec2 a_center, float a_r, float a_nx, float a_ny) noexcept
		{
			return ImVec2(a_center.x + a_nx * a_r, a_center.y + a_ny * a_r);
		}
	}  // namespace

	IconId DomainIcon(ModDomain a_domain) noexcept
	{
		switch (a_domain) {
		case ModDomain::BodyPhysics:
			return IconId::Body;
		case ModDomain::OStimLoversLab:
			return IconId::OStim;
		case ModDomain::CombatGameplay:
			return IconId::Combat;
		case ModDomain::GraphicsWorld:
			return IconId::Graphics;
		case ModDomain::UiHud:
			return IconId::Ui;
		case ModDomain::CorePerf:
			return IconId::Core;
		case ModDomain::Other:
		default:
			return IconId::Other;
		}
	}

	ImVec4 DomainColor(ModDomain a_domain, float a_alpha) noexcept
	{
		switch (a_domain) {
		case ModDomain::BodyPhysics:
			return ImVec4(0.95f, 0.56f, 0.68f, a_alpha);  // Rose Pink
		case ModDomain::OStimLoversLab:
			return ImVec4(0.92f, 0.36f, 0.52f, a_alpha);  // Crimson Rose
		case ModDomain::CombatGameplay:
			return ImVec4(0.96f, 0.64f, 0.32f, a_alpha);  // Amber Blade
		case ModDomain::GraphicsWorld:
			return ImVec4(0.42f, 0.84f, 0.72f, a_alpha);  // Jade Mist
		case ModDomain::UiHud:
			return ImVec4(0.46f, 0.72f, 0.98f, a_alpha);  // Sky Glass
		case ModDomain::CorePerf:
			return ImVec4(0.76f, 0.58f, 0.98f, a_alpha);  // Electric Violet
		case ModDomain::Other:
		default:
			return ImVec4(0.68f, 0.70f, 0.78f, a_alpha);  // Cool Slate
		}
	}

	const char* DomainShortLabel(ModDomain a_domain) noexcept
	{
		switch (a_domain) {
		case ModDomain::BodyPhysics:
			return "Body";
		case ModDomain::OStimLoversLab:
			return "OStim";
		case ModDomain::CombatGameplay:
			return "Combat";
		case ModDomain::GraphicsWorld:
			return "Graphics";
		case ModDomain::UiHud:
			return "UI";
		case ModDomain::CorePerf:
			return "Core";
		case ModDomain::Other:
		default:
			return "Other";
		}
	}

	void DrawVectorIcon(
		ImDrawList* a_dl,
		IconId a_icon,
		ImVec2 a_center,
		float a_size,
		ImU32 a_col,
		float a_thickness) noexcept
	{
		if (!a_dl || a_size <= 1.0f) {
			return;
		}
		const float r = a_size * 0.44f;
		const float t = (a_thickness < 1.0f) ? 1.0f : a_thickness;

		switch (a_icon) {
		case IconId::Home: {
			// Roof triangle + house body + doorway cutout line
			smf::DrawListAddTriangleFilled(
				a_dl,
				Pt(a_center, r, 0.0f, -0.92f),
				Pt(a_center, r, -0.96f, -0.04f),
				Pt(a_center, r, 0.96f, -0.04f),
				a_col);
			smf::DrawListAddRect(
				a_dl,
				Pt(a_center, r, -0.66f, -0.08f),
				Pt(a_center, r, 0.66f, 0.88f),
				a_col,
				1.2f,
				ImDrawFlags_None,
				t);
			smf::DrawListAddRectFilled(
				a_dl,
				Pt(a_center, r, -0.20f, 0.28f),
				Pt(a_center, r, 0.20f, 0.88f),
				a_col,
				0.8f);
			break;
		}

		case IconId::Body: {
			// Clean stylized silhouette: head + sculpted shoulders/torso + waist + hips
			smf::DrawListAddCircleFilled(a_dl, Pt(a_center, r, 0.0f, -0.64f), r * 0.29f, a_col, 12);
			smf::DrawListAddTriangleFilled(
				a_dl,
				Pt(a_center, r, -0.62f, -0.18f),
				Pt(a_center, r, 0.62f, -0.18f),
				Pt(a_center, r, 0.0f, 0.46f),
				a_col);
			smf::DrawListAddTriangleFilled(
				a_dl,
				Pt(a_center, r, 0.0f, 0.14f),
				Pt(a_center, r, -0.56f, 0.86f),
				Pt(a_center, r, 0.56f, 0.86f),
				a_col);
			break;
		}

		case IconId::OStim: {
			// Crisp filled heart: two upper lobes + pointed bottom triangle
			const float lobeR = r * 0.43f;
			smf::DrawListAddCircleFilled(a_dl, Pt(a_center, r, -0.40f, -0.24f), lobeR, a_col, 14);
			smf::DrawListAddCircleFilled(a_dl, Pt(a_center, r, 0.40f, -0.24f), lobeR, a_col, 14);
			smf::DrawListAddTriangleFilled(
				a_dl,
				Pt(a_center, r, -0.81f, -0.06f),
				Pt(a_center, r, 0.81f, -0.06f),
				Pt(a_center, r, 0.0f, 0.88f),
				a_col);
			break;
		}

		case IconId::Combat: {
			// Diagonal blade + crossguard + pommel
			smf::DrawListAddLine(
				a_dl,
				Pt(a_center, r, -0.68f, 0.68f),
				Pt(a_center, r, 0.72f, -0.72f),
				a_col,
				t + 0.5f);
			smf::DrawListAddTriangleFilled(
				a_dl,
				Pt(a_center, r, 0.86f, -0.86f),
				Pt(a_center, r, 0.44f, -0.72f),
				Pt(a_center, r, 0.72f, -0.44f),
				a_col);
			smf::DrawListAddLine(
				a_dl,
				Pt(a_center, r, -0.58f, 0.08f),
				Pt(a_center, r, -0.08f, 0.58f),
				a_col,
				t + 0.2f);
			smf::DrawListAddCircleFilled(a_dl, Pt(a_center, r, -0.74f, 0.74f), r * 0.16f, a_col, 8);
			break;
		}

		case IconId::Graphics: {
			// Framed landscape: twin peaks + sun circle
			smf::DrawListAddRect(
				a_dl,
				Pt(a_center, r, -0.88f, -0.72f),
				Pt(a_center, r, 0.88f, 0.72f),
				a_col,
				2.0f,
				ImDrawFlags_None,
				t * 0.85f);
			smf::DrawListAddCircleFilled(a_dl, Pt(a_center, r, 0.42f, -0.28f), r * 0.19f, a_col, 10);
			smf::DrawListAddTriangleFilled(
				a_dl,
				Pt(a_center, r, -0.72f, 0.56f),
				Pt(a_center, r, -0.18f, -0.18f),
				Pt(a_center, r, 0.34f, 0.56f),
				a_col);
			smf::DrawListAddTriangleFilled(
				a_dl,
				Pt(a_center, r, -0.02f, 0.56f),
				Pt(a_center, r, 0.36f, 0.06f),
				Pt(a_center, r, 0.74f, 0.56f),
				a_col);
			break;
		}

		case IconId::Ui: {
			// Window chrome + header bar + split sidebar + 2 content bars
			smf::DrawListAddRect(
				a_dl,
				Pt(a_center, r, -0.88f, -0.72f),
				Pt(a_center, r, 0.88f, 0.72f),
				a_col,
				2.0f,
				ImDrawFlags_None,
				t * 0.85f);
			smf::DrawListAddRectFilled(
				a_dl,
				Pt(a_center, r, -0.86f, -0.70f),
				Pt(a_center, r, 0.86f, -0.34f),
				a_col,
				1.2f);
			smf::DrawListAddLine(
				a_dl,
				Pt(a_center, r, -0.28f, -0.34f),
				Pt(a_center, r, -0.28f, 0.70f),
				a_col,
				t * 0.8f);
			smf::DrawListAddLine(
				a_dl,
				Pt(a_center, r, 0.02f, 0.02f),
				Pt(a_center, r, 0.62f, 0.02f),
				a_col,
				t * 0.8f);
			smf::DrawListAddLine(
				a_dl,
				Pt(a_center, r, 0.02f, 0.36f),
				Pt(a_center, r, 0.48f, 0.36f),
				a_col,
				t * 0.8f);
			break;
		}

		case IconId::Core: {
			// CPU chip: rounded body + inner core + pins on 4 edges
			smf::DrawListAddRect(
				a_dl,
				Pt(a_center, r, -0.58f, -0.58f),
				Pt(a_center, r, 0.58f, 0.58f),
				a_col,
				1.6f,
				ImDrawFlags_None,
				t * 0.9f);
			smf::DrawListAddRectFilled(
				a_dl,
				Pt(a_center, r, -0.26f, -0.26f),
				Pt(a_center, r, 0.26f, 0.26f),
				a_col,
				1.0f);
			const float pinOffsets[2] = { -0.26f, 0.26f };
			for (float p : pinOffsets) {
				smf::DrawListAddLine(a_dl, Pt(a_center, r, p, -0.58f), Pt(a_center, r, p, -0.90f), a_col, t * 0.8f);
				smf::DrawListAddLine(a_dl, Pt(a_center, r, p, 0.58f), Pt(a_center, r, p, 0.90f), a_col, t * 0.8f);
				smf::DrawListAddLine(a_dl, Pt(a_center, r, -0.58f, p), Pt(a_center, r, -0.90f, p), a_col, t * 0.8f);
				smf::DrawListAddLine(a_dl, Pt(a_center, r, 0.58f, p), Pt(a_center, r, 0.90f, p), a_col, t * 0.8f);
			}
			break;
		}

		case IconId::Other: {
			// Modern 2x2 rounded tile grid
			smf::DrawListAddRectFilled(a_dl, Pt(a_center, r, -0.78f, -0.78f), Pt(a_center, r, -0.14f, -0.14f), a_col, 1.4f);
			smf::DrawListAddRect(a_dl, Pt(a_center, r, 0.14f, -0.78f), Pt(a_center, r, 0.78f, -0.14f), a_col, 1.4f, ImDrawFlags_None, t * 0.85f);
			smf::DrawListAddRectFilled(a_dl, Pt(a_center, r, -0.78f, 0.14f), Pt(a_center, r, -0.14f, 0.78f), a_col, 1.4f);
			smf::DrawListAddRectFilled(a_dl, Pt(a_center, r, 0.14f, 0.14f), Pt(a_center, r, 0.78f, 0.78f), a_col, 1.4f);
			break;
		}

		case IconId::Star:
		case IconId::StarFilled: {
			const float outerR = r * 0.98f;
			const float innerR = r * 0.43f;
			ImVec2 pts[10]{};
			for (int i = 0; i < 10; ++i) {
				const float angle = -kPi * 0.5f + static_cast<float>(i) * (kPi / 5.0f);
				const float rad = (i % 2 == 0) ? outerR : innerR;
				pts[i] = ImVec2(a_center.x + std::cos(angle) * rad, a_center.y + std::sin(angle) * rad);
			}
			if (a_icon == IconId::StarFilled) {
				for (int i = 0; i < 10; ++i) {
					const int next = (i + 1) % 10;
					smf::DrawListAddTriangleFilled(a_dl, a_center, pts[i], pts[next], a_col);
				}
			} else {
				for (int i = 0; i < 10; ++i) {
					const int next = (i + 1) % 10;
					smf::DrawListAddLine(a_dl, pts[i], pts[next], a_col, t * 0.85f);
				}
			}
			break;
		}

		case IconId::Bolt: {
			// Crisp two-triangle lightning bolt
			smf::DrawListAddTriangleFilled(
				a_dl,
				Pt(a_center, r, 0.22f, -0.94f),
				Pt(a_center, r, -0.62f, 0.08f),
				Pt(a_center, r, 0.12f, 0.08f),
				a_col);
			smf::DrawListAddTriangleFilled(
				a_dl,
				Pt(a_center, r, -0.18f, -0.06f),
				Pt(a_center, r, 0.62f, -0.06f),
				Pt(a_center, r, -0.22f, 0.94f),
				a_col);
			break;
		}

		case IconId::Shield: {
			// Classic crest shield: upper body rect + pointed lower wedge
			smf::DrawListAddRectFilled(
				a_dl,
				Pt(a_center, r, -0.72f, -0.82f),
				Pt(a_center, r, 0.72f, 0.02f),
				a_col,
				2.0f);
			smf::DrawListAddTriangleFilled(
				a_dl,
				Pt(a_center, r, -0.72f, -0.02f),
				Pt(a_center, r, 0.72f, -0.02f),
				Pt(a_center, r, 0.0f, 0.92f),
				a_col);
			break;
		}

		case IconId::Palette: {
			// Artist palette outline + 3 paint dots + larger thumb dot
			smf::DrawListAddCircle(a_dl, a_center, r * 0.84f, a_col, 18, t * 0.9f);
			smf::DrawListAddCircleFilled(a_dl, Pt(a_center, r, -0.34f, -0.28f), r * 0.16f, a_col, 8);
			smf::DrawListAddCircleFilled(a_dl, Pt(a_center, r, 0.12f, -0.44f), r * 0.16f, a_col, 8);
			smf::DrawListAddCircleFilled(a_dl, Pt(a_center, r, 0.44f, -0.04f), r * 0.16f, a_col, 8);
			smf::DrawListAddCircleFilled(a_dl, Pt(a_center, r, -0.18f, 0.34f), r * 0.21f, a_col, 8);
			break;
		}

		case IconId::Search: {
			// Magnifying glass ring + diagonal handle
			const ImVec2 lensCenter = Pt(a_center, r, -0.16f, -0.16f);
			smf::DrawListAddCircle(a_dl, lensCenter, r * 0.56f, a_col, 18, t);
			smf::DrawListAddLine(
				a_dl,
				Pt(a_center, r, 0.26f, 0.26f),
				Pt(a_center, r, 0.84f, 0.84f),
				a_col,
				t + 0.55f);
			break;
		}

		case IconId::Keyboard: {
			// Rounded keyboard frame + 2 rows of key pips + spacebar
			smf::DrawListAddRect(
				a_dl,
				Pt(a_center, r, -0.92f, -0.58f),
				Pt(a_center, r, 0.92f, 0.58f),
				a_col,
				2.0f,
				ImDrawFlags_None,
				t * 0.9f);
			const float rowYs[2] = { -0.24f, 0.06f };
			const float colXs[4] = { -0.56f, -0.19f, 0.19f, 0.56f };
			for (float ry : rowYs) {
				for (float cx : colXs) {
					smf::DrawListAddRectFilled(
						a_dl,
						Pt(a_center, r, cx - 0.11f, ry - 0.09f),
						Pt(a_center, r, cx + 0.11f, ry + 0.09f),
						a_col,
						0.6f);
				}
			}
			smf::DrawListAddRectFilled(
				a_dl,
				Pt(a_center, r, -0.44f, 0.26f),
				Pt(a_center, r, 0.44f, 0.42f),
				a_col,
				0.8f);
			break;
		}
		}
	}

	void DrawIconBadge(
		ImDrawList* a_dl,
		IconId a_icon,
		ImVec2 a_topLeft,
		float a_boxSize,
		ImU32 a_bgCol,
		ImU32 a_borderCol,
		ImU32 a_iconCol,
		float a_rounding,
		float a_iconScale,
		float a_thickness) noexcept
	{
		if (!a_dl || a_boxSize <= 1.0f) {
			return;
		}
		const ImVec2 bottomRight(a_topLeft.x + a_boxSize, a_topLeft.y + a_boxSize);
		smf::DrawListAddRectFilled(a_dl, a_topLeft, bottomRight, a_bgCol, a_rounding);
		if ((a_borderCol >> 24) > 0) {
			smf::DrawListAddRect(a_dl, a_topLeft, bottomRight, a_borderCol, a_rounding, ImDrawFlags_None, 1.0f);
		}
		const ImVec2 center(a_topLeft.x + a_boxSize * 0.5f, a_topLeft.y + a_boxSize * 0.5f);
		DrawVectorIcon(a_dl, a_icon, center, a_boxSize * a_iconScale, a_iconCol, a_thickness);
	}
}  // namespace hub
