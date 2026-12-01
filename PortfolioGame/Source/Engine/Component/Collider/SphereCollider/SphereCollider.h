#pragma once

#include "../Collider.h"

namespace Engine {
	namespace Component {
		// ワールド空間での球の中心と半径をまとめたデータ。
		struct BoundingSphere {
			Vector3 Center = Vector3::Zero;
			float Radius = 0.5f;
		};

		// Transformの位置・回転・Scaleに追従する、3D用の球Collider。
		// 非均一Scaleではモデル全体を覆うため、最大軸を半径へ適用する。
		class SphereCollider final : public Collider {
		public:
			SphereCollider() noexcept = default;
			explicit SphereCollider(
				float radius,
				const Vector3& center = Vector3::Zero) noexcept;

			// RadiusとCenterはTransformから見たローカル座標で指定する。
			void SetRadius(float radius) noexcept;
			float GetRadius() const noexcept { return m_radius; }
			void SetCenter(const Vector3& center) noexcept { m_center = center; }
			const Vector3& GetCenter() const noexcept { return m_center; }
			void SetOffset(const Vector3& offset) noexcept { SetCenter(offset); }
			const Vector3& GetOffset() const noexcept { return GetCenter(); }

			// 現在のTransformから球と、それを包むAABBを再計算する。
			bool SyncBounds() override;
			const AxisAlignedBoundingBox& GetBroadPhaseBounds() const noexcept override { return m_aabb; }
			ColliderShapeType GetShapeType() const noexcept override {
				return ColliderShapeType::Sphere;
			}

			const BoundingSphere& GetWorldBounds() const noexcept { return m_sphere; }

			const char* GetTypeName() const noexcept override { return "SphereCollider"; }
			void Reflect(Reflection::PropertyVisitor& visitor) override;
			bool HasValidBounds() const noexcept { return m_hasValidBounds; }

		private:
			float m_radius = 0.5f;
			Vector3 m_center = Vector3::Zero;
			BoundingSphere m_sphere;
			AxisAlignedBoundingBox m_aabb;
			bool m_hasValidBounds = false;
		};
	} // namespace Component
} // namespace Engine
