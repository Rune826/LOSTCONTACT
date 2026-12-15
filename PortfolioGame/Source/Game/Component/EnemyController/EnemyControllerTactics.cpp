//! @file EnemyControllerTactics.cpp
//! @brief EnemyControllerのうち、戦闘態勢でPlayerが見えていない間の立ち位置（役と行き先）の実装
//! @detail 役と行き先はEnemyTactics::Decideが自分の記憶・位置・聞いた仲間の宣言から決め、決めた物を声（行き先の宣言）で知らせる。
//! 決め直しはEnemyごとに時刻をずらし、一度決めたら決めた秒数は続ける（揺れ止め）。
//! 見失った後（追跡）に仲間と分けて探す所も、ここで選ぶ。

#include "EnemyController.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "EnemyControllerDetail.h"
#include "../EnemyVision/EnemyVision.h"
#include "../../Manager/CalloutManager/CalloutManager.h"
#include "../../Manager/NavigationManager/NavigationManager.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/Gizmos/Gizmos.h"

namespace Game {
	namespace Component {
		using namespace EnemyDetail;
		using Engine::AI::NodeStatus;

		namespace {
			//! 出口・回り込む点に着いたとみなす距離。
			constexpr float TacticArriveDistance = 20.0f;
			//! 仲間の宣言した行き先と、これより近い所は同じ受け持ちとみなす（EnemyTactics::Settings::ClaimRadiusと同じ）。
			constexpr float ClaimRadius = 80.0f;
			//! 決め直しの始まりをEnemyごとにずらす数列（黄金比）。
			constexpr float DecidePhaseStep = 0.618034f;
			//! ギズモ：役「追う」の色。
			constexpr ImU32 ChaseColor = IM_COL32(255, 90, 90, 200);
			//! ギズモ：役「出口を押さえる」の色。
			constexpr ImU32 HoldExitColor = IM_COL32(255, 120, 220, 230);
			//! ギズモ：役「回り込む」の色。
			constexpr ImU32 FlankColor = IM_COL32(110, 200, 255, 230);
			//! ギズモ：役「探す」の色。
			constexpr ImU32 SearchColor = IM_COL32(170, 140, 255, 230);
			//! ギズモ：行き先の文字の高さ。
			constexpr float RoleTextHeight = 40.0f;

			//----------------------------------------------------------------------------
			//! 今の時刻を返す。
			//! @return CalloutManagerの時計（ゲームの時間）の今の時刻
			//----------------------------------------------------------------------------
			float Now() noexcept
			{
				return Game::Manager::CalloutManager::Instance().GetNow();
			}
		}

		//----------------------------------------------------------------------------
		//! 立ち位置と物陰の決めた物を消し、立つ。
		//! @detail 最初の決め直しまでの時間を、Enemyごとにずらして掛け直す。
		//----------------------------------------------------------------------------
		void EnemyController::ClearTactics() noexcept
		{
			m_cover = CoverFight{};
			SetCrouched(false);
			m_intent = EnemyTactics::CurrentIntent{};
			m_decision = EnemyTactics::Decision{};
			m_tacticArrived = false;
			m_hasFlanked = false;
			m_intentRepeatTimer = 0.0f;
			// 最初の決め直しまでの時間を、Enemyごとにずらす（同じ瞬間に戦闘態勢になった仲間が、同じ瞬間に決めない）。
			const float phase = static_cast<float>(m_calloutId) * DecidePhaseStep;
			m_decideTimer = (phase - std::floor(phase)) * m_tactics.DecideInterval;
		}

		//----------------------------------------------------------------------------
		//! 聞いた仲間の宣言を、番号ごとに最新の1つだけ覚える（聞いた時刻も覚える）。
		//----------------------------------------------------------------------------
		void EnemyController::StoreAllyIntent(const EnemyTactics::AllyIntent& intent) noexcept
		{
			const float now = Now();
			for (HeardIntent& heard : m_heardIntents) {
				if (heard.Intent.SpeakerId == intent.SpeakerId) {
					heard.Intent = intent;
					heard.HeardTime = now;
					return;
				}
			}
			m_heardIntents.push_back({ intent, now });
		}

