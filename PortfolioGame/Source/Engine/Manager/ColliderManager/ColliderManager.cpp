//! @file ColliderManager.cpp
//! @brief ColliderManagerの実装

#include "ColliderManager.h"

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>

#include "../../GameObject/GameObject.h"
#include "../../Utility/FrameProfiler/FrameProfiler.h"

namespace Engine {
		namespace Manager {
			namespace {
			//! AABBどうしを重なりとみなす許容誤差。
			//! @detail 境界がほぼ接している場合に、浮動小数点の誤差で候補から外れるのを防ぐ。
			constexpr float AabbTolerance = 1.0e-4f;
				//! レイの向きを正規化できるかを見分ける許容値（長さがこれ以下なら正規化しない）。
				constexpr float RayDirectionEpsilon = 1.0e-6f;
			//! ほぼ同距離のヒット順を安定させる許容値。
			constexpr float RayDistanceTolerance = 1.0e-5f;

			bool IsFiniteVector(const Vector3& value) noexcept;

			//----------------------------------------------------------------------------
			//! AABBの最小・最大の座標が、どれも有限かを調べる。
			//! @param [in] bounds 調べる箱
			//! @retval true  全部有限
			//! @retval false 無限大かNaNが混ざっている
			//----------------------------------------------------------------------------
			bool IsFiniteBounds(const Component::AxisAlignedBoundingBox& bounds) noexcept
			{
				return IsFiniteVector(bounds.Min) && IsFiniteVector(bounds.Max);
			}

			//----------------------------------------------------------------------------
			//! ベクトルの3成分が、どれも有限かを調べる。
			//! @param [in] value 調べるベクトル
			//! @retval true  3成分とも有限
			//! @retval false 無限大かNaNの成分がある
			//----------------------------------------------------------------------------
			bool IsFiniteVector(const Vector3& value) noexcept
			{
				return std::isfinite(value.x) &&
					std::isfinite(value.y) &&
					std::isfinite(value.z);
			}
		}

