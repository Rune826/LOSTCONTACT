//! @file Gizmos.cpp
//! @brief Gizmos（床の上のデバッグ描画）の実装

#include "Gizmos.h"

#include <cmath>

namespace Engine {
	namespace Editor {
		namespace {
			//! 線の太さ（ピクセル。Target::Scaleを掛ける）。
			constexpr float LineThickness = 2.0f;
		}

		Gizmos::Target Gizmos::s_target;
		bool Gizmos::s_isDrawing = false;
		bool Gizmos::s_showNavMesh = false;

		//----------------------------------------------------------------------------
		//! 描く先とカメラ行列を決め、描き始める。
		//! @detail DrawListが無い・大きさが0の時は、描く先が決まっていない扱いにし、どの関数も何もしない。
		//! 描く間は、3Dが映っている範囲の外へはみ出させない。
		//----------------------------------------------------------------------------
		void Gizmos::Begin(const Target& target) noexcept
		{
			s_target = target;
			s_isDrawing = target.DrawList && target.Size.x > 0.0f && target.Size.y > 0.0f;
			if (s_isDrawing) {
				// 3Dが映っている範囲の外へははみ出させない。
				s_target.DrawList->PushClipRect(
					target.Position, ImVec2(target.Position.x + target.Size.x, target.Position.y + target.Size.y), true);
			}
		}

		//----------------------------------------------------------------------------
		//! 描き終え、描く先を空に戻す。
		//----------------------------------------------------------------------------
		void Gizmos::End() noexcept
		{
			if (s_isDrawing) {
				s_target.DrawList->PopClipRect();
			}
			s_isDrawing = false;
			s_target = {};
		}

		//----------------------------------------------------------------------------
		//! ワールド座標を画面の座標へ変える。
		//! @detail カメラの後ろ・描画距離の外ならfalse。その時はoutScreenを変えない。
		//----------------------------------------------------------------------------
		bool Gizmos::Project(const Vector3& world, ImVec2& outScreen) noexcept
		{
			if (!s_isDrawing) {
				return false;
			}
			const DirectX::SimpleMath::Viewport viewport(
				s_target.Position.x, s_target.Position.y, s_target.Size.x, s_target.Size.y);
			const Vector3 projected = viewport.Project(world, s_target.Projection, s_target.View, Matrix4x4::Identity);
			// 奥行きが0～1の外側なら、カメラの後ろか描画距離の外にある。
			if (!std::isfinite(projected.x) || !std::isfinite(projected.y) || !std::isfinite(projected.z) ||
				projected.z < 0.0f || projected.z > 1.0f) {
				return false;
			}
			outScreen = ImVec2(projected.x, projected.y);
			return true;
		}

		//----------------------------------------------------------------------------
		//! 2点を結ぶ線を描く。
		//! @detail 片方でもカメラの後ろなら描かない。
		//----------------------------------------------------------------------------
		void Gizmos::Line(const Vector3& from, const Vector3& to, ImU32 color) noexcept
		{
			ImVec2 screenFrom;
			ImVec2 screenTo;
			if (Project(from, screenFrom) && Project(to, screenTo)) {
				s_target.DrawList->AddLine(screenFrom, screenTo, color, LineThickness * s_target.Scale);
			}
		}

		//----------------------------------------------------------------------------
		//! 床と平行な円を描く。
		//! @detail 円周をsegments本の線分でつなぐ。
		//----------------------------------------------------------------------------
		void Gizmos::CircleXZ(const Vector3& center, float radius, ImU32 color, int segments) noexcept
		{
			if (!s_isDrawing || radius <= 0.0f || segments < 3) {
				return;
			}
			Vector3 previous = center + Vector3(0.0f, 0.0f, radius);
			for (int index = 1; index <= segments; ++index) {
				const float angle = PI * 2.0f * static_cast<float>(index) / static_cast<float>(segments);
				const Vector3 current = center + Vector3(std::sin(angle), 0.0f, std::cos(angle)) * radius;
				Line(previous, current, color);
				previous = current;
			}
		}

		//----------------------------------------------------------------------------
		//! 床と平行な扇形を描く。
		//----------------------------------------------------------------------------
		void Gizmos::FanXZ(const Vector3& center, float radius, float yaw, float halfAngle, ImU32 color, int segments) noexcept
		{
			if (!s_isDrawing || radius <= 0.0f || segments < 1) {
				return;
			}
			// 外周を線分でつなぎ、両端から中心へ戻す。
			const auto pointAt = [&](float angle) {
				return center + Vector3(std::sin(angle), 0.0f, std::cos(angle)) * radius;
			};
			Vector3 previous = pointAt(yaw - halfAngle);
			Line(center, previous, color);
			for (int index = 1; index <= segments; ++index) {
				const float ratio = static_cast<float>(index) / static_cast<float>(segments);
				const Vector3 current = pointAt(yaw - halfAngle + halfAngle * 2.0f * ratio);
				Line(previous, current, color);
				previous = current;
			}
			Line(previous, center, color);
		}

		//----------------------------------------------------------------------------
		//! 画面上で決まった大きさの丸い印を描く。
		//! @detail カメラから遠くても近くても、画面上の大きさは変わらない。
		//----------------------------------------------------------------------------
		void Gizmos::Marker(const Vector3& position, ImU32 color, float radiusPixels) noexcept
		{
			ImVec2 screen;
			if (Project(position, screen)) {
				s_target.DrawList->AddCircle(screen, radiusPixels * s_target.Scale, color, 0, LineThickness * s_target.Scale);
			}
		}

		//----------------------------------------------------------------------------
		//! 画面上で、その位置の真上に文字を置く。
		//! @detail 黒い縁取りを付け、画面上で決まった大きさ（ImGuiの字の大きさ × Target::Scale）で描く。
		//----------------------------------------------------------------------------
		void Gizmos::Text(const Vector3& position, const char* text, ImU32 color) noexcept
		{
			ImVec2 screen;
			if (!text || !*text || !Project(position, screen)) {
				return;
			}
			ImFont* font = ImGui::GetFont();
			if (!font) {
				return;
			}
			const float fontSize = ImGui::GetFontSize() * s_target.Scale;
			const ImVec2 size = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
			// 位置の真上に、文字の下端の真ん中を合わせる。
			const ImVec2 origin(screen.x - size.x * 0.5f, screen.y - size.y);
			const ImU32 outline = IM_COL32(0, 0, 0, 200);
			for (const ImVec2 offset : { ImVec2(-1.0f, 0.0f), ImVec2(1.0f, 0.0f), ImVec2(0.0f, -1.0f), ImVec2(0.0f, 1.0f) }) {
				s_target.DrawList->AddText(font, fontSize, ImVec2(origin.x + offset.x, origin.y + offset.y), outline, text);
			}
			s_target.DrawList->AddText(font, fontSize, origin, color, text);
		}
	} // namespace Editor
} // namespace Engine