		//----------------------------------------------------------------------------
		//! 今の宣言を、声にして知らせる。
		//! @detail 宣言していなければ何もしない。役・行き先・決めた時刻・入る向きと、知っている位置を一緒に送る。
		//----------------------------------------------------------------------------
		void EnemyController::EmitIntent() noexcept
		{
			using Game::Manager::CalloutManager;
			if (!m_intent.HasValue) {
				return;
			}
			CalloutManager::Callout callout;
			callout.Type = CalloutManager::Kind::Intent;
			callout.SpeakerId = m_calloutId;
			callout.SpeakerPosition = m_transform->GetPosition();
			callout.Radius = m_tactics.AlertRadius;
			callout.Subject = m_memory.Center;
			callout.ObservedTime = m_memory.ObservedTime;
			callout.Destination = m_intent.Destination;
			callout.Role = static_cast<std::uint8_t>(m_intent.IntentRole);
			callout.DecidedTime = m_intent.DecidedTime;
			callout.EntryDirection = m_decision.EntryDirection;
			CalloutManager::Instance().Emit(callout, m_tactics.CalloutDelay);
		}

		//----------------------------------------------------------------------------
		//! 先に決めた仲間が、同じ出口・同じ向きを受け持っていて、自分が譲るべきかを返す。
		//! @detail 出口を押さえる・探す役は同じ行き先、回り込む役は近い入る向き（追う・回り込む仲間の物）で比べる。
		//----------------------------------------------------------------------------
		bool EnemyController::IsYieldingIntent() const noexcept
		{
			// 自分より先に決めた仲間が、同じ出口を押さえる・同じ向きから入ると宣言していれば譲る。
			if (!m_intent.HasValue) {
				return false;
			}
			const float cosine = std::cos(m_tactics.FlankMinAngleDegrees * Engine::PI / 180.0f);
			for (const HeardIntent& heard : m_heardIntents) {
				const EnemyTactics::AllyIntent& ally = heard.Intent;
				const bool hasPriority = ally.DecidedTime < m_intent.DecidedTime ||
					(ally.DecidedTime == m_intent.DecidedTime && ally.SpeakerId < m_calloutId);
				if (!hasPriority) {
					continue;
				}
				if ((m_intent.IntentRole == EnemyTactics::Role::HoldExit || m_intent.IntentRole == EnemyTactics::Role::Search) &&
					ally.IntentRole == m_intent.IntentRole &&
					HorizontalDistance(ally.Destination, m_intent.Destination) <= ClaimRadius) {
					return true;
				}
				if (m_intent.IntentRole == EnemyTactics::Role::Flank &&
					(ally.IntentRole == EnemyTactics::Role::Chase || ally.IntentRole == EnemyTactics::Role::Flank) &&
					ally.EntryDirection.Dot(m_decision.EntryDirection) > cosine) {
					return true;
				}
			}
			return false;
		}

		//----------------------------------------------------------------------------
		//! 決めた役と行き先を自分の宣言にし、声で知らせる。
		//! @detail 経路を引き直し、次に念押しするまでの秒数を掛け直す。
		//----------------------------------------------------------------------------
		void EnemyController::AdoptDecision(const EnemyTactics::Decision& decision, float now) noexcept
		{
			const bool wasChasing = !m_intent.HasValue || m_intent.IntentRole == EnemyTactics::Role::Chase;
			m_intent = { true, decision.DecidedRole, decision.Destination, now };
			m_decision = decision;
			m_tacticArrived = false;
			m_mover.ResetProgress();
			m_mover.ClearPath();
			// 出口・回り込みから追うへ戻る時は、推定の中心へ向かい直す（前に着いた事にしない）。
			if (decision.DecidedRole == EnemyTactics::Role::Chase && !wasChasing &&
				HorizontalDistance(m_transform->GetPosition(), m_memory.Center) > LostPositionArriveDistance) {
				m_hasArrived = false;
				m_isLooking = false;
			}
			EmitIntent();
			m_intentRepeatTimer = m_tactics.IntentRepeatSeconds;
		}

