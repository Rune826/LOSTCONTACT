//! @file CameraController.h
//! @brief 3D描画用のView・Projection行列を作るCameraControllerコンポーネント
//! @detail CameraControllerはGameObjectのTransformから3D描画用のView・Projection行列を作る。
//! 注視点方式とTransform回転方式を選択でき、Transformがなければ自動で追加する。

#pragma once

#include "../Component.h"
#include "../../Utility/CommonTypes.h"
#include "../../Renderer/PostProcessRenderer/PostProcessRenderer.h"

namespace Engine {
	namespace Component {
		// 前方宣言
		class Transform;

		//! Updateで行列を再計算し、DrawでRendererのb1・b2へ行列を渡すコンポーネント。
		class CameraController : public Component {
		public:
			CameraController() noexcept = default;
			//  注視点と画角・描画距離を指定して作る。
			//! @param [in] lookAt      注視点の座標
			//! @param [in] fieldOfView 画角（ラジアン）
			//! @param [in] nearPlane   近くの描画距離
			//! @param [in] farPlane    遠くの描画距離
			CameraController(
				const Vector3& lookAt,
				float fieldOfView,
				float nearPlane,
				float farPlane) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void Draw() override;
			void Uninit() override;

			//  現在のカメラが向いている正規化済みの前方向を取得する。
			//! @return 前方向（長さ1）。Transformが無い・カメラ位置と注視点が同じ時は+Z
			Vector3 GetForward() const noexcept;

			//  注視点を設定する。カメラは常にその座標を向く。
			//! @param [in] lookAt 注視点の座標
			void SetLookAt(const Vector3& lookAt) noexcept;
			//! 注視点を返す。
			//! @return 注視点の座標
			const Vector3& GetLookAt() const noexcept { return m_lookAt; }

			//! Transformの回転からカメラの向きを決めるかを設定する。
			//! @param [in] useTransformRotation trueにすると注視点ではなく、Transformの回転からカメラの向きを決める
			void SetUseTransformRotation(bool useTransformRotation) noexcept {
				m_useTransformRotation = useTransformRotation;
			}
			//! Transformの回転を使うかどうかを取得する。
			//! @retval true  Transformの回転から向きを決める
			//! @retval false 注視点を向く
			bool IsUsingTransformRotation() const noexcept { return m_useTransformRotation; }

			//  注視点を使う場合の上方向を設定する。
			//! @param [in] up 上方向。長さを1にそろえて持つ。長さがほぼ0なら+Y
			void SetUp(const Vector3& up) noexcept;
			//! 注視点を使う場合の上方向を返す。
			//! @return 上方向（長さ1）
			const Vector3& GetUp() const noexcept { return m_up; }

			//  画角と描画距離をまとめて設定する。
			//! @param [in] fieldOfView 画角（ラジアン。0〜180度）
			//! @param [in] nearPlane   近くの描画距離（0より大きい）
			//! @param [in] farPlane    遠くの描画距離（nearPlaneより大きい）
			//! @retval true  設定した
			//! @retval false 正しくない値だった。今の値を残す
			bool SetPerspective(float fieldOfView, float nearPlane, float farPlane) noexcept;
			//! 保存する画角を返す。
			//! @return SetPerspectiveで決めた画角（ラジアン）
			float GetFieldOfView() const noexcept { return m_fieldOfView; }
			//  一時的な画角を設定する。
			//! @param [in] fieldOfView 一時的な画角（ラジアン）。0で解除。0〜180度の外・数でない値は無視する
			void SetFieldOfViewOverride(float fieldOfView) noexcept;
			//! 今、投影に使っている画角を返す。
			//! @return 一時的な画角があればそれ、無ければ保存する画角（ラジアン）
			float GetEffectiveFieldOfView() const noexcept { return m_fieldOfViewOverride > 0.0f ? m_fieldOfViewOverride : m_fieldOfView; }
			//! 近くの描画距離を返す。
			//! @return 近くの描画距離
			float GetNearPlane() const noexcept { return m_nearPlane; }
			//! 遠くの描画距離を返す。
			//! @return 遠くの描画距離
			float GetFarPlane() const noexcept { return m_farPlane; }

			//! View行列を返す。
			//! @return ワールドからカメラ空間への変換行列
			const Matrix4x4& GetViewMatrix() const noexcept { return m_viewMatrix; }
			//! Projection行列を返す。
			//! @return カメラ空間から画面空間への変換行列
			const Matrix4x4& GetProjectionMatrix() const noexcept { return m_projectionMatrix; }

			//! 型名「CameraController」を返す。
			//! @return "CameraController"
			const char* GetTypeName() const noexcept override { return "CameraController"; }
			//  画角と描画距離・露出・光のにじみを、同じ種類のGameObjectで共通の調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Reflection::PropertyVisitor& visitor) override;

		private:
			//  所有GameObjectからTransformを取得する。なければ自動で追加する。
			void ResolveTransform();
			//  今の位置と向きから、View行列を作り直す。
			void RebuildViewMatrix() noexcept;
			//  今の画角・描画距離と画面の縦横比から、Projection行列を作り直す。
			void RebuildProjectionMatrix() noexcept;

			Transform* m_transform = nullptr;					//!< 同じGameObjectが所有する非所有参照。
			Vector3 m_lookAt = Vector3::Zero;					//!< 注視点の座標
			Vector3 m_up = Vector3::UnitY;						//!< 注視点を使う場合の上方向
			Matrix4x4 m_viewMatrix = Matrix4x4::Identity;		//!< カメラの視点変換行列
			Matrix4x4 m_projectionMatrix = Matrix4x4::Identity;	//!< カメラの射影変換行列

			float m_fieldOfView = DirectX::XMConvertToRadians(60.0f);	//!< 画角（ラジアン）
			float m_fieldOfViewOverride = 0.0f;	//!< 一時的な画角（ラジアン）。0なら使わない。
			float m_nearPlane = 0.1f;									//!< 近くの描画距離
			float m_farPlane = 100.0f;									//!< 遠くの描画距離
			float m_exposure = 1.0f;									//!< 露出：HDRの明るさを画面に収める前に掛ける倍率
			BloomParameters m_bloom;									//!< 光のにじみ（ブルーム）の調整値。露出と同じく、Drawで渡す
			bool m_useTransformRotation = false;						//!< trueにすると注視点ではなく、Transformの回転からカメラの向きを決める
		};
	} // namespace Component
} // namespace Engine
