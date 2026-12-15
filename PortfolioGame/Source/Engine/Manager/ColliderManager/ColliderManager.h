//! @file ColliderManager.h
//! @brief 全Colliderの衝突判定・押し戻し・衝突の通知と、レイ判定を行うColliderManager

#pragma once

#include <cstddef>
#include <functional>
#include <unordered_set>
#include <vector>

#include "../../Collision/CollisionDetector/CollisionDetector.h"
#include "../../Collision/CollisionSolver/CollisionSolver.h"
#include "../../Collision/CollisionTypes.h"
#include "../../Component/Collider/Collider.h"
#include "../../Utility/NonCopyable.h"

namespace Engine {
	namespace Manager {
		//! 全Colliderを非所有で管理し、1フレームの衝突処理を順番どおりに行う。
		//! @detail 境界同期、候補抽出、詳細判定、めり込み解消、Enter／Stay／Exit通知の順に行う。
		class ColliderManager final : public Engine::NonCopyable {
		public:
			//! ColliderManagerのインスタンスを取得する静的メソッド。
			//! @return ただ1つのColliderManager
			static ColliderManager& Instance()
			{
				static ColliderManager instance;
				return instance;
			}

			//  1フレームの衝突処理（境界同期・候補抽出・詳細判定・めり込み解消・通知）を行う。
			void Update();
			//  ColliderをColliderManagerの管理リストに追加する。すでに登録済みの場合は何もしない。
			//! @param [in] collider 追加するCollider。所有権は持たない。nullptrなら何もしない
			void AddCollider(Component::Collider* collider);
			//  ColliderをColliderManagerの管理リストから削除する。登録されていない場合は何もしない。
			//! @param [in] collider 削除するCollider。nullptrなら何もしない
			void RemoveCollider(Component::Collider* collider);
			//  ColliderManagerの管理リストをクリアする。Colliderの登録状態と接触情報もリセットする。
			void Clear() noexcept;

			//  LayerMaskやTrigger設定を無視し、2つのColliderが実際にめり込んでいるか調べる。
			//! @param [in] first  1つ目のCollider
			//! @param [in] second 2つ目のCollider
			//! @retval true  めり込んでいる
			//! @retval false めり込んでいない・面が触れているだけ・どちらかが未登録か非アクティブ・同じGameObjectの物
			bool Overlaps(
				Component::Collider* first,
				Component::Collider* second);

			//! レイの通過条件。falseを返したColliderは遮蔽物として扱わず、その奥まで調べる。
			using RaycastFilter =
				std::function<bool(const Component::Collider&)>;

			//  指定レイヤーのColliderから、レイが最初に当たる1件だけを返す。
			//! @param [in]  origin          レイの原点（ワールド）
			//! @param [in]  direction       レイの向き。長さは問わない
			//! @param [in]  maxDistance     調べる最大距離
			//! @param [in]  queryMask       対象にするColliderの所属Layer。物理衝突用LayerMaskは参照しない
			//! @param [out] hit             最初に当たった所。当たらなければ空の値
			//! @param [in]  ignoredCollider 対象から外すCollider（自分の体など）。nullptrなら外さない
			//! @param [in]  filter          通過条件。falseを返したColliderを飛ばして次の候補を調べる。空なら全部を対象にする
			//! @param [in]  includeTriggers trueならTrigger（通り抜けられる判定）も対象にする
			//! @retval true  当たった
			//! @retval false 当たらない・引数が正しくない
			bool Raycast(
				const Vector3& origin,
				const Vector3& direction,
				float maxDistance,
				LayerMask queryMask,
				Collision::RaycastHit& hit,
				const Component::Collider* ignoredCollider = nullptr,
				const RaycastFilter& filter = nullptr,
				bool includeTriggers = false);

