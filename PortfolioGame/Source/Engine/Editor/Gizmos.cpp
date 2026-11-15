#include "Gizmos.h"

#include <cmath>

namespace Engine {
	namespace Editor {
		namespace {
			constexpr float LineThickness = 2.0f;
		}

		Gizmos::Target Gizmos::s_target;
		bool Gizmos::s_isDrawing = false;
		bool Gizmos::s_showNavMesh = false;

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

		void Gizmos::End() noexcept
		{
			if (s_isDrawing) {
				s_target.DrawList->PopClipRect();
			}
			s_isDrawing = false;
			s_target = {};
		}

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

		void Gizmos::Line(const Vector3& from, const Vector3& to, ImU32 color) noexcept
		{
			ImVec2 screenFrom;
			ImVec2 screenTo;
			if (Project(from, screenFrom) && Project(to, screenTo)) {
				s_target.DrawList->AddLine(screenFrom, screenTo, color, LineThickness * s_target.Scale);
			}
		}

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

		void Gizmos::Marker(const Vector3& position, ImU32 color, float radiusPixels) noexcept
		{
			ImVec2 screen;
			if (Project(position, screen)) {
				s_target.DrawList->AddCircle(screen, radiusPixels * s_target.Scale, color, 0, LineThickness * s_target.Scale);
			}
		}
	} // namespace Editor
} // namespace Engine
