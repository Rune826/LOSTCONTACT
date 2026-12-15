//! @file EditorStyle.cpp
//! @brief シーンエディタの配色・寸法とアイコンの描き方の実装

#include "EditorStyle.h"

#include <cmath>

namespace Engine {
	namespace Editor {
		namespace EditorStyle {
			namespace {
				//! 円周率。アイコンの円弧と光の向きに使う。
				constexpr float Pi = 3.14159265358979f;

				//----------------------------------------------------------------------------
				//! 32ビットの色を、ImGuiの配色表で使う4つの小数の色へ変える。
				//! @param [in] color 変える色
				//! @return 0〜1の小数4つの色
				//----------------------------------------------------------------------------
				ImVec4 ToVec4(ImU32 color)
				{
					return ImGui::ColorConvertU32ToFloat4(color);
				}
			}

			//----------------------------------------------------------------------------
			//! ImGuiの全体の配色と寸法をUnity風にする。
			//! @detail DebugUI::Configure（ImGuiSystem::Initの中）から一度だけ呼ぶ。
			//! ImGuiのダークテーマを土台にして、寸法と配色を上書きする。
			//----------------------------------------------------------------------------
			void Apply(ImGuiStyle& style)
			{
				ImGui::StyleColorsDark(&style);

				// 寸法。Unityのように余白を詰め、角を少しだけ丸める。
				style.WindowPadding = ImVec2(6.0f, 6.0f);
				style.FramePadding = ImVec2(5.0f, 3.0f);
				style.CellPadding = ImVec2(4.0f, 2.0f);
				style.ItemSpacing = ImVec2(6.0f, 4.0f);
				style.ItemInnerSpacing = ImVec2(4.0f, 4.0f);
				style.IndentSpacing = 14.0f;
				style.ScrollbarSize = 12.0f;
				style.GrabMinSize = 10.0f;
				style.WindowBorderSize = 1.0f;
				style.ChildBorderSize = 1.0f;
				style.PopupBorderSize = 1.0f;
				style.FrameBorderSize = 1.0f;
				style.TabBorderSize = 0.0f;
				style.WindowRounding = 2.0f;
				style.ChildRounding = 2.0f;
				style.FrameRounding = 2.0f;
				style.PopupRounding = 2.0f;
				style.ScrollbarRounding = 2.0f;
				style.GrabRounding = 2.0f;
				style.TabRounding = 2.0f;
				style.WindowTitleAlign = ImVec2(0.0f, 0.5f);
				style.WindowMenuButtonPosition = ImGuiDir_None;
				style.SeparatorTextBorderSize = 1.0f;

				ImVec4* colors = style.Colors;
				const ImVec4 background = ToVec4(Background);
				const ImVec4 dark = ToVec4(Dark);
				const ImVec4 field = ToVec4(Field);
				const ImVec4 border = ToVec4(Border);
				const ImVec4 selection = ToVec4(Selection);
				const ImVec4 accent = ToVec4(Accent);
				const ImVec4 hover(0.30f, 0.30f, 0.30f, 1.0f);
				const ImVec4 header(0.24f, 0.24f, 0.24f, 1.0f);		// Componentの見出し #3E3E3E

				colors[ImGuiCol_Text] = ToVec4(Text);
				colors[ImGuiCol_TextDisabled] = ToVec4(TextDisabled);
				colors[ImGuiCol_WindowBg] = background;
				colors[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
				colors[ImGuiCol_PopupBg] = ImVec4(0.18f, 0.18f, 0.18f, 0.98f);
				colors[ImGuiCol_Border] = border;
				colors[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
				colors[ImGuiCol_FrameBg] = field;
				colors[ImGuiCol_FrameBgHovered] = ImVec4(0.21f, 0.21f, 0.21f, 1.0f);
				colors[ImGuiCol_FrameBgActive] = ImVec4(0.13f, 0.13f, 0.13f, 1.0f);
				colors[ImGuiCol_TitleBg] = dark;
				colors[ImGuiCol_TitleBgActive] = dark;
				colors[ImGuiCol_TitleBgCollapsed] = dark;
				colors[ImGuiCol_MenuBarBg] = dark;
				colors[ImGuiCol_ScrollbarBg] = ImVec4(0.20f, 0.20f, 0.20f, 1.0f);
				colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.37f, 0.37f, 0.37f, 1.0f);
				colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.45f, 0.45f, 0.45f, 1.0f);
				colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.52f, 0.52f, 0.52f, 1.0f);
				colors[ImGuiCol_CheckMark] = ImVec4(0.85f, 0.85f, 0.85f, 1.0f);
				colors[ImGuiCol_SliderGrab] = ImVec4(0.55f, 0.55f, 0.55f, 1.0f);
				colors[ImGuiCol_SliderGrabActive] = accent;
				colors[ImGuiCol_Button] = ImVec4(0.35f, 0.35f, 0.35f, 1.0f);
				colors[ImGuiCol_ButtonHovered] = ImVec4(0.40f, 0.40f, 0.40f, 1.0f);
				colors[ImGuiCol_ButtonActive] = accent;
				colors[ImGuiCol_Header] = selection;
				colors[ImGuiCol_HeaderHovered] = hover;
				colors[ImGuiCol_HeaderActive] = selection;
				colors[ImGuiCol_Separator] = border;
				colors[ImGuiCol_SeparatorHovered] = accent;
				colors[ImGuiCol_SeparatorActive] = accent;
				colors[ImGuiCol_ResizeGrip] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
				colors[ImGuiCol_ResizeGripHovered] = accent;
				colors[ImGuiCol_ResizeGripActive] = accent;
				colors[ImGuiCol_Tab] = dark;
				colors[ImGuiCol_TabHovered] = header;
				colors[ImGuiCol_TabSelected] = background;
				colors[ImGuiCol_TabSelectedOverline] = accent;
				colors[ImGuiCol_TabDimmed] = dark;
				colors[ImGuiCol_TabDimmedSelected] = background;
				colors[ImGuiCol_TabDimmedSelectedOverline] = background;
				colors[ImGuiCol_DockingPreview] = ImVec4(accent.x, accent.y, accent.z, 0.6f);
				colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.16f, 0.16f, 0.16f, 1.0f);
				colors[ImGuiCol_TableHeaderBg] = header;
				colors[ImGuiCol_TableBorderStrong] = border;
				colors[ImGuiCol_TableBorderLight] = ImVec4(0.18f, 0.18f, 0.18f, 1.0f);
				colors[ImGuiCol_TableRowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
				colors[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.03f);
				colors[ImGuiCol_TextSelectedBg] = ImVec4(selection.x, selection.y, selection.z, 0.8f);
				colors[ImGuiCol_NavHighlight] = accent;
				colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.5f);
			}

