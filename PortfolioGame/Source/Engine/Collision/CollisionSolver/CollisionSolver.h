//! @file CollisionSolver.h
//! @brief Colliderのめり込みを位置の補正で解くCollisionSolver

#pragma once

#include <span>

#include "../CollisionTypes.h"

namespace Engine {
	namespace Component {
		struct ContactManifold;
	}

	namespace Collision {
		class CollisionDetector;

		//! ContactManifoldを再計算しながら、Colliderのめり込みを反復解消する。
		//! @detail 位置だけを補正し、速度・反発・摩擦の物理計算は行わない。
		class CollisionSolver final {
		public:
			//  候補の組のめり込みを、決まった回数まで繰り返して押し戻す。
			//! @param [in] candidates Broad Phaseで作られた候補。各反復で本当に重なるか再判定する
			//! @param [in] detector   接触情報を作る判定器
			void Solve(
				std::span<const CollisionPair> candidates,
				const CollisionDetector& detector) const;

		private:
			//  1つの接触のめり込みの分だけ、2つのColliderのTransformを動かす。
			//! @param [in] contact 押し戻す接触。NormalはSelfからOtherへ向く
			static void ResolvePenetration(
				const Component::ContactManifold& contact);
		};
	} // namespace Collision
} // namespace Engine
