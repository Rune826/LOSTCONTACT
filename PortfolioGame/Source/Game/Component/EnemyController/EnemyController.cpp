#include "EnemyController.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

#include "../EnemyVision/EnemyVision.h"
#include "../../Manager/NoiseManager/NoiseManager.h"
#include "../../Utility/ScreenProjection.h"
#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/DebugUI.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr float DirectionEpsilon = 1.0e-6f;
			// この角度以内まで向き直ってから歩き出す。歩きながら大きく曲がると巡回路から外れるため。
			constexpr float FacingTolerance = 0.1f;	// 約5.7度
			// 巡回・捜索の地点は1歩で届けば着いたとみなす。見失った位置は少し手前で着いたとみなす。
			constexpr float WaypointArriveDistance = 0.0f;
			constexpr float LostPositionArriveDistance = 20.0f;
			// 目標までの距離がこの秒数のあいだ一定量も縮まなければ、壁に阻まれたとみなす。
			constexpr float StuckSeconds = 1.5f;
			constexpr float StuckMinProgress = 5.0f;

			// 捜索で見て回る向き（捜索を始めた時の正面から、前・左・右）。
			constexpr std::array<float, 3> SearchYawOffsets = { 0.0f, -Engine::PI * 0.5f, Engine::PI * 0.5f };
			// 見て回る地点は壁からこの距離だけ手前にする。これより近い地点しか取れない向きは調べない。
			constexpr float SearchWallMargin = 30.0f;
			constexpr float SearchMinDistance = 30.0f;
			// 壁を調べるレイの高さ（足元から）。主人公の胴と同じくらいの高さで通れるかを見る。
			constexpr float SearchRayHeight = 45.0f;
			constexpr Engine::LayerMask SearchBlockMask =
				Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall);
			// 見回しでは、立ち止まった時の正面から左右へこの角度まで首を振る。
			constexpr float LookSweepAngle = Engine::PI / 3.0f;	// 60度
			// 眠った仲間へ視線を通す高さ（足元から）。体の真ん中あたり。
			constexpr float SleepingAllySightHeight = 45.0f;
			// 眠った仲間を調べに行く時は、体に触れる手前（自分の側へこの距離）を目指す。
			constexpr float SleepingAllyInspectOffset = 40.0f;

			// デバッグ表示の目印。
			constexpr float MarkerRadius = 6.0f;
			constexpr ImU32 MoveTargetColor = IM_COL32(255, 255, 255, 230);
			constexpr ImU32 SearchPointColor = IM_COL32(120, 200, 255, 230);

			float YawOf(const Engine::Vector3& direction) noexcept
			{
				return std::atan2(direction.x, direction.z);
			}

			Engine::Vector3 DirectionOf(float yaw) noexcept
			{
				return Engine::Vector3(std::sin(yaw), 0.0f, std::cos(yaw));
			}

			float HorizontalDistance(const Engine::Vector3& a, const Engine::Vector3& b) noexcept
			{
				return Engine::Vector3(a.x - b.x, 0.0f, a.z - b.z).Length();
			}

			bool IsFinitePositive(float value) noexcept
			{
				return std::isfinite(value) && value > 0.0f;
			}

			const char* GetStateName(EnemyController::State state) noexcept
			{
				switch (state) {
				case EnemyController::State::Patrol: return "巡回";
				case EnemyController::State::Suspicious: return "不審";
				case EnemyController::State::Chase: return "追跡";
				case EnemyController::State::Search: return "捜索";
				case EnemyController::State::Investigate: return "物音を調べる";
				case EnemyController::State::Sleep: return "眠っている";
				}
				return "不明";
			}
		}

		EnemyController::EnemyController(std::vector<Engine::Vector3> waypoints) noexcept
			: m_waypoints(std::move(waypoints))
		{
		}

		void EnemyController::Init()
		{
			ResolveComponents();
			if (!m_transform || !m_vision) {
				Engine::LogError("EnemyControllerにはTransformと、先に追加したEnemyVisionが必要です。");
			}
			// 開始時は最初の地点に立ち、次の地点を向いた状態から歩き出す。
			if (m_transform && m_waypoints.size() >= 2) {
				m_transform->SetPosition(m_waypoints[0]);
				FaceDirectionImmediately(m_waypoints[1] - m_waypoints[0]);
			}
			if (m_transform) {
				m_baseHeight = m_transform->GetPosition().y;
			}
			m_targetIndex = m_waypoints.size() >= 2 ? 1 : 0;
			m_state = State::Patrol;
			ResetProgress();

			// UI側にthisを残さないよう、登録IDはUninitまで保持する。
			m_debugFunctionId = Engine::DebugUI::RegisterDebugFunction(
				[this]() {
					DrawDebugUI();
				});
		}

		void EnemyController::Update(float deltaTime)
		{
			if (!m_transform || !m_vision) {
				ResolveComponents();
			}
			if (!m_transform || m_isHalted || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}

			// 主人公や壁との押し戻しで高さがずれても、巡回路の高さへ戻す（床とは判定しないため）。
			Engine::Vector3 position = m_transform->GetPosition();
			if (position.y != m_baseHeight) {
				position.y = m_baseHeight;
				m_transform->SetPosition(position);
			}

			// 眠っている間は、起きるまでの時間を数えるだけ。
			if (m_state == State::Sleep) {
				m_sleepTimer -= deltaTime;
				if (m_sleepTimer <= 0.0f) {
					WakeUp();
				}
				return;
			}

			// 状態は前フレームのLateUpdateで確定した気づきゲージから決める。
			UpdateState();
			switch (m_state) {
			case State::Patrol:
				UpdatePatrol(deltaTime);
				break;
			case State::Suspicious:
				// 歩かず、主人公を最後に見た位置へ向いて確かめる。
				if (m_vision && m_vision->HasLastSeenPosition()) {
					TurnTowards(m_vision->GetLastSeenPosition() - m_transform->GetPosition(), deltaTime);
				}
				break;
			case State::Chase:
				UpdateChase(deltaTime);
				break;
			case State::Search:
				UpdateSearch(deltaTime);
				break;
			case State::Investigate:
				UpdateInvestigate(deltaTime);
				break;
			case State::Sleep:
				break;
			}
		}

		void EnemyController::Uninit()
		{
			// DebugUIが先に終了していても、解除APIは安全に何もしない。
			Engine::DebugUI::UnregisterDebugFunction(m_debugFunctionId);
			m_debugFunctionId = Engine::InvalidDebugFunctionId;
			m_transform = nullptr;
			m_vision = nullptr;
			m_state = State::Patrol;
			m_isHalted = false;
			m_waitTimer = 0.0f;
			m_searchPoints.clear();
			m_sleepTimer = 0.0f;
			m_sleepCount = 0;
			m_allies.clear();
			m_noticedSleepCounts.clear();
		}

		void EnemyController::SetPatrolSpeed(float speed) noexcept
		{
			if (std::isfinite(speed) && speed >= 0.0f) {
				m_patrolSpeed = speed;
			}
		}

		void EnemyController::SetChaseSpeed(float speed) noexcept
		{
			if (std::isfinite(speed) && speed >= 0.0f) {
				m_chaseSpeed = speed;
			}
		}

		void EnemyController::SetTurnSpeed(float radiansPerSecond) noexcept
		{
			if (std::isfinite(radiansPerSecond) && radiansPerSecond >= 0.0f) {
				m_turnSpeed = radiansPerSecond;
			}
		}

		void EnemyController::SetWaitSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds >= 0.0f) {
				m_waitSeconds = seconds;
			}
		}

		void EnemyController::SetChaseStopDistance(float distance) noexcept
		{
			if (std::isfinite(distance) && distance >= 0.0f) {
				m_chaseStopDistance = distance;
			}
		}

		void EnemyController::SetSearchParameters(
			float radius, float lookSeconds, float durationSeconds) noexcept
		{
			if (IsFinitePositive(radius) && std::isfinite(lookSeconds) && lookSeconds >= 0.0f &&
				IsFinitePositive(durationSeconds)) {
				m_searchRadius = radius;
				m_searchLookSeconds = lookSeconds;
				m_searchDuration = durationSeconds;
			}
		}

		void EnemyController::SetHearingReactSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds >= 0.0f) {
				m_hearingReactSeconds = seconds;
			}
		}

		void EnemyController::Sleep(float seconds, const Engine::Vector3& shooterPosition) noexcept
		{
			if (!std::isfinite(seconds) || seconds <= 0.0f) {
				return;
			}
			if (m_state != State::Sleep) {
				++m_sleepCount;
			}
			m_state = State::Sleep;
			m_sleepTimer = seconds;
			m_wakeLookPosition = shooterPosition;
			m_searchPoints.clear();
			m_isLooking = false;
			ResetProgress();
			if (m_vision) {
				m_vision->SetBlinded(true);
			}
		}

		void EnemyController::ResetSleep() noexcept
		{
			if (m_state == State::Sleep) {
				m_state = State::Patrol;
				ResetProgress();
			}
			m_sleepTimer = 0.0f;
			if (m_vision) {
				m_vision->SetBlinded(false);
			}
		}

		void EnemyController::SetWakeSuspicion(float level) noexcept
		{
			if (std::isfinite(level)) {
				m_wakeSuspicion = std::clamp(level, 0.0f, 1.0f);
			}
		}

		void EnemyController::AddAlly(const EnemyController* ally)
		{
			if (ally && ally != this) {
				m_allies.push_back(ally);
				m_noticedSleepCounts.push_back(ally->GetSleepCount());
			}
		}

		Engine::Vector3 EnemyController::GetPosition() const noexcept
		{
			return m_transform ? m_transform->GetPosition() : Engine::Vector3::Zero;
		}

		void EnemyController::WakeUp() noexcept
		{
			// 撃たれた位置の方を向いて確かめる（不審）。ゲージが空になれば、中断した巡回へ戻る。
			m_sleepTimer = 0.0f;
			m_state = State::Suspicious;
			ResetProgress();
			if (m_vision) {
				m_vision->SetBlinded(false);
				m_vision->SetSuspicion(m_wakeSuspicion, m_wakeLookPosition);
			}
		}

		bool EnemyController::NoticeSleepingAlly(Engine::Vector3& outPosition)
		{
			if (!m_transform || !m_vision) {
				return false;
			}
			for (std::size_t i = 0; i < m_allies.size(); ++i) {
				const EnemyController* ally = m_allies[i];
				if (!ally || !ally->IsSleeping() || m_noticedSleepCounts[i] == ally->GetSleepCount()) {
					continue;
				}
				const Engine::Vector3 allyPosition = ally->GetPosition();
				if (!m_vision->CanSeePoint(allyPosition + Engine::Vector3(0.0f, SleepingAllySightHeight, 0.0f))) {
					continue;
				}
				m_noticedSleepCounts[i] = ally->GetSleepCount();
				// 仲間の体にぶつからないよう、自分の側へ少し手前の位置を調べに行く。
				Engine::Vector3 toSelf = m_transform->GetPosition() - allyPosition;
				toSelf.y = 0.0f;
				const float length = toSelf.Length();
				outPosition = length > DirectionEpsilon
					? allyPosition + toSelf / length * SleepingAllyInspectOffset
					: allyPosition;
				outPosition.y = allyPosition.y;
				return true;
			}
			return false;
		}

		void EnemyController::SetDebugLabel(std::string label)
		{
			m_debugLabel = std::move(label);
		}

		void EnemyController::ResolveComponents() noexcept
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner
				? owner->GetComponent<Engine::Component::Transform>()
				: nullptr;
			m_vision = owner
				? owner->GetComponent<EnemyVision>()
				: nullptr;
		}

		void EnemyController::UpdateState() noexcept
		{
			const float awareness = m_vision ? m_vision->GetAwareness() : 0.0f;
			// 物音は巡回・捜索・調べる状態でだけ聞く。不審・追跡中は目の前の主人公を優先する。
			Engine::Vector3 noisePosition;
			switch (m_state) {
			case State::Patrol:
				if (awareness >= 1.0f) {
					EnterChase();
				}
				else if (awareness > 0.0f) {
					m_state = State::Suspicious;
				}
				else if (NoticeSleepingAlly(noisePosition) || HearNoise(noisePosition)) {
					EnterInvestigate(noisePosition);
				}
				break;
			case State::Suspicious:
				if (awareness >= 1.0f) {
					EnterChase();
				}
				else if (awareness <= 0.0f) {
					// 中断した地点への巡回を、向き直りから再開する。
					EnterPatrol(false);
				}
				break;
			case State::Chase:
				// 見失った後は、最後に見た位置に着いた時にUpdateChaseが捜索へ移す。
				break;
			case State::Search:
				if (awareness >= 1.0f) {
					EnterChase();
				}
				else if (NoticeSleepingAlly(noisePosition) || HearNoise(noisePosition)) {
					EnterInvestigate(noisePosition);
				}
				else if (m_searchTimer >= m_searchDuration) {
					EnterPatrol(true);
				}
				break;
			case State::Sleep:
				break;
			case State::Investigate:
				if (awareness >= 1.0f) {
					EnterChase();
				}
				else if (awareness > 0.0f) {
					m_state = State::Suspicious;
				}
				else if (HearNoise(noisePosition)) {
					// 調べている間に聞こえた新しい物音の地点へ行き先を変える。立ち止まり直しはしない。
					// 同じ物音は2フレーム聞こえるので、行き先が実際に変わった時だけ数える。
					if (Engine::Vector3::DistanceSquared(noisePosition, m_investigateTarget) > 1.0f) {
						++m_investigateRetargets;
					}
					m_investigateTarget = noisePosition;
				}
				break;
			}
		}

		void EnemyController::UpdateInvestigate(float deltaTime) noexcept
		{
			m_moveTarget = m_investigateTarget;
			// 聞いてからしばらくは、立ち止まって音の方を向く。
			if (m_reactTimer < m_hearingReactSeconds) {
				m_reactTimer += deltaTime;
				TurnTowards(m_investigateTarget - m_transform->GetPosition(), deltaTime);
				return;
			}
			// 音の地点まで歩き、着くか壁に阻まれたら、そこで捜索する。
			const MoveResult result = MoveTowards(
				m_investigateTarget, m_patrolSpeed, LostPositionArriveDistance, true, true, deltaTime);
			if (result != MoveResult::Moving) {
				m_lastInvestigateReport.HasValue = true;
				m_lastInvestigateReport.Arrived = result == MoveResult::Arrived;
				m_lastInvestigateReport.Target = m_investigateTarget;
				m_lastInvestigateReport.EndPosition = m_transform->GetPosition();
				m_lastInvestigateReport.Retargets = m_investigateRetargets;
				EnterSearch();
			}
		}

		bool EnemyController::HearNoise(Engine::Vector3& outPosition) const
		{
			return m_transform &&
				Game::Manager::NoiseManager::Instance().FindNearestAudible(m_transform->GetPosition(), outPosition);
		}

		void EnemyController::EnterInvestigate(const Engine::Vector3& noisePosition) noexcept
		{
			m_state = State::Investigate;
			m_investigateTarget = noisePosition;
			m_reactTimer = 0.0f;
			m_investigateRetargets = 0;
			// 記録は直前の「調べる」1回分だけにする（前に調べた時の記録を、今回の結果と取り違えない）。
			m_lastInvestigateReport = InvestigateReport{};
			m_searchPoints.clear();
			ResetProgress();
		}

		void EnemyController::UpdatePatrol(float deltaTime) noexcept
		{
			if (m_waypoints.size() < 2) {
				return;
			}

			const Engine::Vector3& target = m_waypoints[m_targetIndex];
			// 地点で立ち止まっている間も、次の地点へ向き直っておく。
			if (m_waitTimer > 0.0f) {
				m_moveTarget = target;
				TurnTowards(target - m_transform->GetPosition(), deltaTime);
				m_waitTimer -= deltaTime;
				return;
			}

			const MoveResult result = MoveTowards(
				target, m_patrolSpeed, WaypointArriveDistance, true, true, deltaTime);
			if (result != MoveResult::Moving) {
				if (result == MoveResult::Arrived) {
					++m_patrolArrivedCount;
				}
				else {
					++m_patrolBlockedCount;
				}
				// 着いたか、壁に阻まれて近づけなければ次の地点へ。最後の次は先頭へ戻る。
				m_targetIndex = (m_targetIndex + 1) % m_waypoints.size();
				m_waitTimer = m_waitSeconds;
				ResetProgress();
			}
		}

		void EnemyController::UpdateChase(float deltaTime) noexcept
		{
			if (!m_vision || !m_vision->HasLastSeenPosition()) {
				EnterSearch();
				return;
			}

			// EnemyVisionは見えている間、最後に見た位置を主人公の今の位置へ更新し続ける。
			const Engine::Vector3 target = m_vision->GetLastSeenPosition();
			if (m_vision->CanSeeTarget()) {
				// 主人公が逃げ続けている間は距離が縮まらないこともあるので、阻まれ判定はしない。
				ResetProgress();
				if (HorizontalDistance(m_transform->GetPosition(), target) <= m_chaseStopDistance) {
					m_moveTarget = target;
					TurnTowards(target - m_transform->GetPosition(), deltaTime);
					return;
				}
				MoveTowards(target, m_chaseSpeed, m_chaseStopDistance, false, false, deltaTime);
				return;
			}

			// 見失ったら最後に見た位置まで追い、着いても見えなければ捜索する。壁に阻まれた場合も同じ。
			const MoveResult result = MoveTowards(
				target, m_chaseSpeed, LostPositionArriveDistance, false, true, deltaTime);
			if (result != MoveResult::Moving) {
				EnterSearch();
			}
		}

		void EnemyController::UpdateSearch(float deltaTime) noexcept
		{
			m_searchTimer += deltaTime;

			// 捜索中に見えたら立ち止まってそちらを向く。ゲージが満タンになればUpdateStateが追跡へ移す。
			if (m_vision && m_vision->CanSeeTarget()) {
				TurnTowards(m_vision->GetLastSeenPosition() - m_transform->GetPosition(), deltaTime);
				return;
			}

			if (m_isLooking) {
				// 立ち止まった時の正面を中心に、左・右・正面と首を振る。
				m_lookTimer += deltaTime;
				const float phase = m_searchLookSeconds > 0.0f
					? std::clamp(m_lookTimer / m_searchLookSeconds, 0.0f, 1.0f)
					: 1.0f;
				const float lookYaw = m_lookBaseYaw + std::sin(phase * Engine::PI * 2.0f) * LookSweepAngle;
				TurnTowards(DirectionOf(lookYaw), deltaTime);
				if (m_lookTimer >= m_searchLookSeconds) {
					m_isLooking = false;
					// 見て回る地点が尽きたら、捜索をあきらめるまでその場で見回し続ける。
					if (m_searchIndex >= m_searchPoints.size()) {
						StartLook();
					}
				}
				return;
			}

			const MoveResult result = MoveTowards(
				m_searchPoints[m_searchIndex], m_patrolSpeed, WaypointArriveDistance, true, true, deltaTime);
			if (result != MoveResult::Moving) {
				++m_searchIndex;
				StartLook();
			}
		}

		void EnemyController::EnterPatrol(bool fromNearestWaypoint) noexcept
		{
			m_state = State::Patrol;
			m_waitTimer = 0.0f;
			ResetProgress();
			if (!fromNearestWaypoint || m_waypoints.empty() || !m_transform) {
				return;
			}
			// 捜索の後は、いちばん近い巡回地点から巡回を続ける。
			const Engine::Vector3 position = m_transform->GetPosition();
			float nearestDistance = (std::numeric_limits<float>::max)();
			for (std::size_t index = 0; index < m_waypoints.size(); ++index) {
				const float distance = HorizontalDistance(position, m_waypoints[index]);
				if (distance < nearestDistance) {
					nearestDistance = distance;
					m_targetIndex = index;
				}
			}
		}

		void EnemyController::EnterChase() noexcept
		{
			m_state = State::Chase;
			m_searchPoints.clear();
			ResetProgress();
		}

		void EnemyController::EnterSearch() noexcept
		{
			m_state = State::Search;
			m_searchTimer = 0.0f;
			m_searchIndex = 0;
			m_searchPoints.clear();
			ResetProgress();

			// 見失った位置から前・左・右へレイを飛ばし、壁の手前までの範囲で見て回る地点を決める。
			const Engine::Vector3 center = m_transform->GetPosition();
			const Engine::Vector3 rayOrigin = center + Engine::Vector3(0.0f, SearchRayHeight, 0.0f);
			const float baseYaw = GetYaw();
			for (const float offset : SearchYawOffsets) {
				const Engine::Vector3 direction = DirectionOf(baseYaw + offset);
				float distance = m_searchRadius;
				Engine::Collision::RaycastHit hit;
				if (Engine::Manager::ColliderManager::Instance().Raycast(
					rayOrigin, direction, m_searchRadius + SearchWallMargin, SearchBlockMask, hit)) {
					distance = (std::min)(distance, hit.Distance - SearchWallMargin);
				}
				if (distance >= SearchMinDistance) {
					m_searchPoints.push_back(center + direction * distance);
				}
			}
			// まず見失ったその場で見回してから、地点を回る。
			StartLook();
		}

		void EnemyController::StartLook() noexcept
		{
			m_isLooking = true;
			m_lookTimer = 0.0f;
			m_lookBaseYaw = GetYaw();
			ResetProgress();
		}

		EnemyController::MoveResult EnemyController::MoveTowards(
			const Engine::Vector3& target,
			float speed,
			float arriveDistance,
			bool requireFacing,
			bool checkProgress,
			float deltaTime) noexcept
		{
			m_moveTarget = target;
			const Engine::Vector3 position = m_transform->GetPosition();
			Engine::Vector3 toTarget = target - position;
			toTarget.y = 0.0f;
			const float distance = toTarget.Length();
			if (!std::isfinite(distance) || distance <= (std::max)(arriveDistance, DirectionEpsilon)) {
				return MoveResult::Arrived;
			}

			const bool isFacing = TurnTowards(toTarget, deltaTime);
			if (requireFacing && !isFacing) {
				return MoveResult::Moving;
			}

			const float step = speed * deltaTime;
			if (distance - arriveDistance <= step) {
				// 行き過ぎないよう、着いたとみなす距離までぴったり進める。
				m_transform->SetPosition(position + toTarget / distance * (distance - arriveDistance));
				return MoveResult::Arrived;
			}
			m_transform->SetPosition(position + toTarget / distance * step);

			if (!checkProgress) {
				return MoveResult::Moving;
			}
			// 押し戻し後の位置で測った距離が、しばらく縮まらなければ阻まれている。
			if (!m_hasBestDistance || distance < m_bestDistance - StuckMinProgress) {
				m_bestDistance = distance;
				m_stuckTimer = 0.0f;
				m_hasBestDistance = true;
				return MoveResult::Moving;
			}
			m_stuckTimer += deltaTime;
			return m_stuckTimer >= StuckSeconds ? MoveResult::Blocked : MoveResult::Moving;
		}

		void EnemyController::ResetProgress() noexcept
		{
			m_hasBestDistance = false;
			m_bestDistance = 0.0f;
			m_stuckTimer = 0.0f;
		}

		bool EnemyController::TurnTowards(const Engine::Vector3& direction, float deltaTime) noexcept
		{
			Engine::Vector3 flat(direction.x, 0.0f, direction.z);
			if (flat.LengthSquared() <= DirectionEpsilon) {
				return true;
			}

			const float targetYaw = YawOf(flat);
			const float currentYaw = GetYaw();
			const float yawDelta = DirectX::XMScalarModAngle(targetYaw - currentYaw);
			const float maxStep = m_turnSpeed * deltaTime;
			const float turnStep = std::clamp(yawDelta, -maxStep, maxStep);
			m_transform->SetRotation(Engine::Quaternion::CreateFromYawPitchRoll(
				DirectX::XMScalarModAngle(currentYaw + turnStep), 0.0f, 0.0f));
			return std::abs(yawDelta - turnStep) <= FacingTolerance;
		}

		void EnemyController::FaceDirectionImmediately(const Engine::Vector3& direction) noexcept
		{
			const Engine::Vector3 flat(direction.x, 0.0f, direction.z);
			if (flat.LengthSquared() <= DirectionEpsilon) {
				return;
			}
			m_transform->SetRotation(
				Engine::Quaternion::CreateFromYawPitchRoll(YawOf(flat), 0.0f, 0.0f));
		}

		float EnemyController::GetYaw() const noexcept
		{
			if (!m_transform) {
				return 0.0f;
			}
			Engine::Vector3 forward = Engine::Vector3::Transform(
				Engine::Vector3::UnitZ, m_transform->GetRotation());
			forward.y = 0.0f;
			return forward.LengthSquared() > DirectionEpsilon ? YawOf(forward) : 0.0f;
		}

		void EnemyController::DrawDebugUI()
		{
			// EnemyVisionと同じグループ（鬼の名前）のタブへ、1体ぶんの情報をまとめる。
			if (Engine::DebugUI::BeginDebugPanel(m_debugLabel.c_str(), "行動")) {
				ImGui::Separator();
				ImGui::Text("状態: %s", GetStateName(m_state));
				if (m_state == State::Sleep) {
					ImGui::Text("起きるまで: %.1f秒", m_sleepTimer);
				}
				if (m_state == State::Search) {
					ImGui::Text("捜索: %.1f / %.1f秒  地点 %zu / %zu",
						m_searchTimer, m_searchDuration, m_searchIndex, m_searchPoints.size());
				}
				Engine::DebugUI::EndDebugPanel();
			}

			// 向かっている目標（白）と、捜索で見て回る地点（水色）を床の上に丸で示す。
			ImDrawList* drawList = ImGui::GetBackgroundDrawList();
			if (!drawList || !m_transform) {
				return;
			}
			const float scale = Utility::GetUiScale();
			const auto drawMarker = [&](const Engine::Vector3& position, ImU32 color) {
				ImVec2 screen;
				if (Utility::ProjectToScreen(position + Engine::Vector3(0.0f, 2.0f, 0.0f), screen)) {
					drawList->AddCircle(screen, MarkerRadius * scale, color, 0, 2.0f * scale);
				}
			};
			if (m_state == State::Search) {
				for (const Engine::Vector3& point : m_searchPoints) {
					drawMarker(point, SearchPointColor);
				}
			}
			drawMarker(m_moveTarget, MoveTargetColor);
		}

		void EnemyController::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			using Engine::Editor::ReflectFloat;
			ReflectFloat(visitor, "patrolSpeed", "巡回の速さ", m_patrolSpeed, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetPatrolSpeed(value); });
			ReflectFloat(visitor, "chaseSpeed", "追跡の速さ", m_chaseSpeed, { 0.0f, 300.0f, "%.1f" }, [this](float value) { SetChaseSpeed(value); });
			Engine::Editor::ReflectAngle(visitor, "turnSpeed", "向きを変える速さ（度/秒）", m_turnSpeed, 0.0f, 1440.0f, [this](float value) { SetTurnSpeed(value); });
			ReflectFloat(visitor, "waitSeconds", "巡回地点で立ち止まる秒数", m_waitSeconds, { 0.0f, 10.0f, "%.2f" }, [this](float value) { SetWaitSeconds(value); });
			ReflectFloat(visitor, "chaseStopDistance", "追跡で止まる距離", m_chaseStopDistance, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetChaseStopDistance(value); });
			float searchRadius = m_searchRadius;
			float searchLookSeconds = m_searchLookSeconds;
			float searchDuration = m_searchDuration;
			bool changed = visitor.Float("searchRadius", "捜索で見て回る範囲", searchRadius, { 0.0f, 600.0f, "%.0f" });
			changed |= visitor.Float("searchLookSeconds", "捜索で見回す秒数", searchLookSeconds, { 0.0f, 10.0f, "%.2f" });
			changed |= visitor.Float("searchDuration", "捜索をあきらめる秒数", searchDuration, { 0.0f, 60.0f, "%.1f" });
			if (changed) {
				SetSearchParameters(searchRadius, searchLookSeconds, searchDuration);
			}
			ReflectFloat(visitor, "hearingReactSeconds", "物音で立ち止まる秒数", m_hearingReactSeconds, { 0.0f, 5.0f, "%.2f" }, [this](float value) { SetHearingReactSeconds(value); });
			ReflectFloat(visitor, "wakeSuspicion", "起きた時の気づきゲージ", m_wakeSuspicion, { 0.0f, 1.0f, "%.2f" }, [this](float value) { SetWakeSuspicion(value); });

			visitor.SetScope(Engine::Editor::PropertyScope::Instance);
			std::vector<Engine::Vector3> waypoints = m_waypoints;
			if (visitor.WorldPoints("waypoints", "巡回路", waypoints)) {
				SetWaypoints(std::move(waypoints));
			}
		}

		void EnemyController::SetWaypoints(std::vector<Engine::Vector3> waypoints)
		{
			m_waypoints = std::move(waypoints);
			// Initと同じく、最初の地点に立ち、次の地点を向いた状態から巡回をやり直す。
			if (m_transform && !m_waypoints.empty()) {
				m_transform->SetPosition(m_waypoints[0]);
				if (m_waypoints.size() >= 2) {
					FaceDirectionImmediately(m_waypoints[1] - m_waypoints[0]);
				}
				m_baseHeight = m_transform->GetPosition().y;
			}
			m_targetIndex = m_waypoints.size() >= 2 ? 1 : 0;
			m_waitTimer = 0.0f;
			m_state = State::Patrol;
			ResetProgress();
		}
	} // namespace Component
} // namespace Game
