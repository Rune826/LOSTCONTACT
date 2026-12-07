#include "CameraController.h"

#include <cmath>

#include "../Transform/Transform.h"
#include "../../Application/Application.h"
#include "../../Reflection/PropertyVisitor.h"
#include "../../GameObject/GameObject.h"
#include "../../Renderer/Renderer.h"
#include "../../Renderer/PostProcessRenderer/PostProcessRenderer.h"

namespace Engine {
		namespace Component {
			namespace {
				// 0方向の正規化と、正面・上方向がほぼ平行なLookAt計算を避ける。
			constexpr float VectorEpsilon = 1.0e-8f;
			constexpr float ParallelThreshold = 0.999f;
		}

		CameraController::CameraController(
			const Vector3& lookAt,
			float fieldOfView,
			float nearPlane,
			float farPlane) noexcept
			: m_lookAt(lookAt)
		{
			// 不正な値が渡された場合は、メンバーの初期値をそのまま使用する。
			SetPerspective(fieldOfView, nearPlane, farPlane);
		}

		void CameraController::Init()
		{
			// 初回Drawから有効な行列を渡せるよう、Component初期化時に両方作る。
			ResolveTransform();
			RebuildViewMatrix();
			RebuildProjectionMatrix();
		}

		void CameraController::Update(float deltaTime)
		{
			(void)deltaTime;

			// Transformの移動や画面サイズの変更を毎フレーム行列へ反映する。
			if (!m_transform) {
				ResolveTransform();
			}

			RebuildViewMatrix();
			RebuildProjectionMatrix();
		}

		Vector3 CameraController::GetForward() const noexcept
		{
			if (!m_transform) {
				return Vector3::UnitZ;
			}

			Vector3 forward;
			if (m_useTransformRotation) {
				// 左手座標系では、回転前の正面を+Z方向として扱う。
				forward = Vector3::Transform(
					Vector3::UnitZ,
					m_transform->GetRotation());
			}
			else {
				forward = m_lookAt - m_transform->GetPosition();
			}

			// カメラ位置と注視点が同じ場合でも、安全な前方向を返す。
			if (forward.LengthSquared() <= VectorEpsilon) {
				return Vector3::UnitZ;
			}

			forward.Normalize();
			return forward;
		}

		void CameraController::Draw()
		{
			// カメラは物体を描かず、3D描画で使うビュー・射影行列をRendererへ渡す。
			// GameObjectManagerがCameraを先にDrawすることで、後続モデルが同じ行列を利用する。
			Renderer::SetViewMatrix(&m_viewMatrix);
			Renderer::SetProjectionMatrix(&m_projectionMatrix);
			// 露出は、このカメラで描いた3Dを画面に収める時（Renderer::ResolveScene）に掛かる。
			Renderer::SetExposure(m_exposure);
			// 光のにじみ（ブルーム）の調整値も、露出と同じ時に掛かる（使うかどうかは描画設定）。
			PostProcessRenderer::SetBloomParameters(m_bloom);
		}

		void CameraController::Uninit()
		{
			m_transform = nullptr;
		}

		void CameraController::SetLookAt(const Vector3& lookAt) noexcept
		{
			m_lookAt = lookAt;
			m_useTransformRotation = false;
		}

		void CameraController::SetUp(const Vector3& up) noexcept
		{
			if (up.LengthSquared() <= VectorEpsilon) {
				m_up = Vector3::UnitY;
				return;
			}

			m_up = up;
			m_up.Normalize();
		}

		bool CameraController::SetPerspective(
			float fieldOfView,
			float nearPlane,
			float farPlane) noexcept
		{
			// 画角は0～180度、描画距離は「0 < near < far」である必要がある。
			if (fieldOfView <= 0.0f || fieldOfView >= PI ||
				nearPlane <= 0.0f || farPlane <= nearPlane) {
				return false;
			}

			m_fieldOfView = fieldOfView;
			m_nearPlane = nearPlane;
			m_farPlane = farPlane;
			RebuildProjectionMatrix();
			return true;
		}