			//! 現在管理しているColliderの数を返す。
			//! @return 登録中のColliderの数
			size_t GetColliderCount() const noexcept { return m_colliders.size(); }
			//! 現在管理しているColliderの一覧（非所有）を返す。読み取り専用で、並べ方は登録順。
			//! @detail AddCollider・RemoveColliderで変わるので、受け取った参照を持ち続けたり、回しながらColliderを足し引きしたりしない。
			//! 経路探索のメッシュを組み立てる時に、動かない当たり判定を集めるのに使う。
			//! @return 登録中のColliderの一覧
			const std::vector<Component::Collider*>& GetColliders() const noexcept { return m_colliders; }

		private:
			//! 同じ衝突ペアを重複して保持しないための集合。
			using CollisionPairSet = std::unordered_set<
				Collision::CollisionPair,
				Collision::CollisionPairHash>;

			//! Instance()からのみ生成できるよう、コンストラクタを非公開にする。
			ColliderManager() = default;

			//  2つのポインタを一定の順序に並べ、比較可能なCollisionPairを作る。
			//! @param [in] first  1つ目のCollider
			//! @param [in] second 2つ目のCollider
			//! @return アドレスの小さい方をFirstにした組
			static Collision::CollisionPair MakePair(
				Component::Collider* first,
				Component::Collider* second) noexcept;
			//  軸に沿った簡易境界（AABB）同士が重なっているかを判定する。
			//! @param [in] first  1つ目の箱
			//! @param [in] second 2つ目の箱
			//! @retval true  X・Y・Zの全軸で範囲が重なっている（許容誤差の分だけ離れていても重なりとみなす）
			//! @retval false どれかの軸で離れている
			static bool AabbOverlaps(
				const Component::AxisAlignedBoundingBox& first,
				const Component::AxisAlignedBoundingBox& second) noexcept;
			//  両方のLayerMaskが相手のLayerを許可しているかを判定する。
			//! @param [in] first  1つ目のCollider
			//! @param [in] second 2つ目のCollider
			//! @retval true  双方が相手のLayerを許可している
			//! @retval false どちらかが許可していない
			static bool PassesLayerFilter(
				const Component::Collider& first,
				const Component::Collider& second) noexcept;

			//  指定したColliderが現在の管理リストに残っているかを判定する。
			//! @param [in] collider 調べるCollider。デリファレンスはしない
			//! @retval true  登録されている
			//! @retval false 登録されていない・nullptr
			bool IsRegistered(const Component::Collider* collider) const noexcept;
			//  1つの接触情報から、両Colliderそれぞれの視点の接触情報を保存する。
			//! @param [in] contact Self視点の接触情報
			void CacheContact(const Component::ContactManifold& contact);

			//--------------------------------------------------------------
			//! @name 衝突の通知
			//! @detail 接触状態に対応するイベントを、衝突ペアの両方へ通知する。
			//! コールバックの中でColliderが削除される事があるので、通知のたびに登録状態を確かめる。
			//--------------------------------------------------------------
			//!@{

			//  接触が始まった組の両方へ、OnCollisionEnterとOnCollisionを通知する。
			//! @param [in] pair 接触が始まった組
			void NotifyEnter(const Collision::CollisionPair& pair);
			//  接触が続いている組の両方へ、OnCollisionStayとOnCollisionを通知する。
			//! @param [in] pair 接触が続いている組
			void NotifyStay(const Collision::CollisionPair& pair);
			//  接触が終わった組の両方へ、OnCollisionExitを通知する。
			//! @param [in] pair 接触が終わった組
			void NotifyExit(const Collision::CollisionPair& pair);

			//!@}

			//  指定したColliderを含むペアを集合からすべて削除する。
			//! @param [in,out] pairs    削除する元の集合
			//! @param [in]     collider このColliderを含む組を消す
			void RemovePairsContaining(
				CollisionPairSet& pairs,
				const Component::Collider* collider) noexcept;

			std::vector<Component::Collider*> m_colliders;		//!< Collider Componentが所有する非所有参照。
			CollisionPairSet m_previousPairs;					//!< Enter／Stay／Exitの判定に使う前フレームの接触ペア
			Collision::CollisionDetector m_collisionDetector;	//!< 詳細判定とレイ判定を行う
			Collision::CollisionSolver m_collisionSolver;		//!< めり込みを押し戻す
		};
	} // namespace Manager
} // namespace Engine
