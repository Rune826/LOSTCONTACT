#pragma once

#include <memory>

#include "../Collider.h"

namespace Engine {
	namespace Resource {
		class ModelResource;
	}

	namespace Component {
		class ModelRenderer;

		// ワールド空間でのカプセル中心線と半径をまとめたデータ。
		// PointA・PointBは円柱部分の両端で、その外側へ半球が付く。
		struct BoundingCapsule {
			Vector3 Center = Vector3::Zero;
			Vector3 PointA = Vector3(0.0f, -0.5f, 0.0f);
			Vector3 PointB = Vector3(0.0f, 0.5f, 0.0f);
			Vector3 Axis = Vector3::UnitY;
			float Radius = 0.5f;
		};

		// TransformのローカルY軸を長軸にする、3D用のカプセルCollider。
		// 詳細判定用Capsuleと、候補抽出用AABBを同時に更新する。
		class CapsuleCollider final : public Collider {
		public:
			CapsuleCollider() noexcept = default;
			CapsuleCollider(
				float radius,
				float height,
				const Vector3& center = Vector3::Zero) noexcept;
			// ModelRendererのモデル全体を包む半径・高さ・中心へ自動調整する。
			explicit CapsuleCollider(ModelRenderer* modelRenderer) noexcept;

			void Init() override;
			void Uninit() override;

			// Heightは上下の半球を含む全高。Radiusの直径より小さくならない。
			void SetRadius(float radius) noexcept;
			float GetRadius() const noexcept { return m_radius; }
			void SetHeight(float height) noexcept;
			float GetHeight() const noexcept { return m_height; }

			// CenterはTransformから見たローカル座標で指定する。
			void SetCenter(const Vector3& center) noexcept { m_center = center; }
			const Vector3& GetCenter() const noexcept { return m_center; }
			void SetOffset(const Vector3& offset) noexcept { SetCenter(offset); }
			const Vector3& GetOffset() const noexcept { return GetCenter(); }

			// 現在のTransformから中心線・半径・AABBを再計算する。
			bool SyncBounds() override;
			const AxisAlignedBoundingBox& GetBroadPhaseBounds() const noexcept override {
				return m_aabb;
			}
			ColliderShapeType GetShapeType() const noexcept override {
				return ColliderShapeType::Capsule;
			}

			const BoundingCapsule& GetWorldBounds() const noexcept { return m_capsule; }

			const char* GetTypeName() const noexcept override { return "CapsuleCollider"; }
			void Reflect(Reflection::PropertyVisitor& visitor) override;
			bool HasValidBounds() const noexcept { return m_hasValidBounds; }

		private:
			// ModelRendererの共有モデルが差し替わった場合だけ、ローカル境界を再取得する。
			bool RefreshModelBounds();

			float m_radius = 0.5f;
			float m_height = 2.0f;
			Vector3 m_center = Vector3::Zero;
			BoundingCapsule m_capsule;
			AxisAlignedBoundingBox m_aabb;
			ModelRenderer* m_modelRenderer = nullptr; // 自動フィット対象。所有権は持たない。
			std::weak_ptr<Resource::ModelResource> m_fittedModel;
			bool m_useModelBounds = false;
			bool m_isAutoFitTargetValid = true;
			bool m_hasReportedAutoFitError = false;
			bool m_hasValidBounds = false;
		};
	} // namespace Component
} // namespace Engine
