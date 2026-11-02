#pragma once

#include "../CollisionTypes.h"
#include "../../Component/Collider/Collider.h"

namespace Engine {
	namespace Component {
		class BoxCollider;
		class CapsuleCollider;
		class SphereCollider;
	}

	namespace Collision {
		// Colliderの形状組み合わせを振り分け、詳細な接触情報を作る。
		// Transform同期やレイヤー絞り込みは行わず、計算済みのワールド境界だけを扱う。
		class CollisionDetector final {
		public:
			// 接触時はSelf=first、Other=second、Normal=firstからsecondの向きで返す。
			bool GenerateContact(
				Component::Collider& first,
				Component::Collider& second,
				Component::ContactManifold& contact) const;

			// 1つのColliderとレイの交差を調べ、形状表面で最初のヒット情報を返す。
			// 原点が形状内部なら距離0、法線はレイと逆向きになる。
			bool Raycast(
				Component::Collider& collider,
				const Vector3& origin,
				const Vector3& direction,
				float maxDistance,
				RaycastHit& hit) const noexcept;

		private:
			// 引数の形状順を入れ替えて共通判定を使った場合、Self・Other・Normalを戻す。
			static void ReverseContact(
				const Component::ContactManifold& source,
				Component::Collider& first,
				Component::Collider& second,
				Component::ContactManifold& destination) noexcept;

			// 形状の組み合わせごとに、接触法線・めり込み量・代表接触点を計算する。
			static bool GenerateBoxBoxContact(
				Component::BoxCollider& first,
				Component::BoxCollider& second,
				Component::ContactManifold& contact);
			static bool GenerateSphereSphereContact(
				Component::SphereCollider& first,
				Component::SphereCollider& second,
				Component::ContactManifold& contact);
			static bool GenerateSphereBoxContact(
				Component::SphereCollider& sphere,
				Component::BoxCollider& box,
				Component::ContactManifold& contact);
			static bool GenerateCapsuleCapsuleContact(
				Component::CapsuleCollider& first,
				Component::CapsuleCollider& second,
				Component::ContactManifold& contact);
			static bool GenerateCapsuleSphereContact(
				Component::CapsuleCollider& capsule,
				Component::SphereCollider& sphere,
				Component::ContactManifold& contact);
			static bool GenerateCapsuleBoxContact(
				Component::CapsuleCollider& capsule,
				Component::BoxCollider& box,
				Component::ContactManifold& contact);
		};
	} // namespace Collision
} // namespace Engine
