#include "PlayerFillLight.h"

#include <algorithm>
#include <cmath>

#include "../../../Engine/Component/CameraController/CameraController.h"
#include "../../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../../Engine/Component/SkinnedModelRenderer/SkinnedModelRenderer.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr float DirectionEpsilon = 1.0e-6f;
		}

		PlayerFillLight::PlayerFillLight(
			const Engine::Component::CameraController* camera,
			Engine::Component::SkinnedModelRenderer* model,
			Engine::Component::ModelRenderer* weapon) noexcept
			: m_camera(camera),
			m_model(model),
			m_weapon(weapon)
		{
		}

		void PlayerFillLight::Init()
		{
			if (!m_model) {
				Engine::LogError("PlayerFillLightには、照らす人型のモデルが必要です。");
				SetActive(false);
				return;
			}
			// 最初のLateUpdateより前に描かれても、補助光が当たった姿で出す。
			Apply();
		}

		void PlayerFillLight::LateUpdate(float)
		{
			Apply();
		}

		void PlayerFillLight::OnEditorValuesChanged()
		{
			Apply();
		}

		Engine::Vector3 PlayerFillLight::ComputeDirection(const Engine::Vector3& forward) const noexcept
		{
			// カメラの水平の向きだけを使う（カメラを上下に振っても、光の高さは変わらない）。
			Engine::Vector3 flatForward(forward.x, 0.0f, forward.z);
			if (!(flatForward.LengthSquared() > DirectionEpsilon)) {
				return Engine::Vector3::Zero;
			}
			flatForward.Normalize();
			// 左手座標系で、水平の前方向から見た右（前が+Zなら右は+X）。
			const Engine::Vector3 right(flatForward.z, 0.0f, -flatForward.x);
			const float side = DirectX::XMConvertToRadians(std::clamp(m_sideDegrees, -89.0f, 89.0f));
			const float elevation = DirectX::XMConvertToRadians(std::clamp(m_elevationDegrees, -89.0f, 89.0f));
			// 主人公からカメラへ向かう向き（前方向の逆）を、横へside、上へelevationだけ傾ける。
			const Engine::Vector3 horizontal = -flatForward * std::cos(side) + right * std::sin(side);
			Engine::Vector3 direction = horizontal * std::cos(elevation) + Engine::Vector3::UnitY * std::sin(elevation);
			direction.Normalize();
			return direction;
		}

		void PlayerFillLight::Apply() noexcept
		{
			if (!m_model) {
				return;
			}
			const Engine::Vector3 direction = m_camera ? ComputeDirection(m_camera->GetForward()) : Engine::Vector3::Zero;
			const float intensity = std::isfinite(m_intensity) ? (std::max)(m_intensity, 0.0f) : 0.0f;
			if (!m_enabled || intensity <= 0.0f || direction.LengthSquared() <= DirectionEpsilon) {
				Clear();
				return;
			}
			m_direction = direction;
			m_radiance = Engine::Vector3(m_color.x, m_color.y, m_color.z) * intensity;
			m_model->SetFillLight(m_direction, m_radiance);
			if (m_weapon) {
				m_weapon->SetFillLight(m_direction, m_radiance);
			}
		}

		void PlayerFillLight::Clear() noexcept
		{
			m_direction = Engine::Vector3::Zero;
			m_radiance = Engine::Vector3::Zero;
			if (m_model) {
				m_model->ClearFillLight();
			}
			if (m_weapon) {
				m_weapon->ClearFillLight();
			}
		}

		void PlayerFillLight::Uninit()
		{
			Clear();
			m_camera = nullptr;
			m_model = nullptr;
			m_weapon = nullptr;
		}

		void PlayerFillLight::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			visitor.Bool("enabled", "主人公を照らす補助光", m_enabled);
			visitor.ColorValue("color", "補助光の色", m_color);
			visitor.Float("intensity", "補助光の明るさ", m_intensity, { 0.0f, 3.0f, "%.2f" });
			visitor.Float("elevationDegrees", "補助光の高さ（水平からの角度）", m_elevationDegrees, { -30.0f, 80.0f, "%.1f" });
			visitor.Float("sideDegrees", "補助光の横の角度（正でカメラの右から）", m_sideDegrees, { -80.0f, 80.0f, "%.1f" });
		}
	} // namespace Component
} // namespace Game
