//! @file CapsuleCollider.h
//! @brief カプセルの当たり判定CapsuleColliderと、カプセルのデータBoundingCapsule

#pragma once

#include <memory>

#include "../Collider.h"

namespace Engine {
	namespace Resource {
		class ModelResource;
	}

	namespace Component {
		class ModelRenderer;

		//! ワールド空間でのカプセル中心線と半径をまとめたデータ。
		//! @detail PointA・PointBは円柱部分の両端で、その外側へ半球が付く。
		struct BoundingCapsule {
			Vector3 Center = Vector3::Zero;					//!< カプセルの中心（ワールド）
			Vector3 PointA = Vector3(0.0f, -0.5f, 0.0f);	//!< 円柱部分の下端（Axisの逆向きの端）
			Vector3 PointB = Vector3(0.0f, 0.5f, 0.0f);		//!< 円柱部分の上端（Axisの向きの端）
			Vector3 Axis = Vector3::UnitY;					//!< 長軸の単位方向（ワールド）
			float Radius = 0.5f;							//!< 半径（ワールド）
		};

		//! TransformのローカルY軸を長軸にする、3D用のカプセルCollider。
		//! @detail 詳細判定用Capsuleと、候補抽出用AABBを同時に更新する。
		class CapsuleCollider final : public Collider {
		public:
			CapsuleCollider() noexcept = default;
			//  半径・高さ・中心を指定して作る。
			//! @param [in] radius 半径。負なら絶対値にする
			//! @param [in] height 上下の半球を含む全高。直径より小さければ直径にする
			//! @param [in] center 中心（Transformから見たローカル）
			CapsuleCollider(
				float radius,
				float height,
				const Vector3& center = Vector3::Zero) noexcept;
			//  ModelRendererのモデル全体を包む半径・高さ・中心へ自動調整する。
			//! @param [in] modelRenderer 合わせるModelRenderer。同じGameObjectに追加した物
			explicit CapsuleCollider(ModelRenderer* modelRenderer) noexcept;

			//  ColliderManagerへ登録し、自動調整なら合わせるModelRendererを確かめる。
			void Init() override;
			//  ColliderManagerから外し、ModelRendererとモデルへの参照を手放す。
			void Uninit() override;

			//--------------------------------------------------------------
			//! @name 半径と高さ
			//! @detail Heightは上下の半球を含む全高。Radiusの直径より小さくならない。
			//--------------------------------------------------------------
			//!@{

			//  半径を設定する。
			//! @param [in] radius 半径。負なら絶対値にする。全高が直径より小さくなれば、全高を直径まで上げる
			void SetRadius(float radius) noexcept;
			//! 半径を返す。
			//! @return 半径（Transformの拡大率を掛ける前）
			float GetRadius() const noexcept { return m_radius; }
			//  上下の半球を含む全高を設定する。
			//! @param [in] height 全高。負なら絶対値にし、直径より小さければ直径にする
			void SetHeight(float height) noexcept;
			//! 上下の半球を含む全高を返す。
			//! @return 全高（Transformの拡大率を掛ける前）
			float GetHeight() const noexcept { return m_height; }

			//!@}

			//--------------------------------------------------------------
			//! @name 中心
			//! @detail CenterはTransformから見たローカル座標で指定する。
			//--------------------------------------------------------------
			//!@{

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

			//  現在のTransformから中心線・半径・AABBを再計算する。
			//! @retval true  境界を作れた
			//! @retval false Transformが無い・半径か軸の長さがほぼ0・自動調整のモデルの境界が無い
			bool SyncBounds() override;
			//! 候補抽出用の、カプセル全体を包むAABBを返す。
			//! @return 直前のSyncBoundsで作ったAABB（ワールド）
			const AxisAlignedBoundingBox& GetBroadPhaseBounds() const noexcept override {
				return m_aabb;
			}
			//! 形状の種類を返す。
			//! @return ColliderShapeType::Capsule
			ColliderShapeType GetShapeType() const noexcept override {
				return ColliderShapeType::Capsule;
			}

			//! 詳細判定用のカプセルを返す。
			//! @return 直前のSyncBoundsで作ったカプセル（ワールド）
			const BoundingCapsule& GetWorldBounds() const noexcept { return m_capsule; }

			//! 型名「CapsuleCollider」を返す。
			//! @return "CapsuleCollider"
			const char* GetTypeName() const noexcept override { return "CapsuleCollider"; }
			//  半径・高さ・中心を、表示だけの値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手
			void Reflect(Reflection::PropertyVisitor& visitor) override;
			//! 直前のSyncBoundsで、境界を作れたかを返す。
			//! @retval true  作れた。GetWorldBoundsとGetBroadPhaseBoundsが使える
			//! @retval false 作れなかった・まだ作っていない
			bool HasValidBounds() const noexcept { return m_hasValidBounds; }

		private:
			//  ModelRendererの共有モデルが差し替わった場合だけ、ローカル境界を再取得する。
			//! @retval true  モデルの境界を使える
			//! @retval false モデルが無い・読み込み前・境界が無い・横幅が無い
			bool RefreshModelBounds();

			float m_radius = 0.5f;									//!< 半径（Transformの拡大率を掛ける前）
			float m_height = 2.0f;									//!< 上下の半球を含む全高（Transformの拡大率を掛ける前）
			Vector3 m_center = Vector3::Zero;						//!< 中心（Transformから見たローカル）
			BoundingCapsule m_capsule;								//!< 詳細判定用のカプセル（ワールド）
			AxisAlignedBoundingBox m_aabb;							//!< 候補抽出用の、カプセル全体を包む箱（ワールド）
			ModelRenderer* m_modelRenderer = nullptr;				//!< 自動フィット対象。所有権は持たない。
			std::weak_ptr<Resource::ModelResource> m_fittedModel;	//!< 大きさと中心を取ったモデル。差し替わりを見分けるのに使う
			bool m_useModelBounds = false;							//!< trueならModelRendererのモデルに大きさを合わせる
			bool m_isAutoFitTargetValid = true;						//!< 合わせるModelRendererが正しいか（Initで確かめる）
			bool m_hasReportedAutoFitError = false;					//!< 自動調整できない事を、もうログへ出したか
			bool m_hasValidBounds = false;							//!< 直前のSyncBoundsで境界を作れたか
		};
	} // namespace Component
} // namespace Engine
