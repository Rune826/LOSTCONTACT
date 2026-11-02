#include "PlayerPostureVisual.h"

#include <algorithm>
#include <cmath>

#include "../PlayerController/PlayerController.h"
#include "../../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../../Engine/Utility/Debug.h"

namespace Game {
	namespace Component {
		PlayerPostureVisual::PlayerPostureVisual(
			PlayerController* controller,
			Engine::Component::ModelRenderer* model,
			float modelSize,
			float width,
			float standingHeight,
			float crouchingHeight) noexcept
			: m_controller(controller),
			m_model(model),
			m_modelSize(modelSize),
			m_width(width),
			m_standingHeight(standingHeight),
			m_crouchingHeight(crouchingHeight),
			m_currentHeight(standingHeight)
		{
		}

		void PlayerPostureVisual::Init()
		{
			if (!m_controller || !m_model ||
				!(m_modelSize > 0.0f) || !(m_standingHeight > 0.0f) || !(m_crouchingHeight > 0.0f)) {
				Engine::LogError("PlayerPostureVisualにはPlayerControllerとModelRendererと正の寸法が必要です。");
				SetActive(false);
				return;
			}
			// 生成直後の1フレーム目から、今の姿勢の背丈の箱で描く。
			m_currentHeight = m_controller->IsCrouching() ? m_crouchingHeight : m_standingHeight;
			ApplyPose();
		}

		void PlayerPostureVisual::LateUpdate(float deltaTime)
		{
			if (!m_controller || !m_model || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			const float targetHeight = m_controller->IsCrouching() ? m_crouchingHeight : m_standingHeight;
			const float step = m_heightChangeSpeed * deltaTime;
			m_currentHeight = targetHeight > m_currentHeight
				? (std::min)(m_currentHeight + step, targetHeight)
				: (std::max)(m_currentHeight - step, targetHeight);
			ApplyPose();
		}

		void PlayerPostureVisual::Uninit()
		{
			m_controller = nullptr;
			m_model = nullptr;
		}

		void PlayerPostureVisual::SetHeightChangeSpeed(float speed) noexcept
		{
			if (std::isfinite(speed) && speed > 0.0f) {
				m_heightChangeSpeed = speed;
			}
		}

		void PlayerPostureVisual::ApplyPose() noexcept
		{
			// 原点中心の立方体を幅・背丈へ伸ばし、背丈の半分だけ上げて底面を足元へそろえる。
			m_model->SetPoseOffset(
				Engine::Matrix4x4::CreateScale(
					m_width / m_modelSize,
					m_currentHeight / m_modelSize,
					m_width / m_modelSize) *
				Engine::Matrix4x4::CreateTranslation(0.0f, m_currentHeight * 0.5f, 0.0f));
		}
	} // namespace Component
} // namespace Game
