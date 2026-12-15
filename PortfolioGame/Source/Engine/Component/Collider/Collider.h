//! @file Collider.h
//! @brief 当たり判定の形の基底クラスColliderと、形の種類・境界の箱・接触情報の型

#pragma once

#include <vector>

#include "../Component.h"
#include "../../Utility/CommonTypes.h"
#include "LayerMask.h"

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

		//! 詳細判定の振り分けに使うCollider形状の種類。
		enum class ColliderShapeType {
			Box,		//!< 回転できる箱（BoxCollider）
			Sphere,		//!< 球（SphereCollider）
			Capsule		//!< カプセル（CapsuleCollider）
		};

		//! Broad Phaseで使う、ワールド座標系の軸に沿った箱。
		struct AxisAlignedBoundingBox {
			Vector3 Min = Vector3::Zero;	//!< 各軸の最小の座標（ワールド）
			Vector3 Max = Vector3::Zero;	//!< 各軸の最大の座標（ワールド）
		};

		//! 1組の衝突で得られた接触情報。座標・距離はすべてワールド空間。
		//! @detail NormalはSelfからOtherへ向く法線として統一する。
		struct ContactManifold {
			Collider* Self = nullptr;				//!< この接触情報を持つ側のCollider。所有権は持たない。
			Collider* Other = nullptr;				//!< 接触した相手のCollider。所有権は持たない。
			Vector3 Normal = Vector3::Zero;			//!< SelfからOtherへ向く単位法線
			float PenetrationDepth = 0.0f;			//!< めり込み量。Normalの向きにこれだけ離せば重ならない
			Vector3 ContactPoint = Vector3::Zero;	//!< 代表接触点（両方の形の上の点の中点）
		};

		//! 形状に共通する設定とColliderManagerへの登録を担当する基底クラス。
		//! @detail 派生クラスはSyncBoundsでTransformから最新のワールド境界を作る。
		class Collider : public Component {
		public:
			Collider() noexcept = default;
			~Collider() override = default;

			//  Transformを探して持ち、ColliderManagerへ登録する。
			void Init() override;
			//  ColliderManagerから外し、接触情報とTransformへの参照を手放す。
			void Uninit() override;

			//--------------------------------------------------------------
			//! @name レイヤー
			//! @detail 所属Layerと、衝突を許可するLayerMaskを設定・取得する。
			//! レイヤー番号やビット演算はLayerMask.h側だけで管理する。
			//--------------------------------------------------------------
			//!@{

			//! 所属するLayerを設定する。
			//! @param [in] layer 所属するLayer
			void SetLayer(CollisionLayer layer) noexcept { m_layer = layer; }
			//! 所属するLayerを返す。
			//! @return 所属するLayer
			CollisionLayer GetLayer() const noexcept { return m_layer; }

			//! 衝突を許可する相手のLayerの一覧を設定する。
			//! @param [in] layerMask 衝突を許可する相手のLayerの一覧
			void SetLayerMask(LayerMask layerMask) noexcept { m_layerMask = layerMask; }
			//! 衝突を許可する相手のLayerの一覧を、書き換えられる形で返す。
			//! @return 衝突を許可する相手のLayerの一覧への参照
			LayerMask& GetLayerMask() noexcept { return m_layerMask; }
			//! 衝突を許可する相手のLayerの一覧を返す。
			//! @return 衝突を許可する相手のLayerの一覧への参照
			const LayerMask& GetLayerMask() const noexcept { return m_layerMask; }

			//!@}

			//! Triggerにするかを設定する。
			//! @detail Triggerは通知だけを行い、位置の押し戻しは行わない。
			//! @param [in] isTrigger trueでTriggerにする
			void SetTrigger(bool isTrigger) noexcept { m_isTrigger = isTrigger; }
			//! Triggerかを返す。
			//! @retval true  Trigger。通知だけを行い、押し戻さない
			//! @retval false 押し戻しも行う
			bool IsTrigger() const noexcept { return m_isTrigger; }

			//! 固定Colliderにするかを設定する。
			//! @detail 固定Colliderは衝突解決で動かさない。両方が動く場合は半分ずつ押し戻す。
			//! @param [in] isStatic trueで固定にする
			void SetStatic(bool isStatic) noexcept { m_isStatic = isStatic; }
			//! 固定Colliderかを返す。
			//! @retval true  固定。衝突解決で動かさない
			//! @retval false 動く
			bool IsStatic() const noexcept { return m_isStatic; }

			//! Colliderが所属するGameObjectのTransformコンポーネントを取得する。
			//! @return Transformへの非所有ポインター。Init前とUninit後はnullptr
			Transform* GetTransform() const noexcept { return m_transform; }

			//! このフレームで接触中の相手と、法線・めり込み量・接触点を取得する。
			//! @detail 一覧はColliderManager::Updateの冒頭で消去され、詳細判定時に作り直される。
			//! @return このフレームの接触情報の一覧
			const std::vector<ContactManifold>& GetContacts() const noexcept { return m_contacts; }
			//  指定Colliderとの今フレームの接触情報を1件返す。
			//! @param [in] other 相手のCollider
			//! @return 接触情報。otherと接触していなければnullptr
			const ContactManifold* GetContactWith(const Collider* other) const noexcept;

			//! Transformの最新値から、形状のワールド境界を作り直す。
			//! @detail ColliderManagerがTransformの最新値を形状へ同期するときに呼ぶ。
			//! @retval true  境界を作れた
			//! @retval false 境界を作れない。そのフレームの判定対象から外れる
			virtual bool SyncBounds() = 0;
			//! Broad Phaseで使う、形状を囲む軸に沿った箱を返す。
			//! @return 直前のSyncBoundsで作った箱（ワールド）
			virtual const AxisAlignedBoundingBox& GetBroadPhaseBounds() const noexcept = 0;

			//! 形状の種類を返す。
			//! @detail CollisionDetectorが詳細判定を振り分けるために使う。
			//! @return 形状の種類
			virtual ColliderShapeType GetShapeType() const noexcept = 0;

			//  レイヤー・固定・Triggerを、表示だけの値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手
			void Reflect(Reflection::PropertyVisitor& visitor) override;

		protected:
			//  Transformコンポーネントを自動的に取得し、m_transformへ保持する。
			void ResolveTransform();

		private:
			//! ColliderManagerがColliderの接触情報を管理するために、Colliderの内部状態へアクセスできるようにする。
			friend class Manager::ColliderManager;

			//! このフレームの接触情報を全部消す。
			void ClearContacts() noexcept { m_contacts.clear(); }
			//! 接触情報を1件足す。
			//! @param [in] contact 足す接触情報
			void AddContact(const ContactManifold& contact) { m_contacts.push_back(contact); }
			//  指定Colliderとの接触情報を全部消す。
			//! @param [in] other 相手のCollider
			void RemoveContactWith(const Collider* other) noexcept;

			Transform* m_transform = nullptr;					//!< 同じGameObjectが所有する非所有参照。
			LayerMask m_layerMask = LayerMask::Everything();	//!< 対応するLayerのColliderとのみ衝突する
			CollisionLayer m_layer = CollisionLayer::Default;	//!< このColliderが所属するLayer
			bool m_isTrigger = false;							//!< trueなら通知だけを行い、押し戻さない
			bool m_isStatic = false;							//!< trueなら衝突解決で動かさない
			bool m_isRegistered = false;						//!< ColliderManagerへ登録済みか
			std::vector<ContactManifold> m_contacts;			//!< 詳細判定時点の接触結果をフレーム中だけ保持する。
		};
	} // namespace Component
} // namespace Engine
