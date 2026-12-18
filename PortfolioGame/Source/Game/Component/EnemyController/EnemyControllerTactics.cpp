//! @file EnemyControllerTactics.cpp
//! @brief EnemyControllerのうち、戦闘態勢でPlayerが見えていない間の立ち位置（役と行き先）の実装
//! @detail 役と行き先はEnemyTactics::Decideが自分の記憶・位置・聞いた仲間の宣言から決め、決めた物を声（行き先の宣言）で知らせる。
//! 決め直しはEnemyごとに時刻をずらし、一度決めたら決めた秒数は続ける（揺れ止め）。
//! 見失った後（追跡）に仲間と分けて探す所も、ここで選ぶ。
//! 全員が見失った後に、最後に知った所を確かめる1人と見張り役を、声で知らせた名乗り（道のり）だけで決めるのも、ここ。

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
			//! ギズモ：役「見張る」の色。
			constexpr ImU32 WatchColor = IM_COL32(255, 220, 90, 230);
			//! 名乗ってから様子を見る秒数の、声が届くまでの秒数に足す余裕（仲間の名乗りが届いてから決める）。
			constexpr float ClaimWaitMargin = 0.2f;
			//! 追跡で確かめる役を引き継いだ時に、視認係数を追跡に移る値のこれだけ下まで引き上げる（確かめる時間を持たせる）。
			constexpr float HandoverVisibilityMargin = 1.0f;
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
		//! @detail 宣言も名乗りもしていなければ何もしない。役・行き先・決めた時刻・入る向きと、知っている位置・名乗りの道のりを一緒に送る。
		//! 見失った後に名乗っていて、役をまだ宣言していない時は、役「追う」・行き先は知っている位置として送る（名乗りを仲間に届け続ける）。
		//----------------------------------------------------------------------------
		void EnemyController::EmitIntent() noexcept
		{
			using Game::Manager::CalloutManager;
			const bool isClaimed = m_lost.Role != LostRole::None;
			if (!m_intent.HasValue && !isClaimed) {
				return;
			}
			CalloutManager::Callout callout;
			callout.Type = CalloutManager::Kind::Intent;
			callout.SpeakerId = m_calloutId;
			callout.SpeakerPosition = m_transform->GetPosition();
			callout.Radius = m_tactics.AlertRadius;
			callout.Subject = m_memory.Center;
			callout.ObservedTime = m_memory.ObservedTime;
			if (m_intent.HasValue) {
				callout.Destination = m_intent.Destination;
				callout.Role = static_cast<std::uint8_t>(m_intent.IntentRole);
				callout.DecidedTime = m_intent.DecidedTime;
				callout.EntryDirection = m_decision.EntryDirection;
			}
			else {
				callout.Destination = m_memory.Center;
				callout.Role = static_cast<std::uint8_t>(EnemyTactics::Role::Chase);
				callout.DecidedTime = m_lost.ClaimTime;
			}
			callout.ClaimDistance = isClaimed ? m_lost.ClaimDistance : -1.0f;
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
			if (decision.DecidedRole == EnemyTactics::Role::Watch) {
				m_lost.IsSpotArrived = false;
			}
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
		//! @detail 自分の目で見てすぐ（1人だけが確かめる設定では、見失った扱いになるまで）は、まっすぐ追う。
		//! それ以外はEnemyTactics::Decideで決める。
		//! 見失った後は、確かめる役ならまっすぐ追う（最後に知った所へ）。見張り役なら回り込みを使わずに決め、
		//! 出口を押さえる役にならなければ「見張る」にする。名乗って様子を見ている間は決め直さない。
		//! 同じ役・ほぼ同じ所なら、決めた時刻は変えずに行き先だけ合わせる。
		//----------------------------------------------------------------------------
		void EnemyController::DecideTactics(float now, bool isForced) noexcept
		{
			const LostRole lostRole = m_lost.Role;
			if (lostRole == LostRole::Pending) {
				return;
			}
			EnemyTactics::Decision decision;
			decision.DecidedRole = EnemyTactics::Role::Chase;
			decision.Destination = m_memory.Center;
			decision.FacePoint = m_memory.Center;
			Engine::Vector3 toCenter = m_memory.Center - m_transform->GetPosition();
			toCenter.y = 0.0f;
			const float toCenterLength = toCenter.Length();
			decision.EntryDirection = toCenterLength > 1.0e-4f ? toCenter / toCenterLength : Engine::Vector3::Zero;
			const float age = m_memory.GetAge(now);
			// 自分の目で見てすぐは、まっすぐ追う（最後に見た所へ走る）。1人だけが確かめる設定では、見失った扱いになるまで延ばす
			// （自分の目がいちばん新しいなら、仲間の居場所の叫びは届いていない＝仲間にも見えていない見込みなので、
			// 出口・回り込みへ向かいかけてから確かめる役へ替わる、を避ける）。
			const float freshSightSeconds = m_tactics.UseSingleInvestigator
				? (std::max)(m_tactics.FreshSightSeconds, m_tactics.LostConfirmSeconds) : m_tactics.FreshSightSeconds;
			const bool isFreshSight = m_memory.Origin == EnemyMemory::Source::Sight && age < freshSightSeconds;
			// 確かめる役は、最後に知った所へまっすぐ向かう。見張り役は、自分の目で見てすぐでも決める。
			if (lostRole == LostRole::Watcher || (lostRole != LostRole::Investigator && !isFreshSight)) {
				EnemyTactics::Input input;
				input.SelfId = m_calloutId;
				input.SelfPosition = m_transform->GetPosition();
				input.TargetCenter = m_memory.Center;
				input.TargetRadius = GetUncertaintyRadius();
				input.TargetAge = age;
				input.Now = now;
				input.Current = m_intent;
				// 聞いた順に左右されないよう、番号順に並べる。
				input.Allies = GetHeardAllies();
				EnemyTactics::Settings settings;
				settings.UseHoldExit = m_tactics.UseHoldExit;
				// 回り込むのは、仲間がまだ見ている（見失った扱いでない）間だけ。
				settings.UseFlank = m_tactics.UseFlank && lostRole != LostRole::Watcher;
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
				// 見張り役は、先に着ける出口が無ければ、物陰（無ければその場）で見張る。
				if (lostRole == LostRole::Watcher && decision.DecidedRole != EnemyTactics::Role::HoldExit) {
					decision = MakeWatchDecision(now);
				}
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
			// 宣言の念押し（見失った後に名乗っている間は、役を宣言していなくても名乗りを届け続ける）。
			if (m_intent.HasValue || m_lost.Role != LostRole::None) {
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
		//! 聞いた仲間の宣言を、自分の物を除いて番号順に並べて返す。
		//! @detail 聞いた順に左右されないよう、番号順に並べる。
		//----------------------------------------------------------------------------
		std::vector<EnemyTactics::AllyIntent> EnemyController::GetHeardAllies() const
		{
			std::vector<EnemyTactics::AllyIntent> allies;
			for (const HeardIntent& heard : m_heardIntents) {
				if (heard.Intent.SpeakerId != m_calloutId) {
					allies.push_back(heard.Intent);
				}
			}
			std::sort(allies.begin(), allies.end(), [](const EnemyTactics::AllyIntent& a, const EnemyTactics::AllyIntent& b) {
				return a.SpeakerId < b.SpeakerId;
			});
			return allies;
		}

		//----------------------------------------------------------------------------
		//! 全員が見失った扱いか（見失った後の受け持ちを決める時か）を返す。
		//! @detail 戦闘態勢では、自分に見えておらず、知ってから決めた秒数が過ぎた時（仲間が見ている間は、居場所の叫びで
		//! 新しい位置が届き続けるので、ここまで古くならない）。追跡はいつも見失った扱い。
		//----------------------------------------------------------------------------
		bool EnemyController::IsLostConfirmed(float now) const noexcept
		{
			if (!m_tactics.UseSingleInvestigator || !m_memory.HasValue || !m_vision || m_vision->CanSeeTarget()) {
				return false;
			}
			if (m_state == State::Pursuit) {
				return true;
			}
			return m_state == State::Combat && m_memory.GetAge(now) >= m_tactics.LostConfirmSeconds;
		}

		//----------------------------------------------------------------------------
		//! 最後に知った位置までの道のりを名乗り、様子を見始める。
		//! @detail 道のりはナビゲーションメッシュの経路の長さ（引けなければ水平の距離）で、名乗った時に固定する
		//! （歩いて縮むたびに名乗り直すと、譲り合いが揺れる）。見張る所も選び直す。名乗りはすぐ声で知らせる。
		//! 回り込む役だったら、それをやめる（回り込むのは仲間がまだ見ている間だけ）。
		//----------------------------------------------------------------------------
		void EnemyController::ClaimLostDuty(float now) noexcept
		{
			const Engine::Vector3 position = m_transform->GetPosition();
			float distance = HorizontalDistance(position, m_memory.Center);
			const auto& navigation = Game::Manager::NavigationManager::Instance();
			std::vector<Engine::Vector3> path;
			if (navigation.HasMesh() && navigation.GetMesh().FindPath(position, m_memory.Center, path) && !path.empty()) {
				float length = 0.0f;
				Engine::Vector3 from = position;
				for (const Engine::Vector3& point : path) {
					length += HorizontalDistance(from, point);
					from = point;
				}
				distance = length;
			}
			// 回り込むのは仲間がまだ見ている間だけ。見失った扱いになったら回り込む点へ走るのをやめ、ほかと同じに様子を見る
			// （戦闘態勢の木では「回り込む」の枝が「見張る」より上にあるので、役を残すと様子見の間も走り続ける）。
			if (m_intent.HasValue && m_intent.IntentRole == EnemyTactics::Role::Flank) {
				m_intent = EnemyTactics::CurrentIntent{};
				m_decision = EnemyTactics::Decision{};
				m_mover.ResetProgress();
				m_mover.ClearPath();
			}
			// 推定が大きく動いて名乗り直した時も、仲間の名乗りが届くまで様子を見る（見張る所も選び直す）。
			m_lost = LostDuty{};
			m_lost.Role = LostRole::Pending;
			m_lost.ClaimDistance = distance;
			m_lost.ClaimCenter = m_memory.Center;
			m_lost.ClaimTime = now;
			EmitIntent();
			m_intentRepeatTimer = m_tactics.IntentRepeatSeconds;
		}

		//----------------------------------------------------------------------------
		//! 見失った後の受け持ち（名乗り・確かめる役・見張り役）を決め直す（戦闘態勢・追跡の間、毎フレーム）。
		//! @detail 見失った扱いになった時（と推定が大きく動いた時）に名乗り、仲間の名乗りが届くまで様子を見てから、
		//! 聞いた名乗りと比べて受け持ちを決める（EnemyTactics::IsNearestClaimant）。その後も毎フレーム比べ直すので、
		//! 後から小さい名乗りが届けば見張り役へ、確かめる役の宣言が忘れられれば（眠った・声の届かない所へ行った）確かめる役へ替わる。
		//! 見失った扱いでなくなれば（見えた・新しい位置を知った）、受け持ちを消す。
		//----------------------------------------------------------------------------
		void EnemyController::UpdateLostDuty(float now) noexcept
		{
			if (!IsLostConfirmed(now)) {
				if (m_lost.Role != LostRole::None) {
					ClearLostDuty();
				}
				return;
			}
			if (m_lost.Role == LostRole::None ||
				HorizontalDistance(m_memory.Center, m_lost.ClaimCenter) > m_tactics.RedecideJumpDistance) {
				ClaimLostDuty(now);
			}
			const std::vector<EnemyTactics::AllyIntent> allies = GetHeardAllies();
			// 仲間の宣言を聞いていなければ（仲間のいない1人の時）、待たずに決める。
			if (m_lost.Role == LostRole::Pending && !allies.empty() &&
				now - m_lost.ClaimTime < m_tactics.CalloutDelay + ClaimWaitMargin) {
				return;
			}
			const LostRole next = EnemyTactics::IsNearestClaimant(m_calloutId, m_lost.ClaimDistance, m_memory.Center,
				allies, m_tactics.ClaimSameSpotRadius) ? LostRole::Investigator : LostRole::Watcher;
			if (next != m_lost.Role) {
				ChangeLostRole(next, now);
			}
		}

		//----------------------------------------------------------------------------
		//! 同じ所を知る仲間に、自分より小さく名乗った者（確かめる役）がいるかを返す。
		//! @detail 聞いた宣言だけで比べる（仲間の記憶や状態は読まない）。宣言が忘れられれば、いない事になる。
		//----------------------------------------------------------------------------
		bool EnemyController::HasNearerClaimant() const
		{
			if (m_lost.Role == LostRole::None) {
				return false;
			}
			return !EnemyTactics::IsNearestClaimant(m_calloutId, m_lost.ClaimDistance, m_memory.Center,
				GetHeardAllies(), m_tactics.ClaimSameSpotRadius);
		}

		//----------------------------------------------------------------------------
		//! 確かめる役・見張り役を替える。
		//! @detail 見張り役になる時は、確かめに向かう・探す事をやめ、撃ち合っていた物陰があれば、そこを見張る所として引き継ぐ。
		//! 確かめる役になる時は見張りをやめ、見張り役から替わった（引き継いだ）時は、最後に知った所へ向かい直す
		//! （追跡なら、視認係数を追跡に移る値のすぐ下まで引き上げる）。
		//! どちらも、すぐ役と行き先を決め直す（撃ち合っている確かめる役は、物陰を出るまで決め直さない）。
		//----------------------------------------------------------------------------
		void EnemyController::ChangeLostRole(LostRole next, float now) noexcept
		{
			const LostRole previous = m_lost.Role;
			m_lost.Role = next;
			if (next == LostRole::Watcher) {
				if (m_cover.IsActive) {
					m_lost.HasSpot = true;
					m_lost.IsCoverSpot = true;
					m_lost.IsLowCover = m_cover.Choice.CoverKind == Engine::Navigation::NavMeshCoverPoints::Kind::Low;
					m_lost.Spot = m_cover.Choice.Position;
					LeaveCover();
				}
				if (m_intent.HasValue && m_intent.IntentRole == EnemyTactics::Role::Search) {
					m_intent = EnemyTactics::CurrentIntent{};
				}
				m_isLooking = false;
				m_searchPoints.clear();
				m_mover.ResetProgress();
				m_mover.ClearPath();
			}
			else {
				const bool wasWatching = m_intent.HasValue &&
					(m_intent.IntentRole == EnemyTactics::Role::Watch || m_intent.IntentRole == EnemyTactics::Role::HoldExit);
				if (previous == LostRole::Watcher || wasWatching) {
					m_hasArrived = false;
					m_isLooking = false;
					m_searchPoints.clear();
				}
				// 見張り役から引き継いだ時、追跡なら視認係数を追跡の上限近くまで引き上げる（追跡のまま、確かめる時間を持たせる）。
				if (previous == LostRole::Watcher && m_state == State::Pursuit && m_vision) {
					m_vision->RaiseVisibility((std::max)(m_pursuitThreshold - HandoverVisibilityMargin, m_combatEndThreshold));
				}
				m_lost.HasSpot = false;
				m_lost.IsSpotArrived = false;
				if (wasWatching) {
					m_intent = EnemyTactics::CurrentIntent{};
				}
				if (!m_cover.IsActive) {
					SetCrouched(false);
				}
				m_mover.ResetProgress();
				m_mover.ClearPath();
			}
			if (!m_cover.IsActive) {
				DecideTactics(now, true);
				m_decideTimer = m_tactics.DecideInterval;
			}
		}

		//----------------------------------------------------------------------------
		//! 見失った後の受け持ちを消す（見張りの宣言も消し、立つ）。
		//! @detail 次のフレームに、役と行き先を決め直させる。
		//----------------------------------------------------------------------------
		void EnemyController::ClearLostDuty() noexcept
		{
			if (m_intent.HasValue && m_intent.IntentRole == EnemyTactics::Role::Watch) {
				m_intent = EnemyTactics::CurrentIntent{};
				m_decision = EnemyTactics::Decision{};
			}
			if (!m_cover.IsActive) {
				SetCrouched(false);
			}
			m_lost = LostDuty{};
			m_decideTimer = 0.0f;
		}

		//----------------------------------------------------------------------------
		//! 見張る役と行き先（見張る所）を作る。
		//! @detail 見張る所をまだ選んでいなければ選ぶ。向く所は最後に知った所。
		//----------------------------------------------------------------------------
		EnemyTactics::Decision EnemyController::MakeWatchDecision(float now) noexcept
		{
			if (!m_lost.HasSpot) {
				ChooseWatchSpot(now);
			}
			EnemyTactics::Decision decision;
			decision.DecidedRole = EnemyTactics::Role::Watch;
			decision.Destination = m_lost.Spot;
			decision.FacePoint = m_memory.Center;
			Engine::Vector3 toCenter = m_memory.Center - m_lost.Spot;
			toCenter.y = 0.0f;
			const float length = toCenter.Length();
			decision.EntryDirection = length > 1.0e-4f ? toCenter / length : Engine::Vector3::Zero;
			return decision;
		}

		//----------------------------------------------------------------------------
		//! 見失った後に、様子を見ているか見張り役かを返す（ビヘイビアツリーの条件）。
		//----------------------------------------------------------------------------
		bool EnemyController::IsWatchingRole() const
		{
			return m_lost.Role == LostRole::Pending || m_lost.Role == LostRole::Watcher;
		}

		//----------------------------------------------------------------------------
		//! 見張る所へ走り、着いたら（低い物陰ではしゃがんで）最後に知った所へ構えて見回す。出口の役なら出口を押さえる。
		//! @detail 様子を見ている間と、見張る所を決めていない間は、その場で構えて見回す。撃つのは見えた時
		//! （見えたら「見えている」の枝へ移るか、追跡なら戦闘態勢へ戻る）。見張る所・出口へ行けなければ、その場で見張る
		//! （失敗は返さない。戦闘態勢の木で「出口を押さえる」の枝が失敗した時も、この枝が拾ってその場で見張る）。
		//----------------------------------------------------------------------------
		NodeStatus EnemyController::ActWatch(float deltaTime)
		{
			if (IsHoldingExitRole()) {
				// 行けない出口だった時は、ここで失敗を返すと次の枝（最後に知った所へ）が走らせてしまうので、
				// その場で構えて見張る（役は次の決め直しで「見張る」になる）。
				const NodeStatus status = ActHoldExit(deltaTime);
				if (status != NodeStatus::Failure) {
					return status;
				}
			}
			const bool hasSpot = m_lost.Role == LostRole::Watcher && m_intent.HasValue &&
				m_intent.IntentRole == EnemyTactics::Role::Watch;
			if (hasSpot && !m_lost.IsSpotArrived) {
				SetCrouched(false);
				m_isLooking = false;
				const MoveResult result = m_mover.MoveTowards(
					m_intent.Destination, m_chaseSpeed, TacticArriveDistance, false, true, false, deltaTime);
				if (result == MoveResult::Moving) {
					return NodeStatus::Running;
				}
				if (result == MoveResult::Blocked) {
					// 行けない物陰だった。着いた所で見張る。
					const Engine::Vector3 here = m_transform->GetPosition();
					m_lost.IsCoverSpot = false;
					m_lost.IsLowCover = false;
					m_lost.Spot = here;
					m_intent.Destination = here;
					m_decision.Destination = here;
				}
				m_lost.IsSpotArrived = true;
			}
			// 最後に知った所へ構え、頭で左右を見回す（低い物陰ではしゃがむ）。
			const Engine::Vector3 position = m_transform->GetPosition();
			const Engine::Vector3 center = m_memory.Center;
			SetCrouched(hasSpot && m_lost.IsSpotArrived && m_lost.IsCoverSpot && m_lost.IsLowCover);
			m_mover.SetMoveTarget(center);
			m_mover.TurnTowards(center - position, deltaTime);
			m_isAiming = m_holdDistance > m_chaseStopDistance;
			if (!m_isLooking) {
				StartLook();
			}
			else {
				m_lookTimer += deltaTime;
				UpdateLookSweep();
				if (m_lookTimer >= m_searchLookSeconds) {
					m_isLooking = false;
				}
			}
			return NodeStatus::Running;
		}

		//----------------------------------------------------------------------------
		//! 見張る所で構えて止まっているかを返す（走りのモーションにしない）。
		//----------------------------------------------------------------------------
		bool EnemyController::IsWatchStanding() const noexcept
		{
			if (!IsWatchingRole() || IsFlankingRole()) {
				return false;
			}
			if (IsHoldingExitRole()) {
				return m_tacticArrived;
			}
			if (m_lost.Role == LostRole::Watcher && m_intent.HasValue && m_intent.IntentRole == EnemyTactics::Role::Watch) {
				return m_lost.IsSpotArrived;
			}
			return true;
		}

		//----------------------------------------------------------------------------
		//! 見失った後の受け持ちの名前を返す（インスペクター用）。
		//----------------------------------------------------------------------------
		std::string EnemyController::GetLostDutyText() const
		{
			const char* name = nullptr;
			switch (m_lost.Role) {
			case LostRole::Pending: name = "様子を見る"; break;
			case LostRole::Investigator: name = "確かめる役"; break;
			case LostRole::Watcher: name = "見張り役"; break;
			case LostRole::None:
			default: return {};
			}
			char text[96];
			std::snprintf(text, sizeof(text), "%s（名乗り %.0f）", name, m_lost.ClaimDistance);
			return text;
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
		//! 出口を押さえる役と見張る役は、行き先から向く所へも線を引く。
		//----------------------------------------------------------------------------
		void EnemyController::DrawTacticsGizmos() const
		{
			if ((m_state != State::Combat && m_state != State::Pursuit) || !m_intent.HasValue || !m_transform) {
				return;
			}
			const ImU32 color = m_intent.IntentRole == EnemyTactics::Role::HoldExit ? HoldExitColor
				: m_intent.IntentRole == EnemyTactics::Role::Flank ? FlankColor
				: m_intent.IntentRole == EnemyTactics::Role::Search ? SearchColor
				: m_intent.IntentRole == EnemyTactics::Role::Watch ? WatchColor
				: ChaseColor;
			const Engine::Vector3 lift(0.0f, 4.0f, 0.0f);
			Engine::Editor::Gizmos::Line(m_transform->GetPosition() + lift, m_intent.Destination + lift, color);
			Engine::Editor::Gizmos::Marker(m_intent.Destination + lift, color, 7.0f);
			Engine::Editor::Gizmos::Text(m_intent.Destination + Engine::Vector3(0.0f, RoleTextHeight, 0.0f),
				EnemyTactics::GetRoleName(m_intent.IntentRole), color);
			if (m_intent.IntentRole == EnemyTactics::Role::HoldExit || m_intent.IntentRole == EnemyTactics::Role::Watch) {
				Engine::Editor::Gizmos::Line(m_intent.Destination + lift, m_decision.FacePoint + lift, color);
			}
		}
	} // namespace Component
} // namespace Game
