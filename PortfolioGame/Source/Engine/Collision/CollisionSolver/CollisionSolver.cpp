//! @file CollisionSolver.cpp
//! @brief CollisionSolverの実装

#include "CollisionSolver.h"

#include "../CollisionDetector/CollisionDetector.h"
#include "../../Component/Collider/Collider.h"
#include "../../Component/Transform/Transform.h"

namespace Engine {
	namespace Collision {
		namespace {
			//! これ以下のめり込みは押し戻さない。
			//! @detail ごく小さいめり込みを無視し、不要な位置更新を防ぐ。
			constexpr float ResolutionEpsilon = 1.0e-6f;
			//! 複数のColliderに同時接触した場合の押し戻し回数。
			constexpr std::size_t SolverIterations = 4;
		}

		//----------------------------------------------------------------------------
		//! 候補の組のめり込みを、決まった回数まで繰り返して押し戻す。
		//! @detail Triggerを含む組と、固定物どうしの組は押し戻さない。
		//! ある反復で1つも動かなければ、残りの反復を打ち切る。
		//----------------------------------------------------------------------------
		void CollisionSolver::Solve(
			std::span<const CollisionPair> candidates,
			const CollisionDetector& detector) const
		{
			// 1回の補正で別のColliderへ押し込まれる場合があるため、同じ候補を複数回解く。
			for (std::size_t iteration = 0;
				iteration < SolverIterations;
				++iteration) {
				bool resolvedAny = false;
				for (const CollisionPair& pair : candidates) {
					Component::Collider* first = pair.First;
					Component::Collider* second = pair.Second;
					if (!first || !second ||
						first->IsTrigger() || second->IsTrigger() ||
						(first->IsStatic() && second->IsStatic())) {
						continue;
					}

					// 前の補正で位置が変わるため、保存済みContactではなく現在位置から再計算する。
					Component::ContactManifold contact;
					if (!detector.GenerateContact(
						*first,
						*second,
						contact) ||
						contact.PenetrationDepth <=
							ResolutionEpsilon) {
						continue;
					}

					ResolvePenetration(contact);
					// 後続ペアが補正後の形状を使えるよう、AABBと詳細境界をすぐ同期する。
					first->SyncBounds();
					second->SyncBounds();
					resolvedAny = true;
				}

				// この反復で動いたColliderがなければ、残りの反復は不要。
				if (!resolvedAny) {
					break;
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 1つの接触のめり込みの分だけ、2つのColliderのTransformを動かす。
		//! @detail 固定物は動かさず、もう片方だけを全部動かす。どちらも動く物なら半分ずつ動かす。
		//! ColliderかTransformが欠けていれば何もしない。
		//----------------------------------------------------------------------------
		void CollisionSolver::ResolvePenetration(
			const Component::ContactManifold& contact)
		{
			Component::Collider* first = contact.Self;
			Component::Collider* second = contact.Other;
			if (!first || !second) {
				return;
			}

			Component::Transform* firstTransform =
				first->GetTransform();
			Component::Transform* secondTransform =
				second->GetTransform();
			if (!firstTransform || !secondTransform) {
				return;
			}

			// Normalはfirstからsecondへ向くため、firstは逆、secondは同方向へ動かす。
			const Vector3 correction =
				contact.Normal * contact.PenetrationDepth;
			// 固定物は動かさず、動く物同士なら補正量を半分ずつ分ける。
			if (first->IsStatic()) {
				secondTransform->SetPosition(
					secondTransform->GetPosition() + correction);
			}
			else if (second->IsStatic()) {
				firstTransform->SetPosition(
					firstTransform->GetPosition() - correction);
			}
			else {
				firstTransform->SetPosition(
					firstTransform->GetPosition() -
					correction * 0.5f);
				secondTransform->SetPosition(
					secondTransform->GetPosition() +
					correction * 0.5f);
			}
		}
	} // namespace Collision
} // namespace Engine
