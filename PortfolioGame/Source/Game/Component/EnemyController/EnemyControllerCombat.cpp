//! @file EnemyControllerCombat.cpp
//! @brief EnemyControllerのうち、戦闘態勢・追跡の中身（ビヘイビアツリー）の実装
//! @detail 状態の移り変わり（巡回〜追跡・眠り）はEnemyController.cpp（UpdateStateなど）が決める。ここは、戦闘態勢・追跡の間に
//! 「どう動くか」を、上から順に条件を見て1つ選ぶ。条件と行動は、Enemy自身のメンバー関数で書く。

#include "EnemyController.h"

#include "EnemyControllerDetail.h"
#include "../EnemyVision/EnemyVision.h"
#include "../../Manager/CalloutManager/CalloutManager.h"
#include "../../../Engine/Component/Transform/Transform.h"

namespace Game {
	namespace Component {
		using namespace EnemyDetail;
		using Engine::AI::NodeStatus;

		//----------------------------------------------------------------------------
		//! 戦闘態勢・追跡の中身のビヘイビアツリーを組み立てる。
		//! @detail 根は「戦闘」の選択で、「戦闘態勢」と「追跡」の枝を持つ。枝の名前はインスペクター・ギズモの今の行動に出る。
		//----------------------------------------------------------------------------
		void EnemyController::BuildCombatTree()
		{
			auto& tree = m_combatTree;
			// 戦闘態勢：見えていれば構える・詰める。見失ったら最後に知った所へ走り、着いたらその場で見回す。
			auto* combat = tree.MakeSequence("戦闘態勢", {
				tree.MakeCondition("戦闘態勢か", &EnemyController::IsCombatState),
				tree.MakeSelector("動き", {
					// 物陰を決めていれば、隠れては身を出して撃つ（EnemyControllerCover.cpp）。
					tree.MakeSequence("物陰で撃ち合う", {
						tree.MakeCondition("物陰を決めているか", &EnemyController::IsCoverFighting),
						tree.MakeAction("隠れては身を出して撃つ", &EnemyController::ActCoverFight) }),
					tree.MakeSequence("見えている", {
						tree.MakeCondition("見えているか", &EnemyController::IsTargetVisible),
						tree.MakeAction("構える・詰める", &EnemyController::ActEngage) }),
					// 見えていない間は、決めた役（EnemyControllerTactics.cpp）に従う。役が「追う」なら最後に知った所へ。
					tree.MakeSequence("出口を押さえる", {
						tree.MakeCondition("出口の役か", &EnemyController::IsHoldingExitRole),
						tree.MakeAction("出口へ走って構える", &EnemyController::ActHoldExit) }),
					tree.MakeSequence("回り込む", {
						tree.MakeCondition("回り込む役か", &EnemyController::IsFlankingRole),
						tree.MakeAction("回り込む所へ走る", &EnemyController::ActFlank) }),
					// 全員が見失った後、確かめる役でなければ、物陰（無ければその場）で最後に知った所へ構えて見張る。
					tree.MakeSequence("見張る", {
						tree.MakeCondition("見張り役か", &EnemyController::IsWatchingRole),
						tree.MakeAction("構えて見張る", &EnemyController::ActWatch) }),
					tree.MakeSequence("最後に知った所へ", {
						tree.MakeCondition("まだ着いていないか", &EnemyController::IsNotArrived),
						tree.MakeAction("走って向かう", &EnemyController::ActRunToKnownInCombat) }),
					tree.MakeAction("その場で見回す", &EnemyController::ActLookAroundHere) }) });
			// 追跡：見張り役は見張り続ける。確かめる役は最後に知った所へ走り、着いたら周りを見て回る。
			auto* pursuit = tree.MakeSequence("追跡", {
				tree.MakeCondition("追跡か", &EnemyController::IsPursuitState),
				tree.MakeSelector("動き", {
					tree.MakeSequence("見張る", {
						tree.MakeCondition("見張り役か", &EnemyController::IsWatchingRole),
						tree.MakeAction("構えて見張る", &EnemyController::ActWatch) }),
					tree.MakeSequence("最後に知った所へ", {
						tree.MakeCondition("まだ着いていないか", &EnemyController::IsNotArrived),
						tree.MakeAction("走って向かう", &EnemyController::ActRunToKnownInPursuit) }),
					// 着いたら、推定の範囲の中を仲間と分けて探す（選べる地点が無ければ、周りを見て回る）。
					tree.MakeSequence("手分けして探す", {
						tree.MakeCondition("手分けするか", &EnemyController::IsSplitSearchEnabled),
						tree.MakeAction("探す地点へ歩いて見回す", &EnemyController::ActSplitSearch) }),
					tree.MakeAction("周りを見て回る", &EnemyController::ActSearchAround) }) });
			tree.SetRoot(tree.MakeSelector("戦闘", { combat, pursuit }));
		}

