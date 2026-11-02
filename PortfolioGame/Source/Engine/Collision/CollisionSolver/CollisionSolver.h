#pragma once

#include <span>

#include "../CollisionTypes.h"

namespace Engine {
	namespace Component {
		struct ContactManifold;
	}

	namespace Collision {
		class CollisionDetector;

		// ContactManifoldを再計算しながら、Colliderのめり込みを反復解消する。
		// 位置だけを補正し、速度・反発・摩擦の物理計算は行わない。
		class CollisionSolver final {
		public:
			// candidatesはBroad Phaseで作られた候補。各反復で本当に重なるか再判定する。
			void Solve(
				std::span<const CollisionPair> candidates,
				const CollisionDetector& detector) const;

		private:
			static void ResolvePenetration(
				const Component::ContactManifold& contact);
		};
	} // namespace Collision
} // namespace Engine