			//----------------------------------------------------------------------------
			//! rectMinからrectMaxの四角の中へアイコンを描く。
			//! @detail アイコンは、四角の短い辺に合わせた正方形の中へ、中心からの割合で描く。
			//! 小さい時は線を細くする。
			//----------------------------------------------------------------------------
			void DrawIcon(ImDrawList* drawList, Icon icon, const ImVec2& rectMin, const ImVec2& rectMax, ImU32 color)
			{
				const float width = rectMax.x - rectMin.x;
				const float height = rectMax.y - rectMin.y;
				const float size = width < height ? width : height;
				const ImVec2 center((rectMin.x + rectMax.x) * 0.5f, (rectMin.y + rectMax.y) * 0.5f);
				const float r = size * 0.5f;
				const float thickness = size >= 16.0f ? 1.6f : 1.2f;
				const auto at = [&](float x, float y) {
					return ImVec2(center.x + x * r, center.y + y * r);
				};

				switch (icon) {
				case Icon::Hand:
					// 手のひら：丸みのある四角と、上へ伸びる指4本。
					drawList->AddRectFilled(at(-0.55f, -0.05f), at(0.55f, 0.85f), color, r * 0.3f);
					for (int finger = 0; finger < 4; ++finger) {
						const float x = -0.48f + finger * 0.32f;
						drawList->AddRectFilled(at(x, -0.75f + (finger == 0 || finger == 3 ? 0.2f : 0.0f)), at(x + 0.2f, 0.1f), color, r * 0.1f);
					}
					break;
				case Icon::Move:
					// 4方向の矢印。
					drawList->AddLine(at(-0.8f, 0.0f), at(0.8f, 0.0f), color, thickness);
					drawList->AddLine(at(0.0f, -0.8f), at(0.0f, 0.8f), color, thickness);
					drawList->AddTriangleFilled(at(0.0f, -0.95f), at(-0.28f, -0.6f), at(0.28f, -0.6f), color);
					drawList->AddTriangleFilled(at(0.0f, 0.95f), at(0.28f, 0.6f), at(-0.28f, 0.6f), color);
					drawList->AddTriangleFilled(at(-0.95f, 0.0f), at(-0.6f, 0.28f), at(-0.6f, -0.28f), color);
					drawList->AddTriangleFilled(at(0.95f, 0.0f), at(0.6f, -0.28f), at(0.6f, 0.28f), color);
					break;
				case Icon::Rotate:
					// 矢印付きの円弧。
					drawList->PathArcTo(center, r * 0.7f, Pi * 0.15f, Pi * 1.75f, 20);
					drawList->PathStroke(color, ImDrawFlags_None, thickness);
					drawList->AddTriangleFilled(
						at(0.7f * std::cos(Pi * 0.15f) + 0.25f, 0.7f * std::sin(Pi * 0.15f) - 0.15f),
						at(0.7f * std::cos(Pi * 0.15f) - 0.25f, 0.7f * std::sin(Pi * 0.15f) - 0.15f),
						at(0.7f * std::cos(Pi * 0.15f), 0.7f * std::sin(Pi * 0.15f) + 0.3f), color);
					break;
				case Icon::Scale:
					// 小さい四角から右上の大きい四角への矢印。
					drawList->AddRect(at(-0.8f, -0.2f), at(0.2f, 0.8f), color, 0.0f, ImDrawFlags_None, thickness);
					drawList->AddLine(at(-0.1f, 0.1f), at(0.75f, -0.75f), color, thickness);
					drawList->AddTriangleFilled(at(0.85f, -0.85f), at(0.35f, -0.75f), at(0.75f, -0.35f), color);
					break;
				case Icon::Play:
					drawList->AddTriangleFilled(at(-0.45f, -0.6f), at(-0.45f, 0.6f), at(0.6f, 0.0f), color);
					break;
				case Icon::Pause:
					// 縦の棒2本。
					drawList->AddRectFilled(at(-0.5f, -0.6f), at(-0.14f, 0.6f), color);
					drawList->AddRectFilled(at(0.14f, -0.6f), at(0.5f, 0.6f), color);
					break;
				case Icon::Step:
					// 三角と、その先の縦の棒（1コマだけ進む）。
					drawList->AddTriangleFilled(at(-0.65f, -0.6f), at(-0.65f, 0.6f), at(0.3f, 0.0f), color);
					drawList->AddRectFilled(at(0.4f, -0.6f), at(0.65f, 0.6f), color);
					break;
				case Icon::Advance:
					// 三角2つ（進み続ける）。
					drawList->AddTriangleFilled(at(-0.8f, -0.55f), at(-0.8f, 0.55f), at(-0.05f, 0.0f), color);
					drawList->AddTriangleFilled(at(0.0f, -0.55f), at(0.0f, 0.55f), at(0.75f, 0.0f), color);
					break;
				case Icon::Restart:
					// 縦の棒と、そちらを向いた三角（最初へ戻る）。
					drawList->AddRectFilled(at(-0.65f, -0.6f), at(-0.4f, 0.6f), color);
					drawList->AddTriangleFilled(at(0.65f, -0.6f), at(0.65f, 0.6f), at(-0.3f, 0.0f), color);
					break;
				case Icon::Gizmo:
					// 3本の軸。
					drawList->AddLine(at(-0.6f, 0.5f), at(0.7f, 0.5f), IM_COL32(220, 80, 70, 255), thickness);
					drawList->AddLine(at(-0.6f, 0.5f), at(-0.6f, -0.8f), IM_COL32(120, 200, 90, 255), thickness);
					drawList->AddLine(at(-0.6f, 0.5f), at(0.2f, -0.2f), IM_COL32(80, 140, 230, 255), thickness);
					break;
				case Icon::Scene:
					// Unityのシーンの印（四角を斜めに切った形）。
					drawList->AddRect(at(-0.75f, -0.75f), at(0.75f, 0.75f), color, r * 0.15f, ImDrawFlags_None, thickness);
					drawList->AddTriangleFilled(at(-0.75f, 0.75f), at(0.75f, -0.75f), at(0.75f, 0.75f), color);
					break;
				case Icon::Folder:
					drawList->AddRectFilled(at(-0.85f, -0.6f), at(-0.1f, -0.3f), color, r * 0.1f);
					drawList->AddRectFilled(at(-0.85f, -0.4f), at(0.85f, 0.7f), color, r * 0.1f);
					break;
				case Icon::Cube: {
					// 等角図の立方体：上面を明るく、横の面を線で。
					const ImVec2 top = at(0.0f, -0.85f);
					const ImVec2 left = at(-0.75f, -0.45f);
					const ImVec2 right = at(0.75f, -0.45f);
					const ImVec2 middle = at(0.0f, -0.05f);
					drawList->AddQuadFilled(top, right, middle, left, color);
					drawList->AddLine(left, at(-0.75f, 0.45f), color, thickness);
					drawList->AddLine(right, at(0.75f, 0.45f), color, thickness);
					drawList->AddLine(middle, at(0.0f, 0.85f), color, thickness);
					drawList->AddLine(at(-0.75f, 0.45f), at(0.0f, 0.85f), color, thickness);
					drawList->AddLine(at(0.75f, 0.45f), at(0.0f, 0.85f), color, thickness);
					break;
				}
				case Icon::Camera:
					drawList->AddRectFilled(at(-0.85f, -0.45f), at(0.35f, 0.55f), color, r * 0.15f);
					drawList->AddTriangleFilled(at(0.35f, 0.05f), at(0.85f, -0.4f), at(0.85f, 0.5f), color);
					break;
				case Icon::Light:
					// 太陽：丸と8本の光。
					drawList->AddCircleFilled(center, r * 0.38f, color);
					for (int ray = 0; ray < 8; ++ray) {
						const float angle = Pi * 0.25f * ray;
						drawList->AddLine(
							at(std::cos(angle) * 0.6f, std::sin(angle) * 0.6f),
							at(std::cos(angle) * 0.9f, std::sin(angle) * 0.9f), color, thickness);
					}
					break;
				case Icon::Script:
					// 文書：角を折った紙と、文字の行。
					drawList->AddRect(at(-0.6f, -0.85f), at(0.6f, 0.85f), color, r * 0.08f, ImDrawFlags_None, thickness);
					for (int line = 0; line < 3; ++line) {
						const float y = -0.35f + line * 0.35f;
						drawList->AddLine(at(-0.35f, y), at(0.35f, y), color, thickness);
					}
					break;
				case Icon::Info:
					drawList->AddCircleFilled(center, r * 0.85f, color);
					drawList->AddRectFilled(at(-0.1f, -0.15f), at(0.1f, 0.55f), IM_COL32(40, 40, 40, 255));
					drawList->AddCircleFilled(at(0.0f, -0.42f), r * 0.12f, IM_COL32(40, 40, 40, 255));
					break;
				case Icon::Warning:
					drawList->AddTriangleFilled(at(0.0f, -0.85f), at(0.9f, 0.75f), at(-0.9f, 0.75f), color);
					drawList->AddRectFilled(at(-0.08f, -0.3f), at(0.08f, 0.3f), IM_COL32(40, 40, 40, 255));
					drawList->AddCircleFilled(at(0.0f, 0.5f), r * 0.1f, IM_COL32(40, 40, 40, 255));
					break;
				case Icon::Error:
					drawList->AddCircleFilled(center, r * 0.85f, color);
					drawList->AddLine(at(-0.35f, -0.35f), at(0.35f, 0.35f), IM_COL32(40, 40, 40, 255), thickness + 0.6f);
					drawList->AddLine(at(0.35f, -0.35f), at(-0.35f, 0.35f), IM_COL32(40, 40, 40, 255), thickness + 0.6f);
					break;
				}
			}

