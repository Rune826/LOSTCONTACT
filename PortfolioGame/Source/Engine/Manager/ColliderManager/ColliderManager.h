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
		// 全Colliderを非所有で管理し、境界同期、候補抽出、詳細判定、
		// めり込み解消、Enter／Stay／Exit通知を1フレームの順番どおりに行う。
		class ColliderManager final : public Engine::NonCopyable {
		public:
			// ColliderManagerのインスタンスを取得する静的メソッド。
			static ColliderManager& Instance()
			{
				static ColliderManager instance;
				return instance;
			}

			// GameObjectのUpdate後、LateUpdate前に1回だけ呼ぶ。
			void Update();
			void AddCollider(Component::Collider* collider);
			void RemoveCollider(Component::Collider* collider);
			void Clear() noexcept;

			// LayerMaskやTrigger設定を無視し、2つのColliderが実際にめり込んでいるか調べる。
			// 一時的に衝突を無効にした物を戻すときなど、通常の衝突対象から外した組の位置関係を確認するために使う。
			bool Overlaps(
				Component::Collider* first,
				Component::Collider* second);

			// レイの通過条件。falseを返したColliderは遮蔽物として扱わず、その奥まで調べる。
			using RaycastFilter =
				std::function<bool(const Component::Collider&)>;

			// 指定レイヤーのColliderから、レイが最初に当たる1件だけを返す。
			// queryMaskはColliderの所属Layerにだけ使い、物理衝突用LayerMaskは参照しない。
			// filterを渡すと、条件を満たさないColliderを飛ばして次の候補を調べる。
			// Trigger（通り抜けられる判定）は、押し戻しや接地と同じく既定では対象にしない。includeTriggersで含める。
			bool Raycast(
				const Vector3& origin,
				const Vector3& direction,
				float maxDistance,
				LayerMask queryMask,
				Collision::RaycastHit& hit,
				const Component::Collider* ignoredCollider = nullptr,
				const RaycastFilter& filter = nullptr,
				bool includeTriggers = false);

			// 現在管理しているColliderの数を返す。
			size_t GetColliderCount() const noexcept { return m_colliders.size(); }
			// 現在管理しているColliderの一覧（非所有）。読み取り専用で、並べ方は登録順。
			// AddCollider・RemoveColliderで変わるので、受け取った参照を持ち続けたり、回しながらColliderを足し引きしたりしない。
			// 経路探索のメッシュを組み立てる時に、動かない当たり判定を集めるのに使う。
			const std::vector<Component::Collider*>& GetColliders() const noexcept { return m_colliders; }

		private:
			// 同じ衝突ペアを重複して保持しないための集合。
			using CollisionPairSet = std::unordered_set<
				Collision::CollisionPair,
				Collision::CollisionPairHash>;

			// Instance()からのみ生成できるよう、コンストラクタを非公開にする。
			ColliderManager() = default;

			// 2つのポインタを一定の順序に並べ、比較可能なColliderPairを作る。
			static Collision::CollisionPair MakePair(
				Component::Collider* first,
				Component::Collider* second) noexcept;
			// 軸に沿った簡易境界（AABB）同士が重なっているかを判定する。
			static bool AabbOverlaps(
				const Component::AxisAlignedBoundingBox& first,
				const Component::AxisAlignedBoundingBox& second) noexcept;
			// 両方のLayerMaskが相手のLayerを許可しているかを判定する。
			static bool PassesLayerFilter(
				const Component::Collider& first,
				const Component::Collider& second) noexcept;

			// 指定したColliderが現在の管理リストに残っているかを判定する。
			bool IsRegistered(const Component::Collider* collider) const noexcept;
			// 1つの接触情報から、両Colliderそれぞれの視点の接触情報を保存する。
			void CacheContact(const Component::ContactManifold& contact);

			// 接触状態に対応するイベントを、衝突ペアの両方へ通知する。
			void NotifyEnter(const Collision::CollisionPair& pair);
			void NotifyStay(const Collision::CollisionPair& pair);
			void NotifyExit(const Collision::CollisionPair& pair);

			// 指定したColliderを含むペアを集合からすべて削除する。
			void RemovePairsContaining(
				CollisionPairSet& pairs,
				const Component::Collider* collider) noexcept;

			std::vector<Component::Collider*> m_colliders;	// Collider Componentが所有する非所有参照。
			CollisionPairSet m_previousPairs;				// Enter／Stay／Exitの判定に使う前フレームの接触ペア
			Collision::CollisionDetector m_collisionDetector;
			Collision::CollisionSolver m_collisionSolver;
		};
	} // namespace Manager
} // namespace Engine
