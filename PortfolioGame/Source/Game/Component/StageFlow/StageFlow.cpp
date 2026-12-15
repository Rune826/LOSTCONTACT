//! @file StageFlow.cpp
//! @brief StageFlowコンポーネントの実装

#include "StageFlow.h"

#include <cmath>

#include "../EnemyController/EnemyController.h"
#include "../EnemyVision/EnemyVision.h"
#include "../PlayerController/PlayerController.h"
#include "../PlayerHealth/PlayerHealth.h"
#include "../PlayerHiding/PlayerHiding.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Component {
		//----------------------------------------------------------------------------
		//! Playerの足元のTransformと、決着した時に止める操作を受け取って作る。
		//----------------------------------------------------------------------------
		StageFlow::StageFlow(
			Engine::Component::Transform* player,
			PlayerController* playerController) noexcept
			: m_player(player),
			m_playerController(playerController)
		{
		}

		//----------------------------------------------------------------------------
		//! 決着前の状態から始める。
		//! @detail PlayerのTransformかPlayerControllerが無ければ、エラーを出してこのコンポーネントを止める。
		//----------------------------------------------------------------------------
		void StageFlow::Init()
		{
			// Scene生成直後は必ず決着前から始め、古いSceneの結果を持ち越さない。
			m_result = Result::Playing;
			if (!m_player || !m_playerController) {
				Engine::LogError("StageFlowには主人公のTransformとPlayerControllerが必要です。");
				SetActive(false);
			}
		}

		//----------------------------------------------------------------------------
		//! 目標地点に触れたか・体力が尽きたかを見て、決着させる。
		//! @detail 押し戻し後の位置で判定するため、LateUpdateで行う。決着した後は何もしない。
		//----------------------------------------------------------------------------
		void StageFlow::LateUpdate(float deltaTime)
		{
			(void)deltaTime;
			if (IsFinished() || !m_player) {
				return;
			}

			// 倒れるのと同じフレームならクリアを優先するため、先に目標地点を調べる。
			if (IsTouchingGoal()) {
				Finish(Result::Cleared);
				return;
			}
			// 体力が尽きたら、倒れて決着する（企画書「体力とリトライ」）。
			if (m_playerHealth && m_playerHealth->IsDepleted()) {
				Finish(Result::Down);
			}
		}

		//----------------------------------------------------------------------------
		//! 目標地点を設定する。
		//! @detail halfSizeが0以下か有限でない時、playerRadiusが負か有限でない時は、何もしない。
		//----------------------------------------------------------------------------
		void StageFlow::SetGoal(const Engine::Vector3& center, float halfSize, float playerRadius) noexcept
		{
			if (std::isfinite(halfSize) && halfSize > 0.0f && std::isfinite(playerRadius) && playerRadius >= 0.0f) {
				m_goalCenter = center;
				m_goalHalfSize = halfSize;
				m_playerRadius = playerRadius;
				m_hasGoal = true;
			}
		}

		//----------------------------------------------------------------------------
		//! 決着を取り消して遊べる状態へ戻す。
		//! @detail Playerの操作・隠れ場所の出入り・体力（最大へ戻し、倒れた状態と無敵を解く）・Enemyの視界を戻す。
		//! Enemyの停止は戻さない。
		//! 1回の自己検証の中で、クリアと倒れた決着の両方を確かめるために使う。
		//----------------------------------------------------------------------------
		void StageFlow::ResetResult() noexcept
		{
			m_result = Result::Playing;
			if (m_playerController) {
				m_playerController->SetControlEnabled(true);
			}
			if (m_playerHiding) {
				m_playerHiding->SetLocked(false);
			}
			// 体力は最大へ戻し、倒れた状態と無敵を解く。
			if (m_playerHealth) {
				m_playerHealth->ResetHealth();
				m_playerHealth->SetInvulnerable(false);
			}
			for (EnemyController* enemy : m_enemies) {
				if (enemy) {
					SetVisionPaused(*enemy, false);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! Enemyの視界を止める・戻す。
		//! @detail 決着の後ろで、視認のゲージが動かないようにする。同じGameObjectにEnemyVisionが無ければ何もしない。
		//----------------------------------------------------------------------------
		void StageFlow::SetVisionPaused(EnemyController& enemy, bool paused) noexcept
		{
			if (Engine::GameObject* owner = enemy.GetOwner()) {
				if (EnemyVision* vision = owner->GetComponent<EnemyVision>()) {
					vision->SetPaused(paused);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! Playerの体が目標地点に触れているかを返す。
		//----------------------------------------------------------------------------
		bool StageFlow::IsTouchingGoal() const noexcept
		{
			if (!m_hasGoal || !m_player) {
				return false;
			}
			// 隠れている間は目標地点に触れられない（隠れ場所の正面に見えない状態で立っているだけ）。
			if (m_playerHiding && m_playerHiding->IsHidden()) {
				return false;
			}
			// Playerの体（円）と目標地点（正方形）が重なるかを、正方形の上で体の中心に一番近い点までの水平距離で見る。
			// 各軸の距離だけで見ると、正方形の角の斜め外側で、体が触れる前にクリアになってしまう。
			const Engine::Vector3 offset = m_player->GetPosition() - m_goalCenter;
			const float outsideX = (std::max)(0.0f, std::abs(offset.x) - m_goalHalfSize);
			const float outsideZ = (std::max)(0.0f, std::abs(offset.z) - m_goalHalfSize);
			return outsideX * outsideX + outsideZ * outsideZ <= m_playerRadius * m_playerRadius;
		}

		//----------------------------------------------------------------------------
		//! Player・Enemyへの参照を手放し、決着と目標地点を消す。
		//----------------------------------------------------------------------------
		void StageFlow::Uninit()
		{
			m_player = nullptr;
			m_playerController = nullptr;
			m_playerHiding = nullptr;
			m_playerHealth = nullptr;
			m_enemies.clear();
			m_result = Result::Playing;
			m_hasGoal = false;
		}

		//----------------------------------------------------------------------------
		//! 決着した時に止めるEnemyを登録する。
		//----------------------------------------------------------------------------
		void StageFlow::AddEnemy(EnemyController* enemy)
		{
			if (enemy) {
				m_enemies.push_back(enemy);
			}
		}

		//----------------------------------------------------------------------------
		//! 結果を確定し、Playerの操作・隠れ場所の出入り・すべてのEnemyを止める。
		//! @detail 倒れた時は体力へ倒れた事を伝えて伏せた姿勢にし、クリアした時は体力を最大へ戻して無敵にする。
		//----------------------------------------------------------------------------
		void StageFlow::Finish(Result result) noexcept
		{
			// 結果を先に確定する。
			m_result = result;
			if (m_playerController) {
				m_playerController->SetControlEnabled(false);
			}
			if (m_playerHiding) {
				m_playerHiding->SetLocked(true);
			}
			for (EnemyController* enemy : m_enemies) {
				if (enemy) {
					enemy->SetHalted(true);
					SetVisionPaused(*enemy, true);
				}
			}
			if (m_playerHealth) {
				if (result == Result::Down) {
					// 倒れた事を伝える（見た目は倒れるモーションを再生し、画面は暗い赤へ沈む）。
					m_playerHealth->SetDown(true);
				}
				else if (result == Result::Cleared) {
					// クリアした後に、遅れて届いた弾で倒れたり、結果の画面に赤みが残ったりしないようにする。
					m_playerHealth->ResetHealth();
					m_playerHealth->SetInvulnerable(true);
				}
			}
			if (result == Result::Down && m_playerController) {
				// 伏せた姿勢にする。カメラが床の近くまで下がり、倒れるモーションが無い時も、伏せた待機の姿勢で倒れて見える。
				m_playerController->SetProne(true);
			}
			Engine::LogInfo(result == Result::Cleared ? "目標地点に着きました（クリア）。" : "体力が尽きて倒れました。");
		}
	} // namespace Component
} // namespace Game
