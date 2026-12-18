//! @file EnemyControllerCover.cpp
//! @brief EnemyControllerのうち、見えているPlayerと物陰から撃ち合う所の実装
//! @detail 物陰はEnemyCover::Chooseが選び、決めた物陰は行き先の宣言（役「物陰」）で仲間へ知らせる。
//! 向かう（走る）→ 隠れる（低い物陰ではしゃがむ。弾倉はここで替える）→ 身を出す（立つ・横の点へ出て、連射を撃つ）→ 隠れる … を繰り返す。
//! 決めた間隔で物陰を見直し、回り込まれて役に立たなくなれば選び直す。選べなければ物陰を出て、止まって撃つ（ActEngage）。

#include "EnemyController.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "EnemyControllerDetail.h"
#include "../EnemyGun/EnemyGun.h"
#include "../EnemyVision/EnemyVision.h"
#include "../../Manager/CalloutManager/CalloutManager.h"
#include "../../Manager/NavigationManager/NavigationManager.h"
#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/Gizmos/Gizmos.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"

namespace Game {
	namespace Component {
		using namespace EnemyDetail;
		using Engine::AI::NodeStatus;

		namespace {
			//! 物陰・身を出す所に着いたとみなす距離。
			constexpr float CoverArriveDistance = 10.0f;
			//! 隠れる・身を出す間に、これより離れていたらその所へ戻る距離。
			//! @detail 着いたとみなす距離より広くする。同じだと、着いた所で「離れている・もう着いている」を繰り返して動けなくなる。
			constexpr float CoverReturnDistance = 25.0f;
			//! 身を出していても見えない時に、隠れ直すまでの秒数。
			constexpr float ExposeBlindSeconds = 1.0f;
			//! 隠れる秒数の揺れを決める数列（黄金比）。
			constexpr float CoverSequenceStep = 0.618034f;
			//! 視線（弾）を遮る物。EnemyVisionと同じ。
			constexpr Engine::LayerMask CoverSightMask =
				Engine::LayerMask::FromLayers({ Engine::CollisionLayer::Wall, Engine::CollisionLayer::Ground });
			//! ギズモ：物陰の色。
			constexpr ImU32 CoverColor = IM_COL32(150, 255, 120, 230);
			//! ギズモ：段階の文字の高さ。
			constexpr float CoverTextHeight = 55.0f;

			//----------------------------------------------------------------------------
			//! 今の時刻を返す。
			//! @return CalloutManagerの時計（ゲームの時間）の今の時刻
			//----------------------------------------------------------------------------
			float Now() noexcept
			{
				return Game::Manager::CalloutManager::Instance().GetNow();
			}

			//----------------------------------------------------------------------------
			//! fromからtoへ視線（弾）が通るかを、当たり判定のレイで調べる。
			//! @param [in] from 始まりの点
			//! @param [in] to   終わりの点
			//! @retval true  通る（2点がほぼ重なる時も）
			//! @retval false 壁・地面に遮られる
			//----------------------------------------------------------------------------
			bool IsLineClear(const Engine::Vector3& from, const Engine::Vector3& to)
			{
				Engine::Vector3 direction = to - from;
				const float distance = direction.Length();
				if (distance <= 1.0e-4f) {
					return true;
				}
				direction /= distance;
				Engine::Collision::RaycastHit hit;
				return !Engine::Manager::ColliderManager::Instance().Raycast(from, direction, distance, CoverSightMask, hit);
			}

