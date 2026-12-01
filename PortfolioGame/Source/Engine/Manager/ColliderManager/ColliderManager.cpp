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
			// 境界がほぼ接している場合に、浮動小数点の誤差で候補から外れるのを防ぐ。
			constexpr float AabbTolerance = 1.0e-4f;
				// レイの正規化可否と、ほぼ同距離のヒット順を安定させる許容値。
				constexpr float RayDirectionEpsilon = 1.0e-6f;
			constexpr float RayDistanceTolerance = 1.0e-5f;

			bool IsFiniteVector(const Vector3& value) noexcept;

			bool IsFiniteBounds(const Component::AxisAlignedBoundingBox& bounds) noexcept
			{
				return IsFiniteVector(bounds.Min) && IsFiniteVector(bounds.Max);
			}

			bool IsFiniteVector(const Vector3& value) noexcept
			{
				return std::isfinite(value.x) &&
					std::isfinite(value.y) &&
					std::isfinite(value.z);
			}
		}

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

		// ColliderをColliderManagerの管理リストに追加する。すでに登録済みの場合は何もしない。
		void ColliderManager::AddCollider(Component::Collider* collider)
		{
			if (collider && !IsRegistered(collider)) {
				m_colliders.push_back(collider);
			}
		}

		// ColliderをColliderManagerの管理リストから削除する。登録されていない場合は何もしない。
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

		// ColliderManagerの管理リストをクリアする。Colliderの登録状態と接触情報もリセットする。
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

		// X・Y・Zの全軸で範囲が重なっている場合だけ、AABB同士が接触しているとみなす。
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

		// お互いのLayerMaskが相手のLayerを許可しているか判定する。双方の設定が一致した組だけを通す。
		bool ColliderManager::PassesLayerFilter(
			const Component::Collider& first,
			const Component::Collider& second) noexcept
		{
			// 一方だけが許可していても衝突させず、双方の設定が一致した組だけを通す。
			return first.GetLayerMask().Contains(second.GetLayer()) &&
				second.GetLayerMask().Contains(first.GetLayer());
		}

		bool ColliderManager::IsRegistered(const Component::Collider* collider) const noexcept
		{
			// イベント通知中に削除されたColliderへアクセスしないため、必要な箇所で再確認する。
			return collider && std::find(m_colliders.begin(), m_colliders.end(), collider) != m_colliders.end();
		}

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
