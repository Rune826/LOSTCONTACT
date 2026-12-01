#pragma once

#include <memory>

#include "../Collider.h"

namespace Engine {
	namespace Resource {
		class ModelResource;
	}

	namespace Component {
		class ModelRenderer;
		// 回転した箱を表すデータ。Axisは箱のローカル3軸をワールド空間で表す単位方向。
		struct OrientedBoundingBox {
			Vector3 Center = Vector3::Zero;
			Vector3 Axis[3] = { Vector3::UnitX, Vector3::UnitY, Vector3::UnitZ };
			Vector3 HalfExtents = Vector3(0.5f, 0.5f, 0.5f);
		};

		// Transformの位置・回転・Scaleに追従する、3D用の箱Collider。
		// 詳細判定用OBBと、候補抽出用にOBB全体を包むAABBを同時に更新する。
		class BoxCollider final : public Collider {
		public:
			BoxCollider() noexcept = default;
			explicit BoxCollider(
				const Vector3& size,
				const Vector3& center = Vector3::Zero) noexcept;
			// ModelRendererのモデル全体を包むサイズと中心へ自動調整する。
			explicit BoxCollider(ModelRenderer* modelRenderer) noexcept;

			void Init() override;
			void Uninit() override;

			// SizeとCenterはTransformから見たローカル座標で指定する。
			void SetSize(const Vector3& size) noexcept;
			const Vector3& GetSize() const noexcept { return m_size; }
			void SetCenter(const Vector3& center) noexcept { m_center = center; }
			const Vector3& GetCenter() const noexcept { return m_center; }
			void SetOffset(const Vector3& offset) noexcept { SetCenter(offset); }
			const Vector3& GetOffset() const noexcept { return GetCenter(); }

			// 現在のTransformからワールド境界を再計算する。
			bool SyncBounds() override;
			const AxisAlignedBoundingBox& GetBroadPhaseBounds() const noexcept override { return m_aabb; }
			ColliderShapeType GetShapeType() const noexcept override {
				return ColliderShapeType::Box;
			}

			const OrientedBoundingBox& GetWorldBounds() const noexcept { return m_obb; }

			const char* GetTypeName() const noexcept override { return "BoxCollider"; }
			void Reflect(Reflection::PropertyVisitor& visitor) override;
			bool HasValidBounds() const noexcept { return m_hasValidBounds; }

		private:
			// ModelRendererの共有モデルが差し替わった場合だけ、ローカル境界を再取得する。
			bool RefreshModelBounds();

			Vector3 m_size = Vector3::One;
			Vector3 m_center = Vector3::Zero;
			OrientedBoundingBox m_obb;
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
