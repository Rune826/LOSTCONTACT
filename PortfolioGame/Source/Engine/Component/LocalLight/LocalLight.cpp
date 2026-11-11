#include "LocalLight.h"

#include <algorithm>
#include <cmath>

#include "../Transform/Transform.h"
#include "../../Editor/Gizmos.h"
#include "../../Editor/PropertyVisitor.h"
#include "../../GameObject/GameObject.h"

namespace Engine {
	namespace Component {
		namespace {
			// ギズモの色（明かりの印と範囲）。
			constexpr ImU32 GizmoColor = IM_COL32(255, 220, 120, 220);
			// スポットの広がりの上限（これ以上は、ほぼ半球を照らすので点光源を使う）。
			constexpr float MaxSpotAngle = 1.4f;
			// ぼかしが始まる角度と縁の角度の、最小の差。
			constexpr float MinimumSpotBlendAngle = 0.002f;
		}

		void LocalLight::Init()
		{
			m_transform = m_owner ? m_owner->GetComponent<Transform>() : nullptr;
		}

		void LocalLight::Uninit()
		{
			m_transform = nullptr;
		}

		Vector3 LocalLight::GetPosition() const noexcept
		{
			return m_transform ? m_transform->GetPosition() : Vector3::Zero;
		}

		bool LocalLight::BuildLightData(LocalLightData& outData) const noexcept
		{
			const float intensity = m_intensity * m_brightness;
			if (!m_transform || !IsActive() || !(intensity > 0.0f) || !(m_range > 0.0f)) {
				return false;
			}
			const Vector3 position = m_transform->GetPosition();
			// 回していない時は真下を照らす。
			Vector3 direction = Vector3::Transform(-Vector3::UnitY, m_transform->GetRotation());
			if (direction.LengthSquared() <= 1.0e-8f) {
				direction = -Vector3::UnitY;
			}
			direction.Normalize();

			const float outerAngle = std::clamp(m_spotAngle, 0.05f, MaxSpotAngle);
			// 縁のぼかし：中心からこの角度までは全部の明るさ、そこから縁までで0へ落ちる。
			// ぼかし0でも、ぼかしが始まる角度を縁よりわずかに内側にする（シェーダーのsmoothstepは、両端が同じ値だと結果が決まらない）。
			const float innerAngle = (std::min)(
				outerAngle * (1.0f - std::clamp(m_spotSoftness, 0.0f, 1.0f)), outerAngle - MinimumSpotBlendAngle);
			outData.PositionRange = Vector4(position.x, position.y, position.z, m_range);
			outData.Color = Vector4(m_color.x * intensity, m_color.y * intensity, m_color.z * intensity, 0.0f);
			outData.DirectionCosOuter = Vector4(direction.x, direction.y, direction.z, std::cos(outerAngle));
			outData.Params = Vector4(std::cos(innerAngle), m_isSpot ? 1.0f : 0.0f, 0.0f, 0.0f);
			return true;
		}

		void LocalLight::OnDrawGizmos()
		{
			if (!m_transform) {
				return;
			}
			const Vector3 position = m_transform->GetPosition();
			Editor::Gizmos::Marker(position, GizmoColor);
			// 床（Y=0）に、照らす範囲の円を描く。スポットは、真下を向いている時に床へ落ちる円の大きさ。
			const Vector3 onFloor(position.x, 0.0f, position.z);
			const float height = (std::max)(position.y, 0.0f);
			const float radius = m_isSpot
				? height * std::tan(std::clamp(m_spotAngle, 0.05f, MaxSpotAngle))
				: std::sqrt((std::max)(m_range * m_range - height * height, 0.0f));
			Editor::Gizmos::Line(position, onFloor, GizmoColor);
			if (radius > 0.0f) {
				Editor::Gizmos::CircleXZ(onFloor, radius, GizmoColor);
			}
		}

		void LocalLight::Reflect(Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Editor::PropertyScope::Kind);
			visitor.ColorValue("color", "色", m_color);
			visitor.Float("intensity", "明るさ", m_intensity, { 0.0f, 5.0f, "%.2f" });
			visitor.Float("range", "届く距離", m_range, { 50.0f, 1500.0f, "%.0f" });
			visitor.Bool("spot", "スポットライト", m_isSpot);
			visitor.Angle("spotAngle", "スポットの広がり", m_spotAngle, 5.0f, 80.0f);
			visitor.Float("spotSoftness", "縁のぼかし", m_spotSoftness, { 0.0f, 1.0f, "%.2f" });

			visitor.SetScope(Editor::PropertyScope::Instance);
			visitor.Float("brightness", "明るさの倍率（この1つ）", m_brightness, { 0.0f, 3.0f, "%.2f" });
		}
	} // namespace Component
} // namespace Engine
