#include "HidingSpot.h"

#include <cmath>

#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr float DirectionEpsilon = 1.0e-6f;
		}

		HidingSpot::HidingSpot(float frontDistance, float useDistance) noexcept
			: m_frontDistance(std::isfinite(frontDistance) && frontDistance > 0.0f ? frontDistance : 0.0f),
			m_useDistance(std::isfinite(useDistance) && useDistance > 0.0f ? useDistance : 0.0f)
		{
		}

		void HidingSpot::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_transform) {
				Engine::LogError("HidingSpotにはTransformが必要です。");
				SetActive(false);
			}
		}

		void HidingSpot::Uninit()
		{
			m_transform = nullptr;
		}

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

		Engine::Vector3 HidingSpot::GetFrontPosition() const noexcept
		{
			if (!m_transform) {
				return Engine::Vector3::Zero;
			}
			return m_transform->GetPosition() + GetFrontDirection() * m_frontDistance;
		}

		float HidingSpot::GetDistanceToFront(const Engine::Vector3& position) const noexcept
		{
			const Engine::Vector3 front = GetFrontPosition();
			return Engine::Vector3(position.x - front.x, 0.0f, position.z - front.z).Length();
		}

		bool HidingSpot::IsWithinUseDistance(const Engine::Vector3& position) const noexcept
		{
			return IsActive() && m_transform && GetDistanceToFront(position) <= m_useDistance;
		}

		void HidingSpot::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			// 0だと隠れ場所の中心へ出て押し出される・どこからも入れないので、0より大きい範囲にする。
			visitor.Float("frontDistance", "正面に立つ位置までの距離", m_frontDistance, { 1.0f, 200.0f, "%.1f" });
			visitor.Float("useDistance", "使える距離", m_useDistance, { 1.0f, 300.0f, "%.1f" });
		}
	} // namespace Component
} // namespace Game
