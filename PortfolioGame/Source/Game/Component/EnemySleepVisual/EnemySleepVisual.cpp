#include "EnemySleepVisual.h"

#include "../EnemyController/EnemyController.h"
#include "../../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../../Engine/Utility/Debug.h"

namespace Game {
	namespace Component {
		EnemySleepVisual::EnemySleepVisual(
			const EnemyController* controller,
			Engine::Component::ModelRenderer* body,
			Engine::Component::ModelRenderer* visor,
			const Engine::Color& awakeColor,
			const Engine::Color& sleepingColor) noexcept
			: m_controller(controller),
			m_body(body),
			m_visor(visor),
			m_awakeColor(awakeColor),
			m_sleepingColor(sleepingColor)
		{
		}

		void EnemySleepVisual::Init()
		{
			if (!m_controller || !m_body || !m_visor) {
				Engine::LogError("EnemySleepVisualにはEnemyControllerと体・目のModelRendererが必要です。");
				SetActive(false);
				return;
			}
			Apply(m_controller->IsSleeping());
		}

		void EnemySleepVisual::LateUpdate(float deltaTime)
		{
			(void)deltaTime;
			// 眠る・起きるが切り替わった時だけ見た目を変える。
			const bool sleeping = m_controller->IsSleeping();
			if (sleeping != m_isSleepingShown) {
				Apply(sleeping);
			}
		}

		void EnemySleepVisual::Uninit()
		{
			m_controller = nullptr;
			m_body = nullptr;
			m_visor = nullptr;
		}

		void EnemySleepVisual::Apply(bool sleeping) noexcept
		{
			m_body->SetDiffuseColorOverride(sleeping ? m_sleepingColor : m_awakeColor);
			m_visor->SetActive(!sleeping);
			m_isSleepingShown = sleeping;
		}
	} // namespace Component
} // namespace Game
