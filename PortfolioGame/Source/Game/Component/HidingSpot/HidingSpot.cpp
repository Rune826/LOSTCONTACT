//! @file HidingSpot.cpp
//! @brief HidingSpotコンポーネントの実装

#include "HidingSpot.h"

#include <cmath>

#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Component {
		namespace {
			//! 正面の向きの水平成分の長さの2乗がこれ以下なら、向きが決まらないとみなす。
			constexpr float DirectionEpsilon = 1.0e-6f;
		}

		//----------------------------------------------------------------------------
		//! Playerが立つ正面の位置までの距離と、使える距離を受け取って作る。
		//! @detail 0以下か有限でない距離は0にする。
		//----------------------------------------------------------------------------
		HidingSpot::HidingSpot(float frontDistance, float useDistance) noexcept
			: m_frontDistance(std::isfinite(frontDistance) && frontDistance > 0.0f ? frontDistance : 0.0f),
			m_useDistance(std::isfinite(useDistance) && useDistance > 0.0f ? useDistance : 0.0f)
		{
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのTransformを探す。
		//! @detail Transformが無ければ、エラーを出してこのコンポーネントを止める。
		//----------------------------------------------------------------------------
		void HidingSpot::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_transform) {
				Engine::LogError("HidingSpotにはTransformが必要です。");
				SetActive(false);
			}
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのTransformへの参照を手放す。
		//----------------------------------------------------------------------------
		void HidingSpot::Uninit()
		{
			m_transform = nullptr;
		}

		//----------------------------------------------------------------------------
		//! 正面の向きを返す。
		//! @detail Transformの回転で+Zを回し、高さの成分を捨てて長さを1にする。
		//! Transformが無い時と、水平の成分がほぼ無い時は+Zを返す。
		//----------------------------------------------------------------------------
		Engine::Vector3 HidingSpot::GetFrontDirection() const noexcept
		{
			if (!m_transform) {
				return Engine::Vector3::UnitZ;
			}
			Engine::Vector3 front = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
			front.y = 0.0f;
			if (front.LengthSquared() <= DirectionEpsilon) {
				return Engine::Vector3::UnitZ;
			}
			front.Normalize();
			return front;
		}

		//----------------------------------------------------------------------------
		//! Playerが立つ正面の位置を返す。
		//! @detail Transformの位置から、正面の向きへm_frontDistanceだけ離した所。Transformが無ければ原点を返す。
		//----------------------------------------------------------------------------
		Engine::Vector3 HidingSpot::GetFrontPosition() const noexcept
		{
			if (!m_transform) {
				return Engine::Vector3::Zero;
			}
			return m_transform->GetPosition() + GetFrontDirection() * m_frontDistance;
		}

		//----------------------------------------------------------------------------
		//! positionから正面の位置までの水平距離を返す。
		//----------------------------------------------------------------------------
		float HidingSpot::GetDistanceToFront(const Engine::Vector3& position) const noexcept
		{
			const Engine::Vector3 front = GetFrontPosition();
			return Engine::Vector3(position.x - front.x, 0.0f, position.z - front.z).Length();
		}

		//----------------------------------------------------------------------------
		//! positionがこの隠れ場所を使える距離にあるかを返す。
		//! @detail このComponentが止まっている時と、Transformが無い時は使えない扱い。
		//----------------------------------------------------------------------------
		bool HidingSpot::IsWithinUseDistance(const Engine::Vector3& position) const noexcept
		{
			return IsActive() && m_transform && GetDistanceToFront(position) <= m_useDistance;
		}

		//----------------------------------------------------------------------------
		//! Playerが立つ位置と使える距離を、隠れ場所の調整値としてvisitorへ渡す。
		//! @detail 値はPropertyScope::Kind（種類ごとの値）で渡す。
		//----------------------------------------------------------------------------
		void HidingSpot::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			// 0だと隠れ場所の中心へ出て押し出される・どこからも入れないので、0より大きい範囲にする。
			visitor.Float("frontDistance", "正面に立つ位置までの距離", m_frontDistance, { 1.0f, 200.0f, "%.1f" });
			visitor.Float("useDistance", "使える距離", m_useDistance, { 1.0f, 300.0f, "%.1f" });
		}
	} // namespace Component
} // namespace Game
