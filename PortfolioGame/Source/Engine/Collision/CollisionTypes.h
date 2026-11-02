#pragma once

#include <cstddef>
#include <functional>

#include "../Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Collider;
	}

	namespace Collision {
		// レイがColliderへ最初に当たった位置と向きを表す。
		// ColliderManagerが最短の結果を選び、呼び出し側へこの値を返す。
		struct RaycastHit {
			Component::Collider* HitCollider = nullptr;	// ヒットしたCollider。所有権は持たない。
			Vector3 Point = Vector3::Zero;				// ワールド座標のヒット位置。
			Vector3 Normal = Vector3::Zero;				// 外側向きの単位法線。原点が内部ならレイと逆向き。
			float Distance = 0.0f;						// レイ原点からのワールド距離。
		};

		// 1組のColliderを一定順序で保持し、ManagerとSolverの間で共有する。
		// First・SecondはManagerが所有せず、登録中のColliderだけを指す。
		struct CollisionPair {
			Component::Collider* First = nullptr;
			Component::Collider* Second = nullptr;

			bool operator==(const CollisionPair& other) const noexcept
			{
				return First == other.First && Second == other.Second;
			}
		};

		// unordered_setでCollisionPairを検索するためのハッシュ値を作る。
		// MakePairで並びを統一しているため、A-BとB-Aは同じキーになる。
		struct CollisionPairHash {
			std::size_t operator()(const CollisionPair& pair) const noexcept
			{
				const std::size_t firstHash =
					std::hash<Component::Collider*>{}(pair.First);
				const std::size_t secondHash =
					std::hash<Component::Collider*>{}(pair.Second);
				return firstHash ^
					(secondHash + 0x9e3779b9u +
						(firstHash << 6) + (firstHash >> 2));
			}
		};
	} // namespace Collision
} // namespace Engine
