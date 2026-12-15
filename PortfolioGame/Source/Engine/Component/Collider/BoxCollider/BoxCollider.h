//! @file BoxCollider.h
//! @brief 回転した箱の当たり判定BoxColliderと、回転した箱のデータOrientedBoundingBox

#pragma once

#include <memory>

#include "../Collider.h"

namespace Engine {
	namespace Resource {
		class ModelResource;
	}

	namespace Component {
		class ModelRenderer;
		//! 回転した箱を表すデータ。
		//! @detail Axisは箱のローカル3軸をワールド空間で表す単位方向。
		struct OrientedBoundingBox {
			Vector3 Center = Vector3::Zero;													//!< 箱の中心（ワールド）
			Vector3 Axis[3] = { Vector3::UnitX, Vector3::UnitY, Vector3::UnitZ };		//!< 箱のローカル3軸（ワールド空間の単位方向）
			Vector3 HalfExtents = Vector3(0.5f, 0.5f, 0.5f);								//!< 3軸それぞれの方向の、半分の大きさ
		};

		//! Transformの位置・回転・Scaleに追従する、3D用の箱Collider。
		//! @detail 詳細判定用OBBと、候補抽出用にOBB全体を包むAABBを同時に更新する。
		class BoxCollider final : public Collider {
		public:
			BoxCollider() noexcept = default;
			//  大きさと中心を指定して作る。
			//! @param [in] size   大きさ（Transformから見たローカル）。負の成分は正にそろえる
			//! @param [in] center 中心（Transformから見たローカル）
			explicit BoxCollider(
				const Vector3& size,
				const Vector3& center = Vector3::Zero) noexcept;
			//  ModelRendererのモデル全体を包むサイズと中心へ自動調整する。
			//! @param [in] modelRenderer 合わせるModelRenderer。同じGameObjectに追加した物
			explicit BoxCollider(ModelRenderer* modelRenderer) noexcept;

			//  ColliderManagerへ登録し、自動調整なら合わせるModelRendererを確かめる。
			void Init() override;
			//  ColliderManagerから外し、ModelRendererとモデルへの参照を手放す。
			void Uninit() override;

			//--------------------------------------------------------------
			//! @name 大きさと中心
			//! @detail SizeとCenterはTransformから見たローカル座標で指定する。
			//--------------------------------------------------------------
			//!@{

			//  大きさを設定する。
			//! @param [in] size 大きさ。負の成分は正にそろえる
			void SetSize(const Vector3& size) noexcept;
			//! 大きさを返す。
			//! @return 大きさ（Transformから見たローカル）
			const Vector3& GetSize() const noexcept { return m_size; }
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

			//  現在のTransformからワールド境界を再計算する。
			//! @retval true  境界を作れた
			//! @retval false Transformが無い・体積が無い・自動調整のモデルの境界が無い
			bool SyncBounds() override;
			//! 候補抽出用の、OBB全体を包むAABBを返す。
			//! @return 直前のSyncBoundsで作ったAABB（ワールド）
			const AxisAlignedBoundingBox& GetBroadPhaseBounds() const noexcept override { return m_aabb; }
			//! 形状の種類を返す。
			//! @return ColliderShapeType::Box
			ColliderShapeType GetShapeType() const noexcept override {
				return ColliderShapeType::Box;
			}

			//! 詳細判定用の、回転した箱を返す。
			//! @return 直前のSyncBoundsで作ったOBB（ワールド）
			const OrientedBoundingBox& GetWorldBounds() const noexcept { return m_obb; }

			//! 型名「BoxCollider」を返す。
			//! @return "BoxCollider"
			const char* GetTypeName() const noexcept override { return "BoxCollider"; }
			//  大きさと中心を、表示だけの値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手
			void Reflect(Reflection::PropertyVisitor& visitor) override;
			//! 直前のSyncBoundsで、境界を作れたかを返す。
			//! @retval true  作れた。GetWorldBoundsとGetBroadPhaseBoundsが使える
			//! @retval false 作れなかった・まだ作っていない
			bool HasValidBounds() const noexcept { return m_hasValidBounds; }

		private:
			//  ModelRendererの共有モデルが差し替わった場合だけ、ローカル境界を再取得する。
			//! @retval true  モデルの境界を使える
			//! @retval false モデルが無い・読み込み前・境界が無い・体積が無い
			bool RefreshModelBounds();

			Vector3 m_size = Vector3::One;								//!< 大きさ（Transformから見たローカル）
			Vector3 m_center = Vector3::Zero;							//!< 中心（Transformから見たローカル）
			OrientedBoundingBox m_obb;									//!< 詳細判定用の回転した箱（ワールド）
			AxisAlignedBoundingBox m_aabb;								//!< 候補抽出用の、OBB全体を包む箱（ワールド）
			ModelRenderer* m_modelRenderer = nullptr;					//!< 自動フィット対象。所有権は持たない。
			std::weak_ptr<Resource::ModelResource> m_fittedModel;		//!< 大きさと中心を取ったモデル。差し替わりを見分けるのに使う
			bool m_useModelBounds = false;								//!< trueならModelRendererのモデルに大きさを合わせる
			bool m_isAutoFitTargetValid = true;							//!< 合わせるModelRendererが正しいか（Initで確かめる）
			bool m_hasReportedAutoFitError = false;						//!< 自動調整できない事を、もうログへ出したか
			bool m_hasValidBounds = false;								//!< 直前のSyncBoundsで境界を作れたか
		};
	} // namespace Component
} // namespace Engine