			//----------------------------------------------------------------------------
			//! 物陰で撃ち合う段階の名前を返す。
			//! @param [in] phase 段階（CoverPhaseの値）
			//! @return 段階の名前（「隠れる」など）
			//----------------------------------------------------------------------------
			const char* PhaseName(int phase) noexcept
			{
				switch (phase) {
				case 0: return "物陰へ向かう";
				case 1: return "隠れる";
				default: return "身を出して撃つ";
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 見えているPlayerと、物陰から撃ち合うかを設定する。
		//! @detail 自己検証で、止まって撃つ前提の項目では使わない。
		//----------------------------------------------------------------------------
		void EnemyController::SetCoverEnabled(bool enabled) noexcept
		{
			m_tactics.UseCover = enabled;
			if (!enabled) {
				LeaveCover();
			}
		}

		//----------------------------------------------------------------------------
		//! 物陰を出る（物陰の宣言を消し、立つ）。
		//----------------------------------------------------------------------------
		void EnemyController::LeaveCover() noexcept
		{
			if (m_cover.IsActive && m_intent.HasValue && m_intent.IntentRole == EnemyTactics::Role::Cover) {
				m_intent = EnemyTactics::CurrentIntent{};
			}
			m_cover = CoverFight{};
			SetCrouched(false);
		}

		//----------------------------------------------------------------------------
		//! 物陰を選ぶ時の調整値を、自分の調整値から作る。
		//! @detail 遠い側の距離と好む距離は射程から決め、低い物陰で隠れた頭と胴の高さは、しゃがんだ時の目と体の高さから決める。
		//----------------------------------------------------------------------------
		EnemyCover::Settings EnemyController::MakeCoverSettings() const noexcept
		{
			EnemyCover::Settings settings;
			settings.MaxTravel = m_tactics.CoverMaxTravel;
			settings.MinRange = m_tactics.CoverMinRange;
			settings.MaxRange = m_holdDistance * 1.1f;
			settings.PreferredRange = (std::min)(m_tactics.CoverPreferredRange, m_holdDistance);
			settings.LowHideHead = m_crouchEyeHeight;
			settings.LowHideChest = m_crouchBodyHeight * 0.5f;
			return settings;
		}

		//----------------------------------------------------------------------------
		//! 物陰を選ぶ時の材料を、自分の位置・知っている位置・宣言・聞いた仲間の宣言・仲間の今の位置から作る。
		//! @detail 仲間の宣言は、聞いた順に左右されないよう番号順に並べて渡す。
		//----------------------------------------------------------------------------
		EnemyCover::Input EnemyController::MakeCoverInput(float now) const
		{
			EnemyCover::Input input;
			input.SelfId = m_calloutId;
			input.SelfPosition = m_transform->GetPosition();
			input.TargetPosition = m_memory.Center;
			input.Now = now;
			input.Current = m_intent;
			input.Allies = GetHeardAllies();
			// 起きている仲間の今の位置（射線の上に立たない・射線に仲間がいる物陰を選ばない）。並びは仲間の登録順。
			for (const EnemyController* ally : m_allies) {
				if (ally && !ally->IsSleeping()) {
					input.AllyPositions.push_back(ally->GetPosition());
				}
			}
			return input;
		}

		//----------------------------------------------------------------------------
		//! 見張る所（物陰。選べなければ今いる所）を選ぶ。
		//! @detail 物陰で撃ち合う時と同じ選び方（EnemyCover::Choose）を、Playerの位置を最後に知った所にして使う
		//! （最後に知った所との間に障害物を挟み、身を出せばそこを撃てる物陰）。距離の上限は見張りの上限にする。
		//! 仲間の物陰・見張る所と重ならないよう、仲間の「見張る」宣言も物陰の受け持ちとして比べる。
		//! 物陰を使わない設定か、選べなければ、選んだ時にいた所で見張る。
		//----------------------------------------------------------------------------
		void EnemyController::ChooseWatchSpot(float now) noexcept
		{
			m_lost.HasSpot = true;
			m_lost.IsCoverSpot = false;
			m_lost.IsLowCover = false;
			m_lost.Spot = m_transform->GetPosition();
			m_lost.IsSpotArrived = false;
			if (!m_tactics.UseCover) {
				return;
			}
			EnemyCover::Input input = MakeCoverInput(now);
			for (EnemyTactics::AllyIntent& ally : input.Allies) {
				if (ally.IntentRole == EnemyTactics::Role::Watch) {
					ally.IntentRole = EnemyTactics::Role::Cover;
				}
			}
			if (input.Current.HasValue && input.Current.IntentRole == EnemyTactics::Role::Watch) {
				input.Current.IntentRole = EnemyTactics::Role::Cover;
			}
			EnemyCover::Settings settings = MakeCoverSettings();
			settings.MaxRange = m_tactics.WatchCoverMaxRange;
			settings.PreferredRange = (std::min)(m_tactics.CoverPreferredRange, m_tactics.WatchCoverMaxRange);
			const auto& navigation = Game::Manager::NavigationManager::Instance();
			const EnemyCover::Choice choice = EnemyCover::Choose(input, settings,
				navigation.HasMesh() ? &navigation.GetMesh() : nullptr, &navigation.GetCoverPoints(), IsLineClear);
			if (!choice.Found) {
				return;
			}
			m_lost.IsCoverSpot = true;
			m_lost.IsLowCover = choice.CoverKind == Engine::Navigation::NavMeshCoverPoints::Kind::Low;
			m_lost.Spot = choice.Position;
		}

		//----------------------------------------------------------------------------
		//! 物陰を選び、選べたら向かい始めて、役「物陰」として宣言する。
		//! @detail 仲間の宣言は、聞いた順に左右されないよう番号順に並べて渡す。
		//----------------------------------------------------------------------------
		bool EnemyController::ChooseCover(float now, int excluded) noexcept
		{
			EnemyCover::Input input = MakeCoverInput(now);
			if (excluded >= 0) {
				input.Excluded.push_back(excluded);
			}
			const auto& navigation = Game::Manager::NavigationManager::Instance();
			const EnemyCover::Choice choice = EnemyCover::Choose(input, MakeCoverSettings(),
				navigation.HasMesh() ? &navigation.GetMesh() : nullptr, &navigation.GetCoverPoints(), IsLineClear);
			if (!choice.Found) {
				return false;
			}
			m_cover = CoverFight{};
			m_cover.IsActive = true;
			m_cover.Choice = choice;
			m_cover.Phase = CoverPhase::Moving;
			// 低い物陰でしゃがんでいる間に選び直した時は、立って次の物陰へ走る（しゃがんだ姿勢・低い目のまま走らない）。
			SetCrouched(false);
			EnemyTactics::Decision decision;
			decision.DecidedRole = EnemyTactics::Role::Cover;
			decision.Destination = choice.Position;
			decision.FacePoint = m_memory.Center;
			AdoptDecision(decision, now);
			return true;
		}

		//----------------------------------------------------------------------------
		//! 見えている間に物陰を選び、撃ち合う間は物陰を見直す。
		//! @detail 物陰を使わない設定か、射程が無い（撃たない）時は、物陰を出る。
		//----------------------------------------------------------------------------
		void EnemyController::UpdateCover(float deltaTime) noexcept
		{
			m_coverTimer -= deltaTime;
			if (!m_tactics.UseCover || m_holdDistance <= m_chaseStopDistance) {
				if (m_cover.IsActive) {
					LeaveCover();
				}
				return;
			}
			const float now = Now();
			const float age = m_memory.GetAge(now);
			if (m_cover.IsActive) {
				// 見失って長くなれば、物陰を出て、見えていない間の役（出口・回り込み・追う）へ。
				if (age > m_tactics.CoverKeepSeconds) {
					LeaveCover();
					return;
				}
				if (m_coverTimer <= 0.0f) {
					m_coverTimer = m_tactics.CoverRecheckInterval;
					// 回り込まれて役に立たなくなった・射程の外へ出られた時は、別の物陰を選び直す（選べなければ出る）。
					if (!EnemyCover::IsStillGood(m_cover.Choice, m_memory.Center, MakeCoverSettings(),
						&Game::Manager::NavigationManager::Instance().GetCoverPoints(), IsLineClear)) {
						const int current = m_cover.Choice.Point;
						if (!ChooseCover(now, current)) {
							LeaveCover();
						}
					}
				}
				return;
			}
			// 物陰に入るのは、見えている（見失ってすぐ）の間だけ。
			const bool isFreshSight = m_vision->CanSeeTarget() ||
				(m_memory.Origin == EnemyMemory::Source::Sight && age < m_tactics.FreshSightSeconds);
			if (!isFreshSight || m_coverTimer > 0.0f) {
				return;
			}
			m_coverTimer = m_tactics.CoverRecheckInterval;
			ChooseCover(now, -1);
		}

		//----------------------------------------------------------------------------
		//! 物陰で撃ち合っているかを返す（ビヘイビアツリーの条件）。
		//----------------------------------------------------------------------------
		bool EnemyController::IsCoverFighting() const
		{
			return m_cover.IsActive;
		}

		//----------------------------------------------------------------------------
		//! 物陰に隠れる段階へ移る。
		//----------------------------------------------------------------------------
		void EnemyController::EnterCoverHide() noexcept
		{
			m_cover.Phase = CoverPhase::Hiding;
			// 隠れる秒数を、回数とEnemyごとの値で少しずつ変える（乱数は使わない）。
			const float sequence = static_cast<float>(m_coverCount) * CoverSequenceStep + m_lookSeed;
			++m_coverCount;
			const float ratio = (sequence - std::floor(sequence)) * 2.0f - 1.0f;
			m_cover.PhaseTimer = (std::max)(m_tactics.CoverHideSeconds + ratio * m_tactics.CoverHideSpread, 0.2f);
			m_mover.ResetProgress();
			m_mover.ClearPath();
		}

		//----------------------------------------------------------------------------
		//! 物陰から身を出す段階へ移る。
		//! @detail 身を出した時の銃の撃った回数を覚えておき、決めた連射の数を撃ったら隠れ直す。
		//----------------------------------------------------------------------------
		void EnemyController::EnterCoverExpose() noexcept
		{
			m_cover.Phase = CoverPhase::Exposing;
			m_cover.PhaseTimer = 0.0f;
			m_cover.BlindTimer = 0.0f;
			if (const Engine::GameObject* owner = GetOwner()) {
				if (const EnemyGun* gun = owner->GetComponent<EnemyGun>()) {
					m_cover.ShotsAtExpose = gun->GetShotCount();
				}
			}
			m_mover.ResetProgress();
			m_mover.ClearPath();
		}

		//----------------------------------------------------------------------------
		//! 物陰へ向かい、隠れては身を出して撃つ。
		//! @detail 身を出している間は、決めた連射の数を撃った・身を出している秒数の上限を過ぎた・
		//! 見えないまま決めた秒数が過ぎた・弾倉を替え始めた、のどれかで隠れ直す。
		//----------------------------------------------------------------------------
		NodeStatus EnemyController::ActCoverFight(float deltaTime)
		{
			if (!m_cover.IsActive) {
				return NodeStatus::Failure;
			}
			const Engine::Vector3 position = m_transform->GetPosition();
			const Engine::Vector3 target = m_memory.Center;
			const bool isLow = m_cover.Choice.CoverKind == Engine::Navigation::NavMeshCoverPoints::Kind::Low;
			EnemyGun* gun = GetOwner() ? GetOwner()->GetComponent<EnemyGun>() : nullptr;
			switch (m_cover.Phase) {
			case CoverPhase::Moving: {
				const MoveResult result = m_mover.MoveTowards(
					m_cover.Choice.Position, m_chaseSpeed, CoverArriveDistance, false, true, true, deltaTime);
				if (result == MoveResult::Blocked) {
					LeaveCover();
					m_coverTimer = m_tactics.CoverRecheckInterval;
					return NodeStatus::Failure;
				}
				if (result == MoveResult::Arrived) {
					EnterCoverHide();
				}
				return NodeStatus::Running;
			}
			case CoverPhase::Hiding: {
				// 高い物陰で横へ出ていた時は、隠れる所へ戻る。
				if (HorizontalDistance(position, m_cover.Choice.Position) > CoverReturnDistance) {
					SetCrouched(false);
					// 戻れない（隠れる所に仲間が立っている・経路が無い）時は、物陰を出る。隠れる秒数は着いてからしか進まないので、
					// 結果を見ないと、その場で足踏みしたまま、撃たずに居続ける。
					if (m_mover.MoveTowards(m_cover.Choice.Position, m_chaseSpeed, CoverArriveDistance, false, true, false, deltaTime) ==
						MoveResult::Blocked) {
						LeaveCover();
						m_coverTimer = m_tactics.CoverRecheckInterval;
						return NodeStatus::Failure;
					}
					return NodeStatus::Running;
				}
				SetCrouched(isLow);
				m_mover.SetMoveTarget(target);
				m_mover.TurnTowards(target - position, deltaTime);
				// 弾倉は隠れている間に替える。
				if (gun && !gun->IsReloading() && gun->GetMagazine() < m_tactics.CoverReloadBelow) {
					gun->RequestReload();
				}
				m_cover.PhaseTimer -= deltaTime;
				if (m_cover.PhaseTimer <= 0.0f && !(gun && gun->IsReloading())) {
					EnterCoverExpose();
				}
				return NodeStatus::Running;
			}
			case CoverPhase::Exposing:
			default: {
				SetCrouched(false);
				// 高い物陰は、端の外の身を出す所へ出る（低い物陰はその場で立つ）。
				if (HorizontalDistance(position, m_cover.Choice.ExposePosition) > CoverReturnDistance) {
					// 身を出す所へ行けない時も、物陰を出る（身を出している秒数は、着いてからしか進まない）。
					if (m_mover.MoveTowards(m_cover.Choice.ExposePosition, m_chaseSpeed, CoverArriveDistance, false, true, false, deltaTime) ==
						MoveResult::Blocked) {
						LeaveCover();
						m_coverTimer = m_tactics.CoverRecheckInterval;
						return NodeStatus::Failure;
					}
					return NodeStatus::Running;
				}
				m_mover.SetMoveTarget(target);
				const bool isFacing = m_mover.TurnTowards(target - position, deltaTime);
				const bool shoots = m_holdDistance > m_chaseStopDistance;
				m_isAiming = shoots;
				m_isReadyToFire = shoots && isFacing;
				m_cover.PhaseTimer += deltaTime;
				m_cover.BlindTimer = m_vision->CanSeeTarget() ? 0.0f : m_cover.BlindTimer + deltaTime;
				const std::uint32_t shots = gun ? gun->GetShotCount() - m_cover.ShotsAtExpose : 0u;
				const std::uint32_t wanted = gun ? static_cast<std::uint32_t>((std::max)(gun->GetBurstCount(), 1) * m_tactics.CoverBurstsPerExpose) : 0u;
				if ((gun && shots >= wanted) || m_cover.PhaseTimer >= m_tactics.CoverExposeMaxSeconds ||
					m_cover.BlindTimer >= ExposeBlindSeconds || (gun && gun->IsReloading())) {
					EnterCoverHide();
				}
				return NodeStatus::Running;
			}
			}
		}

		//----------------------------------------------------------------------------
		//! 段階の名前を返す（インスペクター用）。
		//----------------------------------------------------------------------------
		std::string EnemyController::GetCoverText() const
		{
			if (!m_cover.IsActive) {
				return {};
			}
			return PhaseName(static_cast<int>(m_cover.Phase));
		}

		//----------------------------------------------------------------------------
		//! 物陰と身を出す所・段階の名前を、ギズモとして描く。
		//! @detail 自分から物陰へ線を引き、物陰に印と段階の名前を出す。身を出す所が物陰と違えば、そこへも線を引く。
		//----------------------------------------------------------------------------
		void EnemyController::DrawCoverGizmos() const
		{
			if (!m_cover.IsActive || !m_transform) {
				return;
			}
			const Engine::Vector3 lift(0.0f, 4.0f, 0.0f);
			Engine::Editor::Gizmos::Line(m_transform->GetPosition() + lift, m_cover.Choice.Position + lift, CoverColor);
			Engine::Editor::Gizmos::Marker(m_cover.Choice.Position + lift, CoverColor, 8.0f);
			if (Engine::Vector3::DistanceSquared(m_cover.Choice.ExposePosition, m_cover.Choice.Position) > 1.0f) {
				Engine::Editor::Gizmos::Line(m_cover.Choice.Position + lift, m_cover.Choice.ExposePosition + lift, CoverColor);
			}
			Engine::Editor::Gizmos::Text(m_cover.Choice.Position + Engine::Vector3(0.0f, CoverTextHeight, 0.0f),
				PhaseName(static_cast<int>(m_cover.Phase)), CoverColor);
		}
	} // namespace Component
} // namespace Game
