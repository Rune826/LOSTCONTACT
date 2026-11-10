#pragma once

#include <vector>

#include "../Component.h"
#include "../../Utility/CommonTypes.h"
#include "LayerMask.h"
#include "ObjectType.h"

namespace Engine {
	// 前方宣言
	class GameObject;

	namespace Manager {
		class ColliderManager;
	} // namespace Manager

	namespace Component {
		// 前方宣言
		class Transform;
		class Collider;

		// 詳細判定の振り分けに使うCollider形状の種類。
		enum class ColliderShapeType {
			Box,
			Sphere,
			Capsule
		};

		// Broad Phaseで使う、ワールド座標系の軸に沿った箱。
		struct AxisAlignedBoundingBox {
			Vector3 Min = Vector3::Zero;
			Vector3 Max = Vector3::Zero;
		};

		// 1組の衝突で得られた接触情報。座標・距離はすべてワールド空間。
		// NormalはSelfからOtherへ向く法線として統一する。
		struct ContactManifold {
			Collider* Self = nullptr;
			Collider* Other = nullptr;
			Vector3 Normal = Vector3::Zero;
			float PenetrationDepth = 0.0f;
			Vector3 ContactPoint = Vector3::Zero;
		};

		// 形状に共通する設定とColliderManagerへの登録を担当する基底クラス。
		// 派生クラスはSyncBoundsでTransformから最新のワールド境界を作る。
		class Collider : public Component {
		public:
			Collider() noexcept = default;
			~Collider() override = default;

			void Init() override;
			void Uninit() override;

			// Tagはイベント側で相手の種類を判別する値。衝突可否の絞り込みには使わない。
			void SetTag(ObjectType tag) noexcept { m_tag = tag; }
			ObjectType GetTag() const noexcept { return m_tag; }

			void SetObjectType(ObjectType type) noexcept { SetTag(type); }
			ObjectType GetObjectType() const noexcept { return GetTag(); }

			// 所属Layerと、衝突を許可するLayerMaskを設定・取得する。
			// レイヤー番号やビット演算はLayerMask.h側だけで管理する。
			void SetLayer(CollisionLayer layer) noexcept { m_layer = layer; }
			CollisionLayer GetLayer() const noexcept { return m_layer; }

			void SetLayerMask(LayerMask layerMask) noexcept { m_layerMask = layerMask; }
			LayerMask& GetLayerMask() noexcept { return m_layerMask; }
			const LayerMask& GetLayerMask() const noexcept { return m_layerMask; }

			// Triggerは通知だけを行い、位置の押し戻しは行わない。
			void SetTrigger(bool isTrigger) noexcept { m_isTrigger = isTrigger; }
			bool IsTrigger() const noexcept { return m_isTrigger; }

			// 固定Colliderは衝突解決で動かさない。両方が動く場合は半分ずつ押し戻す。
			void SetStatic(bool isStatic) noexcept { m_isStatic = isStatic; }
			bool IsStatic() const noexcept { return m_isStatic; }

			// Colliderが所属するGameObjectのTransformコンポーネントを取得する。
			Transform* GetTransform() const noexcept { return m_transform; }

			// このフレームで接触中の相手と、法線・めり込み量・接触点を取得する。
			// 一覧はColliderManager::Updateの冒頭で消去され、詳細判定時に作り直される。
			const std::vector<ContactManifold>& GetContacts() const noexcept { return m_contacts; }
			const ContactManifold* GetContactWith(const Collider* other) const noexcept;

			// ColliderManagerがTransformの最新値を形状へ同期するときに呼ぶ。
			// 境界を作れない場合はfalseを返し、そのフレームの判定対象から外れる。
			virtual bool SyncBounds() = 0;
			virtual const AxisAlignedBoundingBox& GetBroadPhaseBounds() const noexcept = 0;

			// CollisionDetectorが詳細判定を振り分けるため、形状の種類を返す。
			virtual ColliderShapeType GetShapeType() const noexcept = 0;

			// インスペクターへ設定を表示する（変更はできない。大きさはTransformの拡大率で変える）。
			// 派生クラスは形の値を足してから、この基底の実装を呼ぶ。
			void Reflect(Editor::PropertyVisitor& visitor) override;

		protected:
			// Transformコンポーネントを自動的に取得し、m_transformへ保持する。
			void ResolveTransform();

		private:
			// ColliderManagerがColliderの接触情報を管理するために、Colliderの内部状態へアクセスできるようにする。
			friend class Manager::ColliderManager;

			void ClearContacts() noexcept { m_contacts.clear(); }
			void AddContact(const ContactManifold& contact) { m_contacts.push_back(contact); }
			void RemoveContactWith(const Collider* other) noexcept;

			Transform* m_transform = nullptr;					// 同じGameObjectが所有する非所有参照。
			ObjectType m_tag = ObjectType::None;				// オブジェクトの種類を表すタグ
			LayerMask m_layerMask = LayerMask::Everything();	// 対応するLayerのColliderとのみ衝突する
			CollisionLayer m_layer = CollisionLayer::Default;	// このColliderが所属するLayer
			bool m_isTrigger = false;
			bool m_isStatic = false;
			bool m_isRegistered = false;
			std::vector<ContactManifold> m_contacts;			// 詳細判定時点の接触結果をフレーム中だけ保持する。
		};
	} // namespace Engine
} // namespace Component
