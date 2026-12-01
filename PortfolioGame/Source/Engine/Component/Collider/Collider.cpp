#include "Collider.h"

#include <algorithm>

#include "../Transform/Transform.h"
#include "../../Reflection/PropertyVisitor.h"
#include "../../GameObject/GameObject.h"
#include "../../Manager/ColliderManager/ColliderManager.h"

namespace Engine {
	namespace Component {
		namespace {
			const char* GetLayerName(CollisionLayer layer) noexcept
			{
				switch (layer) {
				case CollisionLayer::Default: return "Default";
				case CollisionLayer::Player: return "Player";
				case CollisionLayer::Enemy: return "Enemy";
				case CollisionLayer::Wall: return "Wall";
				case CollisionLayer::Ground: return "Ground";
				case CollisionLayer::Item: return "Item";
				case CollisionLayer::Goal: return "Goal";
				}
				return "Unknown";
			}
		}

		void Collider::Reflect(Reflection::PropertyVisitor& visitor)
		{
			visitor.Text("レイヤー", GetLayerName(m_layer));
			visitor.Text("固定", m_isStatic ? "はい" : "いいえ");
			visitor.Text("Trigger", m_isTrigger ? "はい" : "いいえ");
		}

		void Collider::Init()
		{
			// Managerの最初の境界同期から位置を取得できるよう、登録前にTransformを解決する。
			ResolveTransform();

			// ColliderManagerに登録する。
			if (!m_isRegistered) {
				Manager::ColliderManager::Instance().AddCollider(this);
				m_isRegistered = true;
			}
		}

		void Collider::Uninit()
		{
			// 自身を指す接触ペアや他ColliderのContactも、Manager側で同時に取り除く。
			if (m_isRegistered) {
				Manager::ColliderManager::Instance().RemoveCollider(this);
				m_isRegistered = false;
			}

			m_contacts.clear();
			m_transform = nullptr;
		}

		// 線形検索で、指定Colliderとの今フレームの接触情報を1件返す。
		const ContactManifold* Collider::GetContactWith(const Collider* other) const noexcept
		{
			const auto contact = std::find_if(
				m_contacts.begin(),
				m_contacts.end(),
				[other](const ContactManifold& value) {
					return value.Other == other;
				});

			return contact != m_contacts.end() ? &(*contact) : nullptr;
		}

		// Colliderが所属するGameObjectのTransformコンポーネントを取得し、m_transformへ保持する。
		void Collider::ResolveTransform()
		{
			if (!m_owner) {
				m_transform = nullptr;
				return;
			}

			m_transform = m_owner->GetComponent<Transform>();
			if (!m_transform) {
				// Collider単体で追加されてもワールド位置を持てるようTransformを補う。
				m_transform = m_owner->AddComponent<Transform>();
			}
		}

		// 相手の破棄後に非所有ポインターが残らないよう、該当Contactをすべて削除する。
		void Collider::RemoveContactWith(const Collider* other) noexcept
		{
			m_contacts.erase(
				std::remove_if(
					m_contacts.begin(),
					m_contacts.end(),
					[other](const ContactManifold& contact) {
						return contact.Other == other;
					}),
				m_contacts.end());
		}
	} // namespace Component
} // namespace Engine