		//----------------------------------------------------------------------------
		//! 役と行き先を決め直す。
		//! @detail 自分の目で見てすぐは、まっすぐ追う。それ以外はEnemyTactics::Decideで決める。
		//! 同じ役・ほぼ同じ所なら、決めた時刻は変えずに行き先だけ合わせる。
		//----------------------------------------------------------------------------
		void EnemyController::DecideTactics(float now, bool isForced) noexcept
		{
			EnemyTactics::Decision decision;
			decision.DecidedRole = EnemyTactics::Role::Chase;
			decision.Destination = m_memory.Center;
			decision.FacePoint = m_memory.Center;
			Engine::Vector3 toCenter = m_memory.Center - m_transform->GetPosition();
			toCenter.y = 0.0f;
			const float toCenterLength = toCenter.Length();
			decision.EntryDirection = toCenterLength > 1.0e-4f ? toCenter / toCenterLength : Engine::Vector3::Zero;
			const float age = m_memory.GetAge(now);
			// 自分の目で見てすぐは、まっすぐ追う（最後に見た所へ走る）。
			const bool isFreshSight = m_memory.Origin == EnemyMemory::Source::Sight && age < m_tactics.FreshSightSeconds;
			if (!isFreshSight) {
				EnemyTactics::Input input;
				input.SelfId = m_calloutId;
				input.SelfPosition = m_transform->GetPosition();
				input.TargetCenter = m_memory.Center;
				input.TargetRadius = GetUncertaintyRadius();
				input.TargetAge = age;
				input.Now = now;
				input.Current = m_intent;
				for (const HeardIntent& heard : m_heardIntents) {
					if (heard.Intent.SpeakerId != m_calloutId) {
						input.Allies.push_back(heard.Intent);
					}
				}
				// 聞いた順に左右されないよう、番号順に並べる。
				std::sort(input.Allies.begin(), input.Allies.end(), [](const EnemyTactics::AllyIntent& a, const EnemyTactics::AllyIntent& b) {
					return a.SpeakerId < b.SpeakerId;
				});
				EnemyTactics::Settings settings;
				settings.UseHoldExit = m_tactics.UseHoldExit;
				settings.UseFlank = m_tactics.UseFlank;
				settings.SelfSpeed = m_chaseSpeed;
				settings.AssumedTargetSpeed = m_tactics.AssumedTargetSpeed;
				settings.ExitMarginSeconds = m_tactics.ExitMarginSeconds;
				settings.HoldMaxAge = m_tactics.HoldMaxSeconds;
				settings.FlankMinAngleCos = std::cos(m_tactics.FlankMinAngleDegrees * Engine::PI / 180.0f);
				settings.FlankMaxAge = m_tactics.FlankMaxAge;
				settings.FlankRadius = m_tactics.FlankRadius;
				settings.ClaimRadius = ClaimRadius;
				const auto& navigation = Game::Manager::NavigationManager::Instance();
				decision = EnemyTactics::Decide(input, settings,
					navigation.HasMesh() ? &navigation.GetMesh() : nullptr, &navigation.GetRegions());
			}
			// この推定に対して、もう回り込み終えたか（推定が大きく動いたら、また回り込んでよい）。
			if (m_hasFlanked && HorizontalDistance(m_memory.Center, m_flankedCenter) > m_tactics.RedecideJumpDistance) {
				m_hasFlanked = false;
			}
			// 回り込む点にもう着いている・回り込み終えているなら、そこから推定の中心へ入る（追う。入る向きはそのまま）。
			// 回り込み終えた後も「回り込む」を採り直すと、中心へ入りかけては点へ引き戻される（点は、推定の半径と一緒に外へ動く）。
			if (decision.DecidedRole == EnemyTactics::Role::Flank &&
				(m_hasFlanked || HorizontalDistance(m_transform->GetPosition(), decision.Destination) <= ClaimRadius)) {
				if (!m_hasFlanked) {
					m_hasFlanked = true;
					m_flankedCenter = m_memory.Center;
					m_flankedEntry = decision.EntryDirection;
				}
				const Engine::Vector3 entry = m_flankedEntry;
				decision = EnemyTactics::Decision{};
				decision.DecidedRole = EnemyTactics::Role::Chase;
				decision.Destination = m_memory.Center;
				decision.FacePoint = m_memory.Center;
				decision.EntryDirection = entry;
			}
			m_decisionCenter = m_memory.Center;

			const bool isSame = m_intent.HasValue && decision.DecidedRole == m_intent.IntentRole &&
				HorizontalDistance(decision.Destination, m_intent.Destination) <= ClaimRadius;
			if (isSame) {
				// 同じ役・ほぼ同じ所：決めた時刻はそのまま（後から来た仲間に譲らない）、行き先だけ合わせる。
				m_intent.Destination = decision.Destination;
				m_decision = decision;
				return;
			}
			// 一度決めた役（出口・回り込み）は続ける。ただし推定が大きく動いた・先に決めた仲間に譲る時は、すぐ替える。
			// 「追う」はいつもの動きなので縛らない（仲間の宣言を聞いたら、すぐ回り込みへ替えてよい）。
			const bool isCommitted = m_intent.HasValue && m_intent.IntentRole != EnemyTactics::Role::Chase &&
				now - m_intent.DecidedTime < m_tactics.CommitSeconds;
			if (isCommitted && !isForced && !IsYieldingIntent()) {
				return;
			}
			AdoptDecision(decision, now);
		}