		//----------------------------------------------------------------------------
		//! 戦闘態勢の中身を動かす（ビヘイビアツリーで「どう動くか」を決める。状態は変えない）。
		//! @detail 何も知らないまま戦闘態勢になった時は、自分の位置を仮の中心にする。
		//----------------------------------------------------------------------------
		void EnemyController::UpdateCombat(float deltaTime) noexcept
		{
			if (!m_memory.HasValue) {
				Remember(m_transform->GetPosition(), EnemyMemory::Source::Assumed);
			}
			// 見失っている間は、射程の内側で止まっていた事を忘れ、見失ってからの時間を数える。
			if (!m_vision->CanSeeTarget()) {
				m_isHolding = false;
				m_lostTimer += deltaTime;
			}
			// 見えている間は物陰を選び、撃ち合う間は見直す。全員が見失った後は、確かめる役か見張り役かを決める。
			// 撃ち合っていなければ、見えていない間の役と行き先を決め直す。
			UpdateCover(deltaTime);
			UpdateLostDuty(Game::Manager::CalloutManager::Instance().GetNow());
			if (m_cover.IsActive) {
				UpdateIntentUpkeep(deltaTime);
			}
			else {
				UpdateTactics(deltaTime);
			}
			m_combatTree.Tick(*this, deltaTime);
		}

		//----------------------------------------------------------------------------
		//! 追跡の中身を動かす（ビヘイビアツリーで「どう動くか」を決める。状態は変えない）。
		//----------------------------------------------------------------------------
		void EnemyController::UpdatePursuit(float deltaTime) noexcept
		{
			// 探す地点の宣言を念押しし、古い仲間の宣言を忘れる。選び直しを待つ時間も進める。
			UpdateIntentUpkeep(deltaTime);
			m_decideTimer -= deltaTime;
			// 確かめる役か見張り役かを決め直す。見張り役で役を宣言していなければ（出口へ行けなかった時など）、決め直す。
			const float now = Game::Manager::CalloutManager::Instance().GetNow();
			UpdateLostDuty(now);
			if (m_lost.Role == LostRole::Watcher && !m_intent.HasValue && m_decideTimer <= 0.0f) {
				DecideTactics(now, false);
				m_decideTimer = m_tactics.DecideInterval;
			}
			m_combatTree.Tick(*this, deltaTime);
		}

		//----------------------------------------------------------------------------
		//! 戦闘態勢かを返す（ビヘイビアツリーの条件）。
		//----------------------------------------------------------------------------
		bool EnemyController::IsCombatState() const
		{
			return m_state == State::Combat;
		}

		//----------------------------------------------------------------------------
		//! 追跡かを返す（ビヘイビアツリーの条件）。
		//----------------------------------------------------------------------------
		bool EnemyController::IsPursuitState() const
		{
			return m_state == State::Pursuit;
		}

		//----------------------------------------------------------------------------
		//! Playerが見えているかを返す（ビヘイビアツリーの条件）。
		//----------------------------------------------------------------------------
		bool EnemyController::IsTargetVisible() const
		{
			// EnemyVisionは見えている間、最後に見た位置をPlayerの今の位置へ更新し続ける。
			return m_vision->CanSeeTarget();
		}

		//----------------------------------------------------------------------------
		//! 最後に知った所へまだ着いていないかを返す（ビヘイビアツリーの条件）。
		//----------------------------------------------------------------------------
		bool EnemyController::IsNotArrived() const
		{
			return !m_hasArrived;
		}