		//----------------------------------------------------------------------------
		//! 1フレームの衝突処理（境界同期・候補抽出・詳細判定・めり込み解消・通知）を行う。
		//! @detail GameObjectのUpdate後、LateUpdate前に1回だけ呼ぶ。
		//! 非アクティブなColliderと、境界を作れないColliderは、そのフレームの判定から外す。
		//----------------------------------------------------------------------------
		void ColliderManager::Update()
		{
			// 前フレームの接触情報を消し、Transform更新後の境界を各Colliderへ同期する。
			std::vector<Component::Collider*> activeColliders;
			activeColliders.reserve(m_colliders.size());
			for (Component::Collider* collider : m_colliders) {
				if (!collider) {
					continue;
				}

				collider->ClearContacts();
				if (collider->IsActive() && collider->SyncBounds() && IsFiniteBounds(collider->GetBroadPhaseBounds())) {
					activeColliders.push_back(collider);
				}
			}

			FrameProfiler& profiler = FrameProfiler::Instance();
			profiler.Add(FrameProfiler::Counter::Colliders, static_cast<std::uint32_t>(activeColliders.size()));

			// Broad Phase（大まかな判定）:
			// OBBを包む軽量なAABB判定を使い、負荷の高い詳細判定を行う組を絞り込む。
			//
			// 固定（動かない）Colliderどうしの組は調べない。どちらも動かないので押し戻しは起きず（Solverも飛ばす）、
			// 接触の通知も出さない決まりにする。ステージの壁・床・小物はほとんどが固定なので、調べる組は
			// 「全部の組み合わせ（約230個で約2.6万組）」から「動く物を含む組（数百組）」へ減る。
			// 候補の並び（＝Solverが解く順）は変えないよう、同じ二重ループの順のまま、固定どうしの組だけを飛ばす。
			std::vector<size_t> movingIndices;
			for (size_t index = 0; index < activeColliders.size(); ++index) {
				if (!activeColliders[index]->IsStatic()) {
					movingIndices.push_back(index);
				}
			}
			std::uint32_t testedPairs = 0;
			std::vector<Collision::CollisionPair> candidates;
			const auto testPair = [&](Component::Collider* first, Component::Collider* second) {
				++testedPairs;
				// 同じGameObjectに付いた形状同士は、自己衝突として扱わない。
				if (first->GetOwner() == second->GetOwner() || !PassesLayerFilter(*first, *second)) {
					return;
				}
				if (AabbOverlaps(first->GetBroadPhaseBounds(), second->GetBroadPhaseBounds())) {
					candidates.push_back(MakePair(first, second));
				}
			};
			// 自分より後ろにある「動くCollider」の、movingIndicesの中での位置。
			size_t nextMoving = 0;
			for (size_t firstIndex = 0; firstIndex < activeColliders.size(); ++firstIndex) {
				Component::Collider* first = activeColliders[firstIndex];
				while (nextMoving < movingIndices.size() && movingIndices[nextMoving] <= firstIndex) {
					++nextMoving;
				}
				if (first->IsStatic()) {
					// 固定の物は、自分より後ろの「動く物」とだけ調べる。
					for (size_t moving = nextMoving; moving < movingIndices.size(); ++moving) {
						testPair(first, activeColliders[movingIndices[moving]]);
					}
				}
				else {
					// 動く物は、自分より後ろの全部と調べる。
					for (size_t secondIndex = firstIndex + 1; secondIndex < activeColliders.size(); ++secondIndex) {
						testPair(first, activeColliders[secondIndex]);
					}
				}
			}
			// 大まかな判定で実際に調べた組（同じGameObject・レイヤーで外す組も含む）。
			profiler.Add(FrameProfiler::Counter::BroadPairs, testedPairs);

			profiler.Add(FrameProfiler::Counter::NarrowCandidates, static_cast<std::uint32_t>(candidates.size()));

			// Narrow Phase（詳細な判定）:
			// 候補の形状組み合わせに合う計算を行い、実際に接触するペアだけを残す。
			// 箱同士ではSAT（複数の軸へ投影して隙間がないか調べる方法）を使う。
			CollisionPairSet currentPairs;
			for (const Collision::CollisionPair& pair : candidates) {
				if (!IsRegistered(pair.First) || !IsRegistered(pair.Second)) {
					continue;
				}

				Component::ContactManifold contact;
				if (m_collisionDetector.GenerateContact(
					*pair.First,
					*pair.Second,
					contact)) {
					currentPairs.insert(pair);
					// ContactはSolver前の接触状態。LateUpdateでは面方向と速度停止に利用する。
					CacheContact(contact);
				}
			}

			profiler.Add(FrameProfiler::Counter::Contacts, static_cast<std::uint32_t>(currentPairs.size()));

			// 詳細判定を再計算しながら、Trigger以外のめり込みをSolverで解消する。
			m_collisionSolver.Solve(candidates, m_collisionDetector);

			// 前フレームにも存在したペアはStay、新しく接触したペアはEnterとして通知する。
			for (const Collision::CollisionPair& pair : currentPairs) {
				if (m_previousPairs.contains(pair)) {
					NotifyStay(pair);
				}
				else {
					NotifyEnter(pair);
				}
			}

			// 前フレームにだけ存在するペアは、接触が終了したためExitとして通知する。
			// 通知の中でColliderが外れるとm_previousPairsから消えるので、先に通知する組を写してから回す。
			std::vector<Collision::CollisionPair> exitedPairs;
			for (const Collision::CollisionPair& pair : m_previousPairs) {
				if (!currentPairs.contains(pair)) {
					exitedPairs.push_back(pair);
				}
			}
			for (const Collision::CollisionPair& pair : exitedPairs) {
				NotifyExit(pair);
			}

			// 通知の中でColliderが削除される可能性があるため、現存する組だけを保存する。
			for (auto pair = currentPairs.begin(); pair != currentPairs.end();) {
				if (!IsRegistered(pair->First) || !IsRegistered(pair->Second)) {
					pair = currentPairs.erase(pair);
				}
				else {
					++pair;
				}
			}
			m_previousPairs = std::move(currentPairs);
		}

		//----------------------------------------------------------------------------
		//! ColliderをColliderManagerの管理リストに追加する。すでに登録済みの場合は何もしない。
		//----------------------------------------------------------------------------
		void ColliderManager::AddCollider(Component::Collider* collider)
		{
			if (collider && !IsRegistered(collider)) {
				m_colliders.push_back(collider);
			}
		}