		//----------------------------------------------------------------------------
		//! 聞いた宣言を忘れ、宣言を念押しする（戦闘態勢・追跡の間、毎フレーム）。
		//----------------------------------------------------------------------------
		void EnemyController::UpdateIntentUpkeep(float deltaTime) noexcept
		{
			const float now = Now();
			// 古い宣言は忘れる（眠った・戦いをやめた仲間の受け持ちを、いつまでも避けない）。
			m_heardIntents.erase(std::remove_if(m_heardIntents.begin(), m_heardIntents.end(), [&](const HeardIntent& heard) {
				return now - heard.HeardTime > m_tactics.IntentForgetSeconds;
			}), m_heardIntents.end());
			// 宣言の念押し。
			if (m_intent.HasValue) {
				m_intentRepeatTimer -= deltaTime;
				if (m_intentRepeatTimer <= 0.0f) {
					EmitIntent();
					m_intentRepeatTimer = m_tactics.IntentRepeatSeconds;
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 見えていない間に役と行き先を決め直し、宣言する。
		//! @detail 見えている間は「追う」と宣言する。見えていない間は、決めた間隔ごとか、推定が大きく動いた時に決め直す。
		//----------------------------------------------------------------------------
		void EnemyController::UpdateTactics(float deltaTime) noexcept
		{
			const float now = Now();

			if (m_vision->CanSeeTarget()) {
				// 見えている間は、まっすぐ「追う」と宣言する（回り込む仲間が、自分と違う向きを選べるように）。
				// 見えたら、次に見失った時は、また回り込んでよい。
				m_hasFlanked = false;
				EnemyTactics::Decision decision;
				decision.DecidedRole = EnemyTactics::Role::Chase;
				decision.Destination = m_memory.Center;
				decision.FacePoint = m_memory.Center;
				Engine::Vector3 toCenter = m_memory.Center - m_transform->GetPosition();
				toCenter.y = 0.0f;
				const float length = toCenter.Length();
				decision.EntryDirection = length > 1.0e-4f ? toCenter / length : m_decision.EntryDirection;
				if (!m_intent.HasValue || m_intent.IntentRole != EnemyTactics::Role::Chase) {
					AdoptDecision(decision, now);
				}
				else {
					m_intent.Destination = decision.Destination;
					m_decision = decision;
				}
				m_decisionCenter = m_memory.Center;
			}
			else {
				m_decideTimer -= deltaTime;
				const bool hasJumped = m_intent.HasValue &&
					HorizontalDistance(m_memory.Center, m_decisionCenter) > m_tactics.RedecideJumpDistance;
				if (m_decideTimer <= 0.0f || hasJumped) {
					DecideTactics(now, hasJumped);
					m_decideTimer = m_tactics.DecideInterval;
				}
			}
			UpdateIntentUpkeep(deltaTime);
		}

		//----------------------------------------------------------------------------
		//! 見失った後に、仲間と分けて探すかを返す（ビヘイビアツリーの条件）。
		//----------------------------------------------------------------------------
		bool EnemyController::IsSplitSearchEnabled() const
		{
			// 選べる地点が無かった後は、決め直す間隔だけ周りを見て回ってから、もう一度選ぶ。
			return m_tactics.UseSplitSearch && m_decideTimer <= 0.0f;
		}

		//----------------------------------------------------------------------------
		//! 見失った後、仲間と分けて探す地点を選び、歩いて行って見回す。
		//! @detail 選んだ地点は役「探す」として宣言する。最後に知った所・もう見た所・譲った地点は選ばない。
		//----------------------------------------------------------------------------
		NodeStatus EnemyController::ActSplitSearch(float deltaTime)
		{
			// 着いた所で見回している間は、見回しを続ける。
			if (m_isLooking) {
				m_lookTimer += deltaTime;
				UpdateLookSweep();
				if (m_lookTimer >= m_searchLookSeconds) {
					m_isLooking = false;
				}
				return NodeStatus::Running;
			}
			const bool hasTarget = m_intent.HasValue && m_intent.IntentRole == EnemyTactics::Role::Search;
			// 先に決めた仲間が同じ地点を探すと宣言していれば譲って、選び直す。
			if (!hasTarget || IsYieldingIntent()) {
				EnemyTactics::SearchInput input;
				input.SelfId = m_calloutId;
				input.SelfPosition = m_transform->GetPosition();
				input.TargetCenter = m_memory.Center;
				input.TargetRadius = GetUncertaintyRadius();
				input.Now = Now();
				input.Current = hasTarget ? m_intent : EnemyTactics::CurrentIntent{};
				for (const HeardIntent& heard : m_heardIntents) {
					if (heard.Intent.SpeakerId != m_calloutId) {
						input.Allies.push_back(heard.Intent);
					}
				}
				std::sort(input.Allies.begin(), input.Allies.end(), [](const EnemyTactics::AllyIntent& a, const EnemyTactics::AllyIntent& b) {
					return a.SpeakerId < b.SpeakerId;
				});
				input.Visited = m_searchedPoints;
				// 最後に知った所は、着いた時に見回し済み。
				input.Visited.push_back(m_memory.Center);
				if (hasTarget) {
					// 譲る地点は、もう選ばない。
					input.Visited.push_back(m_intent.Destination);
				}
				EnemyTactics::Settings settings;
				settings.ClaimRadius = ClaimRadius;
				settings.SearchMinRadius = m_tactics.SearchMinRadius;
				const auto& navigation = Game::Manager::NavigationManager::Instance();
				Engine::Vector3 point;
				if (!EnemyTactics::ChooseSearchPoint(input, settings,
					navigation.HasMesh() ? &navigation.GetMesh() : nullptr, &navigation.GetRegions(), point)) {
					m_intent = EnemyTactics::CurrentIntent{};
					m_decideTimer = m_tactics.DecideInterval;
					return NodeStatus::Failure;
				}
				EnemyTactics::Decision decision;
				decision.DecidedRole = EnemyTactics::Role::Search;
				decision.Destination = point;
				decision.FacePoint = point;
				AdoptDecision(decision, Now());
			}
			// 探す地点まで歩き、着く（阻まれる）と、もう見た所に足して見回す。
			const MoveResult result = m_mover.MoveTowards(
				m_intent.Destination, m_patrolSpeed, WaypointArriveDistance, true, true, false, deltaTime);
			if (result != MoveResult::Moving) {
				m_searchedPoints.push_back(m_intent.Destination);
				m_intent = EnemyTactics::CurrentIntent{};
				StartLook();
			}
			return NodeStatus::Running;
		}

		//----------------------------------------------------------------------------
		//! 出口を押さえる役かを返す（ビヘイビアツリーの条件）。
		//----------------------------------------------------------------------------
		bool EnemyController::IsHoldingExitRole() const
		{
			return m_intent.HasValue && m_intent.IntentRole == EnemyTactics::Role::HoldExit;
		}

		//----------------------------------------------------------------------------
		//! 回り込む役かを返す（ビヘイビアツリーの条件）。
		//----------------------------------------------------------------------------
		bool EnemyController::IsFlankingRole() const
		{
			return m_intent.HasValue && m_intent.IntentRole == EnemyTactics::Role::Flank;
		}

		//----------------------------------------------------------------------------
		//! 出口へ走り、着いたら部屋の方を向いて構えて待つ。
		//! @detail 行けない出口なら、役をやめて次に決め直すまで待つ。
		//----------------------------------------------------------------------------
		NodeStatus EnemyController::ActHoldExit(float deltaTime)
		{
			const Engine::Vector3 position = m_transform->GetPosition();
			if (!m_tacticArrived) {
				const MoveResult result = m_mover.MoveTowards(
					m_decision.Destination, m_chaseSpeed, TacticArriveDistance, false, true, true, deltaTime);
				if (result == MoveResult::Moving) {
					return NodeStatus::Running;
				}
				if (result == MoveResult::Blocked) {
					// 行けない出口だった。この役をやめて追う（次に決め直すまで待つ）。
					m_intent = EnemyTactics::CurrentIntent{};
					m_decideTimer = m_tactics.DecideInterval;
					return NodeStatus::Failure;
				}
				m_tacticArrived = true;
			}
			// 着いた：部屋の中を向いて構えて待つ（撃つのは見えた時。見えたら「見えている」の枝へ移る）。
			m_mover.SetMoveTarget(m_decision.FacePoint);
			m_mover.TurnTowards(m_decision.FacePoint - position, deltaTime);
			m_isAiming = m_holdDistance > m_chaseStopDistance;
			return NodeStatus::Running;
		}

		//----------------------------------------------------------------------------
		//! 回り込む点へ走り、着いたら役を「追う」に替える。
		//! @detail 着いた時の推定の中心と入る向きを覚え、推定が大きく動くまで同じ推定に対して回り込みへ戻らない。
		//----------------------------------------------------------------------------
		NodeStatus EnemyController::ActFlank(float deltaTime)
		{
			const MoveResult result = m_mover.MoveTowards(
				m_decision.Destination, m_chaseSpeed, TacticArriveDistance, false, true, true, deltaTime);
			if (result == MoveResult::Moving) {
				return NodeStatus::Running;
			}
			// 回り込む点に着いた（阻まれた）。ここから推定の中心へ入る：役を「追う」にして、次の枝（最後に知った所へ）へ。
			EnemyTactics::Decision chase;
			chase.DecidedRole = EnemyTactics::Role::Chase;
			chase.Destination = m_memory.Center;
			chase.FacePoint = m_memory.Center;
			chase.EntryDirection = m_decision.EntryDirection;
			m_hasFlanked = true;
			m_flankedCenter = m_memory.Center;
			m_flankedEntry = m_decision.EntryDirection;
			m_hasArrived = false;
			AdoptDecision(chase, Now());
			m_hasArrived = HorizontalDistance(m_transform->GetPosition(), m_memory.Center) <= LostPositionArriveDistance;
			return NodeStatus::Failure;
		}

		//----------------------------------------------------------------------------
		//! 出口に着いて、部屋の方を向いて構えて待っているかを返す。
		//----------------------------------------------------------------------------
		bool EnemyController::IsTacticHolding() const noexcept
		{
			return m_state == State::Combat && IsHoldingExitRole() && m_tacticArrived;
		}

		//----------------------------------------------------------------------------
		//! 役の名前と、決めてからの秒数を返す（インスペクター用）。
		//----------------------------------------------------------------------------
		std::string EnemyController::GetTacticText() const
		{
			if ((m_state != State::Combat && m_state != State::Pursuit) || !m_intent.HasValue) {
				return {};
			}
			char text[96];
			std::snprintf(text, sizeof(text), "%s（決めて %.1f 秒）",
				EnemyTactics::GetRoleName(m_intent.IntentRole), Now() - m_intent.DecidedTime);
			return text;
		}

		//----------------------------------------------------------------------------
		//! 宣言している役と行き先を、ギズモとして描く。
		//! @detail 戦闘態勢・追跡で宣言している間だけ、自分から行き先へ役の色で線を引き、役の名前を出す。
		//! 出口を押さえる役は、行き先から向く所へも線を引く。
		//----------------------------------------------------------------------------
		void EnemyController::DrawTacticsGizmos() const
		{
			if ((m_state != State::Combat && m_state != State::Pursuit) || !m_intent.HasValue || !m_transform) {
				return;
			}
			const ImU32 color = m_intent.IntentRole == EnemyTactics::Role::HoldExit ? HoldExitColor
				: m_intent.IntentRole == EnemyTactics::Role::Flank ? FlankColor
				: m_intent.IntentRole == EnemyTactics::Role::Search ? SearchColor
				: ChaseColor;
			const Engine::Vector3 lift(0.0f, 4.0f, 0.0f);
			Engine::Editor::Gizmos::Line(m_transform->GetPosition() + lift, m_intent.Destination + lift, color);
			Engine::Editor::Gizmos::Marker(m_intent.Destination + lift, color, 7.0f);
			Engine::Editor::Gizmos::Text(m_intent.Destination + Engine::Vector3(0.0f, RoleTextHeight, 0.0f),
				EnemyTactics::GetRoleName(m_intent.IntentRole), color);
			if (m_intent.IntentRole == EnemyTactics::Role::HoldExit) {
				Engine::Editor::Gizmos::Line(m_intent.Destination + lift, m_decision.FacePoint + lift, color);
			}
		}
	} // namespace Component
} // namespace Game
