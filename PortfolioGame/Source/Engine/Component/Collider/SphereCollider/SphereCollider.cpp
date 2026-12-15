//! @file SphereCollider.cpp
//! @brief SphereColliderの実装

#include "SphereCollider.h"

#include <algorithm>
#include <cmath>

#include "../../Transform/Transform.h"
#include "../../../Reflection/PropertyVisitor.h"

namespace Engine {
		namespace Component {
			namespace {
				//! 半径がほぼ0の球を判定対象から外すためのしきい値。
				constexpr float BoundsEpsilon = 1.0e-6f;
		}

		//----------------------------------------------------------------------------
		//! 半径と中心を指定して作る。
		//----------------------------------------------------------------------------
		SphereCollider::SphereCollider(
			float radius,
			const Vector3& center) noexcept
			: m_center(center)
		{
			SetRadius(radius);
		}

		//----------------------------------------------------------------------------
		//! 半径を設定する。
		//! @detail 負なら絶対値にする。
		//----------------------------------------------------------------------------
		void SphereCollider::SetRadius(float radius) noexcept
		{
			m_radius = std::abs(radius);
		}

		//----------------------------------------------------------------------------
		//! 現在のTransformから球と、それを包むAABBを再計算する。
		//! @detail 作れなかった時は、HasValidBoundsをfalseにする。
		//----------------------------------------------------------------------------
		bool SphereCollider::SyncBounds()
		{
			// ローカル設定をTransformへ反映し、Detectorが直接使えるワールド境界を作る。
			Transform* transform = GetTransform();
			if (!transform) {
				m_hasValidBounds = false;
				return false;
			}

			const Vector3 scale = transform->GetScale();
			const Vector3 absoluteScale(
				std::abs(scale.x),
				std::abs(scale.y),
				std::abs(scale.z));

			// 非均一Scaleでも球を保ち、全体を覆うよう最大軸を使う。
			const float maximumScale = (std::max)({
				absoluteScale.x,
				absoluteScale.y,
				absoluteScale.z
			});
			m_sphere.Radius = m_radius * maximumScale;
			if (m_sphere.Radius <= BoundsEpsilon) {
				m_hasValidBounds = false;
				return false;
			}

			// CenterはScaleで伸縮したあと、GameObjectの回転と位置を適用する。
			const Vector3 scaledCenter(
				m_center.x * scale.x,
				m_center.y * scale.y,
				m_center.z * scale.z);
			m_sphere.Center =
				transform->GetPosition() +
				Vector3::Transform(
					scaledCenter,
					transform->GetRotation());

			const Vector3 radiusVector(
				m_sphere.Radius,
				m_sphere.Radius,
				m_sphere.Radius);
			m_aabb.Min = m_sphere.Center - radiusVector;
			m_aabb.Max = m_sphere.Center + radiusVector;
			m_hasValidBounds = true;
			return true;
		}

		//----------------------------------------------------------------------------
		//! 半径と中心を、表示だけの値としてvisitorへ渡す。
		//! @detail 最後に基底の値（レイヤー・固定・Trigger）を足す。
		//----------------------------------------------------------------------------
		void SphereCollider::Reflect(Reflection::PropertyVisitor& visitor)
		{
			visitor.Text("半径", Reflection::FormatFloat(m_radius));
			visitor.Text("中心", Reflection::FormatVector(m_center));
			Collider::Reflect(visitor);
		}
	} // namespace Component
} // namespace Engine