		//----------------------------------------------------------------------------
		//! ColliderをColliderManagerの管理リストから削除する。登録されていない場合は何もしない。
		//! @detail 前フレームの接触ペアと、他のColliderに残る今フレームの接触情報からも取り除く。
		//----------------------------------------------------------------------------
		void ColliderManager::RemoveCollider(Component::Collider* collider)
		{
			if (!collider) {
				return;
			}

			m_colliders.erase(
				std::remove(m_colliders.begin(), m_colliders.end(), collider),
				m_colliders.end());
			RemovePairsContaining(m_previousPairs, collider);

			// 他Colliderに残る今フレームの接触情報からも、破棄対象への参照を除く。
			for (Component::Collider* remaining : m_colliders) {
				if (remaining) {
					remaining->RemoveContactWith(collider);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! ColliderManagerの管理リストをクリアする。Colliderの登録状態と接触情報もリセットする。
		//----------------------------------------------------------------------------
		void ColliderManager::Clear() noexcept
		{
			for (Component::Collider* collider : m_colliders) {
				if (collider) {
					collider->m_isRegistered = false;
					collider->ClearContacts();
				}
			}
			m_colliders.clear();
			m_previousPairs.clear();
		}

		//----------------------------------------------------------------------------
		//! LayerMaskやTrigger設定を無視し、2つのColliderが実際にめり込んでいるか調べる。
		//! @detail 一時的に衝突を無効にした物を戻すときなど、通常の衝突対象から外した組の位置関係を確認するために使う。
		//----------------------------------------------------------------------------
		bool ColliderManager::Overlaps(
			Component::Collider* first,
			Component::Collider* second)
		{
			// 未登録ポインターはデリファレンスせず、破棄後の参照を安全に弾く。
			if (!first || !second || first == second ||
				!IsRegistered(first) || !IsRegistered(second)) {
				return false;
			}

			if (!first->IsActive() || !second->IsActive() ||
				first->GetOwner() == second->GetOwner()) {
				return false;
			}

			// 通常更新より前から呼ばれても、現在のTransformを使えるよう境界を同期する。
			if (!first->SyncBounds() || !second->SyncBounds() ||
				!AabbOverlaps(
					first->GetBroadPhaseBounds(),
					second->GetBroadPhaseBounds())) {
				return false;
			}

			Component::ContactManifold contact;
			if (!m_collisionDetector.GenerateContact(*first, *second, contact)) {
				return false;
			}

			// 面が触れているだけなら外へ抜けたとみなし、実際のめり込みだけをtrueにする。
			return contact.PenetrationDepth > 0.0f;
		}

		//----------------------------------------------------------------------------
		//! 指定レイヤーのColliderから、レイが最初に当たる1件だけを返す。
		//! @detail queryMaskはColliderの所属Layerにだけ使い、物理衝突用LayerMaskは参照しない。
		//! filterを渡すと、条件を満たさないColliderを飛ばして次の候補を調べる。
		//! Trigger（通り抜けられる判定）は、押し戻しや接地と同じく既定では対象にしない。includeTriggersで含める。
		//! 非アクティブなColliderも対象にしない。
		//----------------------------------------------------------------------------
		bool ColliderManager::Raycast(
			const Vector3& origin,
			const Vector3& direction,
			float maxDistance,
			LayerMask queryMask,
			Collision::RaycastHit& hit,
			const Component::Collider* ignoredCollider,
			const RaycastFilter& filter,
			bool includeTriggers)
		{
			// 失敗時に呼び出し側が前回結果を誤用しないよう、最初に必ず初期化する。
			hit = {};
			if (!IsFiniteVector(origin) ||
				!IsFiniteVector(direction) ||
				!std::isfinite(maxDistance) ||
				maxDistance <= 0.0f ||
				queryMask.IsEmpty()) {
				return false;
			}

			const float directionLengthSquared = direction.LengthSquared();
			if (!std::isfinite(directionLengthSquared) ||
				directionLengthSquared <=
					RayDirectionEpsilon * RayDirectionEpsilon) {
				return false;
			}

			const Vector3 normalizedDirection =
				direction / std::sqrt(directionLengthSquared);
			if (!IsFiniteVector(normalizedDirection)) {
				return false;
			}

			FrameProfiler& profiler = FrameProfiler::Instance();
			profiler.Add(FrameProfiler::Counter::Raycasts);
			// 登録順に全対象を調べ、距離が短い候補だけを残す。
			bool found = false;
			float closestDistance =
				(std::numeric_limits<float>::max)();
			for (Component::Collider* collider : m_colliders) {
				if (!collider ||
					collider == ignoredCollider ||
					!collider->IsActive() ||
					(!includeTriggers && collider->IsTrigger()) ||
					!queryMask.Contains(collider->GetLayer())) {
					continue;
				}

				// 呼び出し側が除外した対象は、遮蔽物として数えずに素通しする。
				if (filter && !filter(*collider)) {
					continue;
				}

				profiler.Add(FrameProfiler::Counter::RaycastTargets);
				// Updateより先に呼ばれても、現在のTransform位置で判定する。
				if (!collider->SyncBounds()) {
					continue;
				}

				Collision::RaycastHit candidate;
				if (!m_collisionDetector.Raycast(
					*collider,
					origin,
					normalizedDirection,
					maxDistance,
					candidate)) {
					continue;
				}

				// 同距離なら登録順を維持し、結果をフレームごとに揺らさない。
				if (found &&
					candidate.Distance >=
						closestDistance - RayDistanceTolerance) {
					continue;
				}

				hit = candidate;
				closestDistance = candidate.Distance;
				found = true;
			}

			return found;
		}

		//----------------------------------------------------------------------------
		//! 2つのポインタを一定の順序に並べ、比較可能なCollisionPairを作る。
		//----------------------------------------------------------------------------
		Collision::CollisionPair ColliderManager::MakePair(
			Component::Collider* first,
			Component::Collider* second) noexcept
		{
			// 必ず同じ並びで保存し、MakePair(A, B)とMakePair(B, A)を同じペアにする。
			if (std::less<Component::Collider*>{}(second, first)) {
				std::swap(first, second);
			}
			return { first, second };
		}

		//----------------------------------------------------------------------------
		//! 軸に沿った簡易境界（AABB）同士が重なっているかを判定する。
		//! @detail X・Y・Zの全軸で範囲が重なっている場合だけ、AABB同士が接触しているとみなす。
		//----------------------------------------------------------------------------
		bool ColliderManager::AabbOverlaps(
			const Component::AxisAlignedBoundingBox& first,
			const Component::AxisAlignedBoundingBox& second) noexcept
		{
			return first.Min.x <= second.Max.x + AabbTolerance &&
				first.Max.x + AabbTolerance >= second.Min.x &&
				first.Min.y <= second.Max.y + AabbTolerance &&
				first.Max.y + AabbTolerance >= second.Min.y &&
				first.Min.z <= second.Max.z + AabbTolerance &&
				first.Max.z + AabbTolerance >= second.Min.z;
		}

		//----------------------------------------------------------------------------
		//! 両方のLayerMaskが相手のLayerを許可しているかを判定する。
		//! @detail お互いのLayerMaskが相手のLayerを許可しているか判定する。双方の設定が一致した組だけを通す。
		//----------------------------------------------------------------------------
		bool ColliderManager::PassesLayerFilter(
			const Component::Collider& first,
			const Component::Collider& second) noexcept
		{
			// 一方だけが許可していても衝突させず、双方の設定が一致した組だけを通す。
			return first.GetLayerMask().Contains(second.GetLayer()) &&
				second.GetLayerMask().Contains(first.GetLayer());
		}

		//----------------------------------------------------------------------------
		//! 指定したColliderが現在の管理リストに残っているかを判定する。
		//! @detail 一覧を線形検索する。ポインターの値を比べるだけで、デリファレンスはしない。
		//----------------------------------------------------------------------------
		bool ColliderManager::IsRegistered(const Component::Collider* collider) const noexcept
		{
			// イベント通知中に削除されたColliderへアクセスしないため、必要な箇所で再確認する。
			return collider && std::find(m_colliders.begin(), m_colliders.end(), collider) != m_colliders.end();
		}

		//----------------------------------------------------------------------------
		//! 1つの接触情報から、両Colliderそれぞれの視点の接触情報を保存する。
		//! @detail SelfかOtherが無ければ何もしない。
		//----------------------------------------------------------------------------
		void ColliderManager::CacheContact(const Component::ContactManifold& contact)
		{
			if (!contact.Self || !contact.Other) {
				return;
			}

			// GenerateContactが作ったSelf視点の情報を、そのままSelfへ保存する。
			contact.Self->AddContact(contact);

			// Other側では相手と法線の向きが逆になるため、反転した情報を保存する。
			Component::ContactManifold reverseContact = contact;
			reverseContact.Self = contact.Other;
			reverseContact.Other = contact.Self;
			reverseContact.Normal = -contact.Normal;
			contact.Other->AddContact(reverseContact);
		}

		//----------------------------------------------------------------------------
		//! 接触が始まった組の両方へ、OnCollisionEnterとOnCollisionを通知する。
		//! @detail First側のGameObjectへ先に、続けてSecond側へ通知する。
		//----------------------------------------------------------------------------
		void ColliderManager::NotifyEnter(
			const Collision::CollisionPair& pair)
		{
			// コールバック内でColliderが削除される可能性があるため、通知のたびに登録状態を確認する。
			if (IsRegistered(pair.First) && IsRegistered(pair.Second) && pair.First->GetOwner()) {
				pair.First->GetOwner()->OnCollisionEnter(pair.Second);
				// Enter内で自身が削除される場合があるため、続けて参照する前に再確認する。
				if (IsRegistered(pair.First) && IsRegistered(pair.Second) && pair.First->GetOwner()) {
					pair.First->GetOwner()->OnCollision(pair.Second);
				}
			}
			if (IsRegistered(pair.First) && IsRegistered(pair.Second) && pair.Second->GetOwner()) {
				pair.Second->GetOwner()->OnCollisionEnter(pair.First);
				if (IsRegistered(pair.First) && IsRegistered(pair.Second) && pair.Second->GetOwner()) {
					pair.Second->GetOwner()->OnCollision(pair.First);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 接触が続いている組の両方へ、OnCollisionStayとOnCollisionを通知する。
		//! @detail First側のGameObjectへ先に、続けてSecond側へ通知する。
		//----------------------------------------------------------------------------
		void ColliderManager::NotifyStay(
			const Collision::CollisionPair& pair)
		{
			// Stayと共通のOnCollisionを順番に通知し、途中で削除された場合は以降を呼ばない。
			if (IsRegistered(pair.First) && IsRegistered(pair.Second) && pair.First->GetOwner()) {
				pair.First->GetOwner()->OnCollisionStay(pair.Second);
				if (IsRegistered(pair.First) && IsRegistered(pair.Second) && pair.First->GetOwner()) {
					pair.First->GetOwner()->OnCollision(pair.Second);
				}
			}
			if (IsRegistered(pair.First) && IsRegistered(pair.Second) && pair.Second->GetOwner()) {
				pair.Second->GetOwner()->OnCollisionStay(pair.First);
				if (IsRegistered(pair.First) && IsRegistered(pair.Second) && pair.Second->GetOwner()) {
					pair.Second->GetOwner()->OnCollision(pair.First);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 接触が終わった組の両方へ、OnCollisionExitを通知する。
		//! @detail 両方がまだ登録されている時だけ通知する。片方が外れていれば、もう片方へも通知しない。
		//----------------------------------------------------------------------------
		void ColliderManager::NotifyExit(
			const Collision::CollisionPair& pair)
		{
			// Exitは現在も管理されているColliderにだけ通知し、破棄済みの参照には触れない。
			if (IsRegistered(pair.First) && IsRegistered(pair.Second) && pair.First->GetOwner()) {
				pair.First->GetOwner()->OnCollisionExit(pair.Second);
			}
			if (IsRegistered(pair.First) && IsRegistered(pair.Second) && pair.Second->GetOwner()) {
				pair.Second->GetOwner()->OnCollisionExit(pair.First);
			}
		}

		//----------------------------------------------------------------------------
		//! 指定したColliderを含むペアを集合からすべて削除する。
		//----------------------------------------------------------------------------
		void ColliderManager::RemovePairsContaining(
			CollisionPairSet& pairs,
			const Component::Collider* collider) noexcept
		{
			// erase後の次要素を戻り値で受け取り、走査を続ける。
			for (auto pair = pairs.begin(); pair != pairs.end();) {
				if (pair->First == collider || pair->Second == collider) {
					pair = pairs.erase(pair);
				}
				else {
					++pair;
				}
			}
		}
	} // namespace Manager
} // namespace Engine
