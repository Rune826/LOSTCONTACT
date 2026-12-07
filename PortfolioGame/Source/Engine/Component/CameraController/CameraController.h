#pragma once

#include "../Component.h"
#include "../../Utility/CommonTypes.h"
#include "../../Renderer/PostProcessRenderer/PostProcessRenderer.h"

// CameraControllerはGameObjectのTransformから3D描画用のView・Projection行列を作る。
// 注視点方式とTransform回転方式を選択でき、Transformがなければ自動で追加する。

namespace Engine {
	namespace Component {
		// 前方宣言
		class Transform;

		// Updateで行列を再計算し、DrawでRendererのb1・b2へ行列を渡すコンポーネント。
		class CameraController : public Component {
		public:
			CameraController() noexcept = default;
			CameraController(
				const Vector3& lookAt,
				float fieldOfView,
				float nearPlane,
				float farPlane) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void Draw() override;
			void Uninit() override;

			// 現在のカメラが向いている正規化済みの前方向を取得する。
			Vector3 GetForward() const noexcept;

			// 注視点を設定すると、カメラは常にその座標を向く。
			void SetLookAt(const Vector3& lookAt) noexcept;
			const Vector3& GetLookAt() const noexcept { return m_lookAt; }

			// trueにすると注視点ではなく、Transformの回転からカメラの向きを決める。
			void SetUseTransformRotation(bool useTransformRotation) noexcept {
				m_useTransformRotation = useTransformRotation;
			}
			// Transformの回転を使うかどうかを取得する。
			bool IsUsingTransformRotation() const noexcept { return m_useTransformRotation; }

			// 注視点を使う場合の上方向を設定・取得する。
			void SetUp(const Vector3& up) noexcept;
			const Vector3& GetUp() const noexcept { return m_up; }

			// 画角と描画距離をまとめて設定する。正しくない値ならfalseを返す。
			bool SetPerspective(float fieldOfView, float nearPlane, float farPlane) noexcept;
			float GetFieldOfView() const noexcept { return m_fieldOfView; }
			// 一時的な画角（ラジアン）。0より大きい間は、SetPerspectiveで決めた画角（調整値として保存する値）の代わりに、これで投影を作る。0で解除。
			// 構えのズームのように、保存する画角は変えずに、その場だけ画角を変える時に使う。0〜180度の外・数でない値は無視する。
			void SetFieldOfViewOverride(float fieldOfView) noexcept;
			// 今、投影に使っている画角（一時的な画角があればそれ、無ければ保存する画角）。
			float GetEffectiveFieldOfView() const noexcept { return m_fieldOfViewOverride > 0.0f ? m_fieldOfViewOverride : m_fieldOfView; }
			float GetNearPlane() const noexcept { return m_nearPlane; }
			float GetFarPlane() const noexcept { return m_farPlane; }

			// Viewはワールドからカメラ空間、Projectionはカメラ空間から画面空間への変換。
			const Matrix4x4& GetViewMatrix() const noexcept { return m_viewMatrix; }
			const Matrix4x4& GetProjectionMatrix() const noexcept { return m_projectionMatrix; }

			// 画角と描画距離を、同じ種類のGameObjectで共通の調整値として出す。
			const char* GetTypeName() const noexcept override { return "CameraController"; }
			void Reflect(Reflection::PropertyVisitor& visitor) override;

		private:
			// 所有GameObjectからTransformを取得する。なければ自動で追加する。
			void ResolveTransform();
			void RebuildViewMatrix() noexcept;
			void RebuildProjectionMatrix() noexcept;

			Transform* m_transform = nullptr;					// 同じGameObjectが所有する非所有参照。
			Vector3 m_lookAt = Vector3::Zero;					// 注視点の座標
			Vector3 m_up = Vector3::UnitY;						// 注視点を使う場合の上方向
			Matrix4x4 m_viewMatrix = Matrix4x4::Identity;		// カメラの視点変換行列
			Matrix4x4 m_projectionMatrix = Matrix4x4::Identity;	// カメラの射影変換行列

			float m_fieldOfView = DirectX::XMConvertToRadians(60.0f);	// 画角（ラジアン）
			float m_fieldOfViewOverride = 0.0f;	// 一時的な画角（ラジアン）。0なら使わない。
			float m_nearPlane = 0.1f;									// 近くの描画距離
			float m_farPlane = 100.0f;									// 遠くの描画距離
			float m_exposure = 1.0f;									// 露出：HDRの明るさを画面に収める前に掛ける倍率
			BloomParameters m_bloom;									// 光のにじみ（ブルーム）の調整値。露出と同じく、Drawで渡す
			bool m_useTransformRotation = false;						// trueにすると注視点ではなく、Transformの回転からカメラの向きを決める
		};
	} // namespace Component
} // namespace Engine