		void CameraController::SetFieldOfViewOverride(float fieldOfView) noexcept
		{
			if (std::isfinite(fieldOfView) && fieldOfView >= 0.0f && fieldOfView < PI) {
				m_fieldOfViewOverride = fieldOfView;
			}
		}

		void CameraController::Reflect(Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Reflection::PropertyScope::Kind);
			float fieldOfView = m_fieldOfView;
			float nearPlane = m_nearPlane;
			float farPlane = m_farPlane;
			bool changed = visitor.Angle("fieldOfView", "画角", fieldOfView, 20.0f, 120.0f);
			changed |= visitor.Float("nearPlane", "近くの描画距離", nearPlane, { 0.01f, 10.0f, "%.2f" });
			changed |= visitor.Float("farPlane", "遠くの描画距離", farPlane, { 100.0f, 10000.0f, "%.0f" });
			if (changed) {
				// 正しくない組み合わせ（near >= far など）は、SetPerspectiveが断って今の値を残す。
				SetPerspective(fieldOfView, nearPlane, farPlane);
			}
			visitor.Float("exposure", "露出（明るさの倍率）", m_exposure, { 0.05f, 8.0f, "%.2f" });
			// 光のにじみ（ブルーム）。にじませるかどうかは描画設定で切り替える（ここは、にじませる時の見え方）。
			visitor.Float("bloomIntensity", "光のにじみ：強さ", m_bloom.Intensity, { 0.0f, 4.0f, "%.2f" });
			visitor.Float("bloomThreshold", "光のにじみ：にじみ始める明るさ", m_bloom.Threshold, { 0.0f, 20.0f, "%.2f" });
			visitor.Float("bloomSoftness", "光のにじみ：しきい値のなめらかさ", m_bloom.Softness, { 0.0f, 1.0f, "%.2f" });
			visitor.Float("bloomScatter", "光のにじみ：広がり", m_bloom.Scatter, { 0.0f, 1.0f, "%.2f" });
		}

		void CameraController::ResolveTransform()
		{
			if (!m_owner) {
				m_transform = nullptr;
				return;
			}

			m_transform = m_owner->GetComponent<Transform>();
			if (!m_transform) {
				// CameraController単体で追加されても動作できるようTransformを補う。
				m_transform = m_owner->AddComponent<Transform>();
			}
		}

		void CameraController::RebuildViewMatrix() noexcept
		{
			if (!m_transform) {
				m_viewMatrix = Matrix4x4::Identity;
				return;
			}

			const Vector3 position = m_transform->GetPosition();
			const Vector3 direction = GetForward();
			Vector3 up = m_up;

			if (m_useTransformRotation) {
				up = Vector3::Transform(Vector3::UnitY, m_transform->GetRotation());
			}

			if (up.LengthSquared() <= VectorEpsilon) {
				up = Vector3::UnitY;
			}
			up.Normalize();

			// 正面と上方向が平行だとビュー行列を作れないため、別の上方向へ切り替える。
			if (std::abs(direction.Dot(up)) >= ParallelThreshold) {
				up = std::abs(direction.Dot(Vector3::UnitY)) < ParallelThreshold
					? Vector3::UnitY
					: Vector3::UnitZ;
			}

			m_viewMatrix = DirectX::XMMatrixLookAtLH(
				position,
				position + direction,
				up);
		}

		void CameraController::RebuildProjectionMatrix() noexcept
		{
			// Windowの現在サイズから縦横比を作り、左手座標系の透視投影へ反映する。
			const uint32_t screenWidth = Application::GetScreenWidth();
			const uint32_t screenHeight = Application::GetScreenHeight();

			// 最小化中などで高さが0になっても、0除算が起きないようにする。
			const float aspectRatio = screenHeight > 0
				? static_cast<float>(screenWidth) / static_cast<float>(screenHeight)
				: 1.0f;

			m_projectionMatrix = DirectX::XMMatrixPerspectiveFovLH(
				GetEffectiveFieldOfView(),
				aspectRatio,
				m_nearPlane,
				m_farPlane);
		}
	} // namespace Component
} // namespace Engine
