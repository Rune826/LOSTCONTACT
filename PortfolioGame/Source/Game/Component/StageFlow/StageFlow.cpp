#include "StageFlow.h"

#include <cmath>

#include "../EnemyController/EnemyController.h"
#include "../PlayerController/PlayerController.h"
#include "../PlayerHiding/PlayerHiding.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Utility/Debug.h"

namespace Game {
	namespace Component {
		StageFlow::StageFlow(
			Engine::Component::Transform* player,
			PlayerController* playerController) noexcept
			: m_player(player),
			m_playerController(playerController)
		{
		}

		void StageFlow::Init()
		{
			// Scene生成直後は必ず決着前から始め、古いSceneの結果を持ち越さない。
			m_result = Result::Playing;
			if (!m_player || !m_playerController) {
				Engine::LogError("StageFlowには主人公のTransformとPlayerControllerが必要です。");
				SetActive(false);
			}
		}

		void StageFlow::LateUpdate(float deltaTime)
		{
			(void)deltaTime;
			if (IsFinished() || !m_player) {
				return;
			}

			for (const EnemyController* enemy : m_enemies) {
				if (enemy && IsCaughtBy(*enemy)) {
					FinishAsCaught();
					return;
				}
			}
		}

		void StageFlow::Uninit()
		{
			m_player = nullptr;
			m_playerController = nullptr;
			m_playerHiding = nullptr;
			m_enemies.clear();
			m_result = Result::Playing;
		}

		void StageFlow::AddEnemy(EnemyController* enemy)
		{
			if (enemy) {
				m_enemies.push_back(enemy);
			}
		}

		void StageFlow::SetCaptureDistance(float distance) noexcept
		{
			if (std::isfinite(distance) && distance >= 0.0f) {
				m_captureDistance = distance;
			}
		}

		bool StageFlow::IsCaughtBy(const EnemyController& enemy) const noexcept
		{
			// 巡回・不審・捜索中の鬼は、触れていても捕まえない。
			if (enemy.GetState() != EnemyController::State::Chase) {
				return false;
			}
			// 見られずに隠れている主人公は、鬼がそばまで来ても捕まえない。隠れる瞬間を見られていれば捕まる。
			if (m_playerHiding && m_playerHiding->IsHidden() && !m_playerHiding->IsExposed()) {
				return false;
			}
			Engine::GameObject* owner = enemy.GetOwner();
			const Engine::Component::Transform* enemyTransform = owner
				? owner->GetComponent<Engine::Component::Transform>()
				: nullptr;
			if (!enemyTransform) {
				return false;
			}

			const Engine::Vector3 offset = enemyTransform->GetPosition() - m_player->GetPosition();
			const float distance = Engine::Vector3(offset.x, 0.0f, offset.z).Length();
			return std::isfinite(distance) && distance <= m_captureDistance;
		}

		void StageFlow::FinishAsCaught() noexcept
		{
			// 結果を先に確定し、同じフレームに別の鬼が捕まえても二度処理しない。
			m_result = Result::Caught;
			if (m_playerController) {
				m_playerController->SetControlEnabled(false);
			}
			if (m_playerHiding) {
				m_playerHiding->SetLocked(true);
			}
			for (EnemyController* enemy : m_enemies) {
				if (enemy) {
					enemy->SetHalted(true);
				}
			}
			Engine::LogInfo("鬼に捕まりました。");
		}
	} // namespace Component
} // namespace Game
