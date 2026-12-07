#include "RetryController.h"

#include "../StageFlow/StageFlow.h"
#include "../StageResultOverlay/StageResultOverlay.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../Manager/SceneManager/SceneManager.h"
#include "../../Scene/SceneType.h"

namespace Game {
	namespace Component {
		void RetryController::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_stageFlow = owner
				? owner->GetComponent<StageFlow>()
				: nullptr;
			m_resultOverlay = owner
				? owner->GetComponent<StageResultOverlay>()
				: nullptr;
			m_isInputArmed = false;
			m_retryRequested = false;

			if (!m_stageFlow || !m_resultOverlay) {
				Engine::LogError(
					"RetryControllerには、先に追加したStageFlowとStageResultOverlayが必要です。");
				SetActive(false);
			}
		}

		void RetryController::LateUpdate(float deltaTime)
		{
			(void)deltaTime;
			if (!CanRetry()) {
				m_isInputArmed = false;
				return;
			}

			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			if (!m_isInputArmed) {
				// 案内が出た後にRが離れていることを一度確認し、出た瞬間の押しっぱなしを無視する。
				if (!input.IsKeyPressed(DIK_R)) {
					m_isInputArmed = true;
				}
				return;
			}

			// 押した瞬間だけを見ることで、長押しや連打を再度受け付けない。
			if (!input.IsKeyTriggered(DIK_R)) {
				return;
			}

			// Sceneの切り替えは暗転しきった後のUpdateの冒頭で行われるので、ここでは予約だけして実行中のSceneを壊さない。
			m_retryRequested = true;
			Game::Manager::SceneManager::Instance().ChangeScene(Game::Scene::SceneType::Game);
		}

		void RetryController::Uninit()
		{
			m_stageFlow = nullptr;
			m_resultOverlay = nullptr;
			m_isInputArmed = false;
			m_retryRequested = false;
		}

		bool RetryController::CanRetry() const noexcept
		{
			// 案内が見えている期間と、入力を受け付ける期間を同じ条件にそろえる。
			return IsActive() &&
				m_stageFlow &&
				m_stageFlow->IsFinished() &&
				m_resultOverlay &&
				m_resultOverlay->IsInstructionShown() &&
				!m_retryRequested;
		}
	} // namespace Component
} // namespace Game