			//----------------------------------------------------------------------------
			//! アイコンだけのボタンを置く。
			//! @detail 地の色は、押している（selected）・押さえている・マウスが乗っている、で変える。
			//----------------------------------------------------------------------------
			bool IconButton(const char* id, Icon icon, bool selected, const char* tooltip, float size)
			{
				const ImVec2 position = ImGui::GetCursorScreenPos();
				const ImVec2 extent(size, size - 4.0f);
				const bool pressed = ImGui::InvisibleButton(id, extent);
				const bool hovered = ImGui::IsItemHovered();
				const bool held = ImGui::IsItemActive();
				ImDrawList* drawList = ImGui::GetWindowDrawList();
				const ImVec2 rectMax(position.x + extent.x, position.y + extent.y);
				ImU32 background = IM_COL32(70, 70, 70, 255);
				if (selected) {
					background = held ? IM_COL32(40, 90, 150, 255) : Accent;
				}
				else if (held) {
					background = IM_COL32(48, 48, 48, 255);
				}
				else if (hovered) {
					background = IM_COL32(85, 85, 85, 255);
				}
				drawList->AddRectFilled(position, rectMax, background, 2.0f);
				drawList->AddRect(position, rectMax, Border, 2.0f);
				const float padding = extent.y * 0.22f;
				DrawIcon(drawList, icon,
					ImVec2(position.x + padding, position.y + padding),
					ImVec2(rectMax.x - padding, rectMax.y - padding),
					selected ? IM_COL32(240, 240, 240, 255) : Text);
				if (tooltip && hovered) {
					ImGui::SetTooltip("%s", tooltip);
				}
				return pressed;
			}
		} // namespace EditorStyle
	} // namespace Editor
} // namespace Engine
