//! @file SphereCollider.h
//! @brief 球の当たり判定SphereColliderと、球のデータBoundingSphere

#pragma once

#include "../Collider.h"

namespace Engine {
	namespace Component {
		//! ワールド空間での球の中心と半径をまとめたデータ。
		struct BoundingSphere {
			Vector3 Center = Vector3::Zero;	//!< 中心（ワールド）
			float Radius = 0.5f;			//!< 半径（ワールド）
		};

		//! Transformの位置・回転・Scaleに追従する、3D用の球Collider。
		//! @detail 非均一Scaleではモデル全体を覆うため、最大軸を半径へ適用する。
		class SphereCollider final : public Collider {
		public:
			SphereCollider() noexcept = default;
			//  半径と中心を指定して作る。
			//! @param [in] radius 半径。負なら絶対値にする
			//! @param [in] center 中心（Transformから見たローカル）
			explicit SphereCollider(
				float radius,
				const Vector3& center = Vector3::Zero) noexcept;

			//--------------------------------------------------------------
			//! @name 半径と中心
			//! @detail RadiusとCenterはTransformから見たローカル座標で指定する。
			//--------------------------------------------------------------
			//!@{

			//  半径を設定する。
			//! @param [in] radius 半径。負なら絶対値にする
			void SetRadius(float radius) noexcept;
			//! 半径を返す。
			//! @return 半径（Transformの拡大率を掛ける前）
			float GetRadius() const noexcept { return m_radius; }
			//! 中心を設定する。
			//! @param [in] center 中心（Transformから見たローカル）
			void SetCenter(const Vector3& center) noexcept { m_center = center; }
			//! 中心を返す。
			//! @return 中心（Transformから見たローカル）
			const Vector3& GetCenter() const noexcept { return m_center; }
			//! 中心を設定する（SetCenterと同じ）。
			//! @param [in] offset 中心（Transformから見たローカル）
			void SetOffset(const Vector3& offset) noexcept { SetCenter(offset); }
			//! 中心を返す（GetCenterと同じ）。
			//! @return 中心（Transformから見たローカル）
			const Vector3& GetOffset() const noexcept { return GetCenter(); }

			//!@}

			//  現在のTransformから球と、それを包むAABBを再計算する。
			//! @retval true  境界を作れた
			//! @retval false Transformが無い・半径がほぼ0
			bool SyncBounds() override;
			//! 候補抽出用の、球を包むAABBを返す。
			//! @return 直前のSyncBoundsで作ったAABB（ワールド）
			const AxisAlignedBoundingBox& GetBroadPhaseBounds() const noexcept override { return m_aabb; }
			//! 形状の種類を返す。
			//! @return ColliderShapeType::Sphere
			ColliderShapeType GetShapeType() const noexcept override {
				return ColliderShapeType::Sphere;
			}

			//! 詳細判定用の球を返す。
			//! @return 直前のSyncBoundsで作った球（ワールド）
			const BoundingSphere& GetWorldBounds() const noexcept { return m_sphere; }

			//! 型名「SphereCollider」を返す。
			//! @return "SphereCollider"
			const char* GetTypeName() const noexcept override { return "SphereCollider"; }
			//  半径と中心を、表示だけの値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手
			void Reflect(Reflection::PropertyVisitor& visitor) override;
			//! 直前のSyncBoundsで、境界を作れたかを返す。
			//! @retval true  作れた。GetWorldBoundsとGetBroadPhaseBoundsが使える
			//! @retval false 作れなかった・まだ作っていない
			bool HasValidBounds() const noexcept { return m_hasValidBounds; }

		private:
			float m_radius = 0.5f;				//!< 半径（Transformの拡大率を掛ける前）
			Vector3 m_center = Vector3::Zero;	//!< 中心（Transformから見たローカル）
			BoundingSphere m_sphere;			//!< 詳細判定用の球（ワールド）
			AxisAlignedBoundingBox m_aabb;		//!< 候補抽出用の、球を包む箱（ワールド）
			bool m_hasValidBounds = false;		//!< 直前のSyncBoundsで境界を作れたか
		};
	} // namespace Component
} // namespace Engine
