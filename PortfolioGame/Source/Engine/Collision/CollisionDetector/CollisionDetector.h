//! @file CollisionDetector.h
//! @brief Colliderどうしの接触情報と、レイとColliderの交差を求めるCollisionDetector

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
		//! Colliderの形状組み合わせを振り分け、詳細な接触情報を作る。
		//! @detail Transform同期やレイヤー絞り込みは行わず、計算済みのワールド境界だけを扱う。
		class CollisionDetector final {
		public:
			//  2つのColliderが重なっているかを調べ、重なっていれば接触情報を作る。
			//! @param [in,out] first   1つ目のCollider。接触情報のSelfになる
			//! @param [in,out] second  2つ目のCollider。接触情報のOtherになる
			//! @param [out]    contact 接触情報。Self=first、Other=second、Normal=firstからsecondの向き
			//! @retval true  重なっている。contactに書き込んだ
			//! @retval false 重なっていない・形状の組み合わせに対応していない
			bool GenerateContact(
				Component::Collider& first,
				Component::Collider& second,
				Component::ContactManifold& contact) const;

			//  1つのColliderとレイの交差を調べ、形状表面で最初のヒット情報を返す。
			//! @param [in,out] collider    調べるCollider。hitのHitColliderに入る
			//! @param [in]     origin      レイの原点（ワールド）
			//! @param [in]     direction   レイの向き。長さは問わない
			//! @param [in]     maxDistance 調べる最大距離（ワールド）
			//! @param [out]    hit         当たった位置と向き。原点が形状内部なら距離0、法線はレイと逆向き
			//! @retval true  maxDistanceまでの間で当たった
			//! @retval false 当たらない・引数や形状の境界が正しくない
			bool Raycast(
				Component::Collider& collider,
				const Vector3& origin,
				const Vector3& direction,
				float maxDistance,
				RaycastHit& hit) const noexcept;

		private:
			//  引数の形状順を入れ替えて共通判定を使った場合、Self・Other・Normalを戻す。
			//! @param [in]     source      入れ替えた順で作った接触情報
			//! @param [in,out] first       元の順の1つ目のCollider。Selfになる
			//! @param [in,out] second      元の順の2つ目のCollider。Otherになる
			//! @param [out]    destination 元の順へ戻した接触情報
			static void ReverseContact(
				const Component::ContactManifold& source,
				Component::Collider& first,
				Component::Collider& second,
				Component::ContactManifold& destination) noexcept;

			//--------------------------------------------------------------
			//! @name 形状の組み合わせごとの接触
			//! @detail 形状の組み合わせごとに、接触法線・めり込み量・代表接触点を計算する。
			//! どれも、重なっていればcontactへ書き込んでtrueを返す。
			//--------------------------------------------------------------
			//!@{

			//  2つの箱の接触を、分離軸で求める。
			//! @param [in,out] first   1つ目の箱。Selfになる
			//! @param [in,out] second  2つ目の箱。Otherになる
			//! @param [out]    contact 接触情報
			//! @retval true  重なっている
			//! @retval false 重なっていない・どちらかの境界を作れていない（HasValidBoundsがfalse）
			static bool GenerateBoxBoxContact(
				Component::BoxCollider& first,
				Component::BoxCollider& second,
				Component::ContactManifold& contact);
			//  2つの球の接触を求める。
			//! @param [in,out] first   1つ目の球。Selfになる
			//! @param [in,out] second  2つ目の球。Otherになる
			//! @param [out]    contact 接触情報
			//! @retval true  重なっている
			//! @retval false 重なっていない・どちらかの境界を作れていない（HasValidBoundsがfalse）
			static bool GenerateSphereSphereContact(
				Component::SphereCollider& first,
				Component::SphereCollider& second,
				Component::ContactManifold& contact);
			//  球と箱の接触を求める。
			//! @param [in,out] sphereCollider 球。Selfになる
			//! @param [in,out] boxCollider    箱。Otherになる
			//! @param [out]    contact 接触情報
			//! @retval true  重なっている
			//! @retval false 重なっていない・どちらかの境界を作れていない（HasValidBoundsがfalse）
			static bool GenerateSphereBoxContact(
				Component::SphereCollider& sphere,
				Component::BoxCollider& box,
				Component::ContactManifold& contact);
			//  2つのカプセルの接触を、中心線どうしの最近点で求める。
			//! @param [in,out] first   1つ目のカプセル。Selfになる
			//! @param [in,out] second  2つ目のカプセル。Otherになる
			//! @param [out]    contact 接触情報
			//! @retval true  重なっている
			//! @retval false 重なっていない・どちらかの境界を作れていない（HasValidBoundsがfalse）
			static bool GenerateCapsuleCapsuleContact(
				Component::CapsuleCollider& first,
				Component::CapsuleCollider& second,
				Component::ContactManifold& contact);
			//  カプセルと球の接触を、中心線上の最近点で求める。
			//! @param [in,out] capsuleCollider カプセル。Selfになる
			//! @param [in,out] sphereCollider  球。Otherになる
			//! @param [out]    contact 接触情報
			//! @retval true  重なっている
			//! @retval false 重なっていない・どちらかの境界を作れていない（HasValidBoundsがfalse）
			static bool GenerateCapsuleSphereContact(
				Component::CapsuleCollider& capsule,
				Component::SphereCollider& sphere,
				Component::ContactManifold& contact);
			//  カプセルと箱の接触を求める。
			//! @param [in,out] capsuleCollider カプセル。Selfになる
			//! @param [in,out] boxCollider     箱。Otherになる
			//! @param [out]    contact 接触情報
			//! @retval true  重なっている
			//! @retval false 重なっていない・どちらかの境界を作れていない（HasValidBoundsがfalse）
			static bool GenerateCapsuleBoxContact(
				Component::CapsuleCollider& capsule,
				Component::BoxCollider& box,
				Component::ContactManifold& contact);

			//!@}
		};
	} // namespace Collision
} // namespace Engine