		//----------------------------------------------------------------------------
		//! 見えているPlayerへ、射程の内側なら止まって構え、外なら走って近づく。
		//----------------------------------------------------------------------------
		NodeStatus EnemyController::ActEngage(float deltaTime)
		{
			const Engine::Vector3 position = m_transform->GetPosition();
			const Engine::Vector3 target = m_memory.Center;
			// Playerが逃げ続けている間は距離が縮まらないこともあるので、阻まれ判定はしない。
			m_mover.ResetProgress();
			// 射程の内側なら、近づかずに止まって構える（企画書「警備兵の捜索と戦闘態勢」：見えている間は止まって撃つ）。
			// 射程が無い（0）時は、今までどおり、体が触れる手前まで詰めて向き直るだけ。
			const bool shoots = m_holdDistance > m_chaseStopDistance;
			// 止まった後は、少し離れられただけでは歩き出さない（射程の境目で、止まる・歩き出すを繰り返さない）。
			const float stopDistance = shoots ? m_holdDistance * (m_isHolding ? HoldReleaseRatio : 1.0f) : m_chaseStopDistance;
			if (HorizontalDistance(position, target) <= stopDistance) {
				m_isHolding = shoots;
				m_mover.SetMoveTarget(target);
				const bool isFacing = m_mover.TurnTowards(target - position, deltaTime);
				m_isAiming = shoots;
				m_isReadyToFire = shoots && isFacing;
				return NodeStatus::Running;
			}
			m_isHolding = false;
			m_mover.MoveTowards(target, m_chaseSpeed, m_chaseStopDistance, false, false, true, deltaTime);
			return NodeStatus::Running;
		}

		//----------------------------------------------------------------------------
		//! 戦闘態勢で、最後に知った所へ走る。
		//! @detail 一定の間隔で経路を引き直す（逃げる相手が角を曲がっても、回り込む経路へ乗り換える）。着いたら見回しを始める。
		//----------------------------------------------------------------------------
		NodeStatus EnemyController::ActRunToKnownInCombat(float deltaTime)
		{
			// 見失ったら最後に知った位置まで走り、着いたらその場で見回す。壁に阻まれた場合も同じ。
			const MoveResult result = m_mover.MoveTowards(
				m_memory.Center, m_chaseSpeed, LostPositionArriveDistance, false, true, true, deltaTime);
			if (result != MoveResult::Moving) {
				m_hasArrived = true;
				StartLook();
				return NodeStatus::Success;
			}
			return NodeStatus::Running;
		}

		//----------------------------------------------------------------------------
		//! 戦闘態勢で、着いた所でその場で見回す。
		//----------------------------------------------------------------------------
		NodeStatus EnemyController::ActLookAroundHere(float deltaTime)
		{
			UpdateLookAround(deltaTime, false);
			return NodeStatus::Running;
		}

		//----------------------------------------------------------------------------
		//! 追跡で、最後に知った所へ走る。
		//! @detail 着いたら、見て回る地点を決めて見回しを始める。
		//----------------------------------------------------------------------------
		NodeStatus EnemyController::ActRunToKnownInPursuit(float deltaTime)
		{
			// 最後に知った位置（音を聞いた時は音の地点）まで走る。
			const MoveResult result = m_mover.MoveTowards(
				m_memory.Center, m_chaseSpeed, LostPositionArriveDistance, false, true, false, deltaTime);
			if (result != MoveResult::Moving) {
				m_hasArrived = true;
				BeginLookAround();
				return NodeStatus::Success;
			}
			return NodeStatus::Running;
		}

		//----------------------------------------------------------------------------
		//! 追跡で、着いた所の周りの地点を歩いて回って見回す。
		//----------------------------------------------------------------------------
		NodeStatus EnemyController::ActSearchAround(float deltaTime)
		{
			UpdateLookAround(deltaTime, true);
			return NodeStatus::Running;
		}

		//----------------------------------------------------------------------------
		//! 戦闘態勢・追跡の間に、今どの行動をしているかを返す（インスペクター・ギズモに出す）。
		//----------------------------------------------------------------------------
		std::string EnemyController::GetActivityText() const
		{
			if (m_state != State::Combat && m_state != State::Pursuit) {
				return {};
			}
			return m_combatTree.GetActivePath().ToString();
		}
	} // namespace Component
} // namespace Game
