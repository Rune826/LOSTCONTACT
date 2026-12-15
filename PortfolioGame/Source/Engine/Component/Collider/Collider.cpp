//! @file Collider.cpp
//! @brief Colliderの実装（登録・接触情報の一覧・インスペクターの表示）

#include "Collider.h"

#include <algorithm>

#include "../Transform/Transform.h"
#include "../../Reflection/PropertyVisitor.h"
#include "../../GameObject/GameObject.h"
#include "../../Manager/ColliderManager/ColliderManager.h"

namespace Engine {
	namespace Component {
		namespace {
			//----------------------------------------------------------------------------
			//! Layerの名前を、インスペクターに出す文字列で返す。
			//! @param [in] layer Layer
			//! @return Layerの名前。知らない値なら"Unknown"
			//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! レイヤー・固定・Triggerを、表示だけの値としてvisitorへ渡す。
		//! @detail インスペクターへ設定を表示する（変更はできない。大きさはTransformの拡大率で変える）。
		//! 派生クラスは形の値を足してから、この基底の実装を呼ぶ。
		//----------------------------------------------------------------------------
		void Collider::Reflect(Reflection::PropertyVisitor& visitor)
		{
			visitor.Text("レイヤー", GetLayerName(m_layer));
			visitor.Text("固定", m_isStatic ? "はい" : "いいえ");
			visitor.Text("Trigger", m_isTrigger ? "はい" : "いいえ");
		}

		//----------------------------------------------------------------------------
		//! Transformを探して持ち、ColliderManagerへ登録する。
		//! @detail 登録済みなら、もう一度は登録しない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! ColliderManagerから外し、接触情報とTransformへの参照を手放す。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 指定Colliderとの今フレームの接触情報を1件返す。
		//! @detail 一覧を線形検索する。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! Transformコンポーネントを自動的に取得し、m_transformへ保持する。
		//! @detail Colliderが所属するGameObjectのTransformを使う。無ければ足す。所属が無ければnullptrにする。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 指定Colliderとの接触情報を全部消す。
		//! @detail 相手の破棄後に非所有ポインターが残らないよう、該当Contactをすべて削除する。
		//----------------------------------------------------------------------------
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
