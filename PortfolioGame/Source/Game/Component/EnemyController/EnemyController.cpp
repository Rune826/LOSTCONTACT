#include "EnemyController.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

#include "../EnemyVision/EnemyVision.h"
#include "../../Manager/NavigationManager/NavigationManager.h"
#include "../../Manager/NoiseManager/NoiseManager.h"
#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/Gizmos.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/Easing.h"
#include "../../Prefab/PrefabSettings.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr float DirectionEpsilon = 1.0e-6f;
			// この角度以内まで向き直ったら歩き出す（残りは歩きながら向く）。進む向きは行き先へまっすぐなので、巡回路からは外れない。
			// 狭すぎると、止まって回り切ってから歩き出す「間」が目立つ。
			constexpr float FacingTolerance = 0.35f;	// 約20度
			// 向きを変える時、頭は体より先に行き先の方を向く。体から見てこの角度まで先に向け、この秒数で寄せる（体より速く着く）。
			constexpr float HeadLeadMaxAngle = Engine::PI * 50.0f / 180.0f;
			constexpr float HeadLeadSmoothSeconds = 0.12f;
			// 向きがこれより行き先に近ければ、向き終えたとして回る速さを0にする（ラジアン）。
			constexpr float TurnSettleAngle = 1.0e-4f;
			// その場で向きを変えている途中とみなす、1フレームに回した角度・行き先までの残りの下限（ラジアン。約0.06°）。
			constexpr float InPlaceTurnEpsilon = 1.0e-3f;
			// 巡回・見て回る地点は1歩で届けば着いたとみなす。最後に知った位置は少し手前で着いたとみなす。
			constexpr float WaypointArriveDistance = 0.0f;
			constexpr float LostPositionArriveDistance = 20.0f;
			// 射程の内側で止まった後、主人公がこの倍率の距離より離れるまでは、歩き出さない。
			constexpr float HoldReleaseRatio = 1.15f;
			// 経路の残りの長さがこの秒数のあいだ一定量も縮まなければ、阻まれたとみなす。
			constexpr float StuckSeconds = 1.5f;
			constexpr float StuckMinProgress = 5.0f;
			// 行き先がこれより動いたら、経路を引き直す。戦闘態勢の間は、行き先が動かなくてもこの間隔で引き直す
			// （逃げる主人公が角を曲がっても、回り込む経路へ乗り換える）。
			constexpr float RepathTargetDistance = 30.0f;
			constexpr float CombatRepathSeconds = 0.4f;
			// 経路の曲がる角へ、これより近ければ着いたとみなして次へ進む（向きが決まらないほど近い点を向かない）。
			constexpr float PathCornerReachDistance = 1.0f;
			// 歩いている途中の曲がり角で、これより大きく曲がる時は（向き直ってから歩く呼び方なら）止まって向き直る。
			// それより小さければ、歩きながら向きを変える。
			constexpr float PathCornerStopAngle = Engine::PI * 100.0f / 180.0f;
			// 経路の曲がり角を、曲がる外側へずらす量（先を見る距離に対する割合）。ファンネルの角は壁際ぎりぎりなので、そのままでは
			// 角の手前から先の点へ向かうと内側の壁へ入る。90°の角を先を見る距離で丸めた時に内側へ入る深さ（約0.35倍）だけ外へずらしておく。
			constexpr float CornerClearanceRatio = 0.36f;
			// 先の点までまっすぐ通れない時に、先を見る距離を縮めて探し直す割合（大きい順）。
			constexpr std::array<float, 4> LookAheadRatios = { 1.0f, 0.7f, 0.45f, 0.25f };
			// 曲がり角を過ぎたとみなす、角から入って来た向きへ越えた距離。
			constexpr float PathCornerPassDistance = 0.5f;
			// 仲間の体に触れる距離（体の半径の2倍）。これより近づく一歩は、近づく向きの成分を消す。
			constexpr float AllyContactDistance = Prefab::PlayerRadius * 2.0f;
			// 経路の終点が行き先から寄せられていた時（行き先が壁際・物の中）に、行き先を最後の点として足すかの境目。
			constexpr float PathGoalSnapEpsilon = 0.5f;
			// 行き先がこれより動いた時だけ、行き先を変えた回数に数える（同じ物音は2フレーム聞こえる）。
			constexpr float RetargetMinDistanceSquared = 1.0f;

			// 見て回る向き（見回しを始めた時の正面から、前・左・右）。
			constexpr std::array<float, 3> SearchYawOffsets = { 0.0f, -Engine::PI * 0.5f, Engine::PI * 0.5f };
			// 見て回る地点は壁からこの距離だけ手前にする。これより近い地点しか取れない向きは調べない。
			constexpr float SearchWallMargin = 30.0f;
			constexpr float SearchMinDistance = 30.0f;
			// 壁を調べるレイの高さ（足元から）。主人公の胴と同じくらいの高さで通れるかを見る。
			constexpr float SearchRayHeight = Prefab::PlayerChestHeight;
			constexpr Engine::LayerMask SearchBlockMask =
				Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall);
			// 見回しでは、体を止めたまま頭と上半身で、片側→反対側→正面と向ける。向ける角度と止まって見る秒数は、1回ごとにこの範囲で変える。
			constexpr float LookAngleMin = Engine::PI * 40.0f / 180.0f;
			constexpr float LookAngleMax = Engine::PI * 65.0f / 180.0f;
			constexpr float LookHoldMin = 0.4f;
			constexpr float LookHoldMax = 0.9f;
			// 止まって見る秒数は、それぞれ見回し1回の長さのこの割合まで（短い見回しでも、向きを移す時間を残す）。
			constexpr float LookHoldMaxRatio = 0.35f;
			// 見回しの形を決める、黄金比などの端数（回数を掛けて端数を取ると、0〜1にむらなく散る）。
			constexpr float LookSequenceA = 0.6180340f;
			constexpr float LookSequenceB = 0.7548777f;
			constexpr float LookSequenceC = 0.5698403f;
			constexpr float LookSequenceD = 0.4142136f;
			// 何もしていない時に、頭を正面へ戻す秒数（ばねでだいたい追い付くまで）と、寄せる秒数の下限。
			constexpr float LookReturnSmoothSeconds = 0.2f;
			constexpr float LookMinSmoothSeconds = 0.05f;
			// 眠った仲間へ視線を通す高さ（足元から）。体の真ん中あたり。
			constexpr float SleepingAllySightHeight = Prefab::PlayerChestHeight;
			// 眠った仲間を調べに行く時は、体に触れる手前（自分の側へこの距離）を目指す。
			constexpr float SleepingAllyInspectOffset = 40.0f;

			// デバッグ表示の目印。
			constexpr float MarkerRadius = 6.0f;
			constexpr ImU32 MoveTargetColor = IM_COL32(255, 255, 255, 230);
			constexpr ImU32 SearchPointColor = IM_COL32(120, 200, 255, 230);
			constexpr ImU32 PathColor = IM_COL32(255, 170, 60, 230);
			constexpr ImU32 SeparationColor = IM_COL32(200, 160, 255, 90);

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

			bool IsFiniteNonNegative(float value) noexcept
			{
				return std::isfinite(value) && value >= 0.0f;
			}

			float Fraction(float value) noexcept
			{
				return value - std::floor(value);
			}

			float Lerp(float from, float to, float ratio) noexcept
			{
				return from + (to - from) * ratio;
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
				SetActive(false);
				return;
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
			ClearPath();
			UpdateLookSeed();
			ResetHead();
			ApplyVisibilityRates();
		}

		void EnemyController::Update(float deltaTime)
		{
			if (!m_transform || !m_vision) {
				ResolveComponents();
			}
			if (!m_transform || !m_vision || m_isHalted || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			m_hasStarted = true;
			// このフレームに体を回した角度と、位置を動かしたかは、毎フレーム数え直す。
			m_turnStepThisFrame = 0.0f;
			m_turnRemainingThisFrame = 0.0f;
			m_hasMovedThisFrame = false;
			// 構えているか・撃ってよいかも、毎フレーム決め直す（戦闘態勢で、見えていて、射程の内側で止まっている間だけ）。
			m_isAiming = false;
			m_isReadyToFire = false;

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
				m_inPlaceTurn = InPlaceTurn{};
				return;
			}
			// 眠りから覚めた直後は、起き上がるまで動かない・向きも変えない（状態も変えない）。見えてはいるので、視界は今の緩急で動かす。
			if (m_wakeUpTimer > 0.0f) {
				m_wakeUpTimer -= deltaTime;
				m_turnVelocity = 0.0f;
				m_moveSpeed = 0.0f;
				m_inPlaceTurn = InPlaceTurn{};
				// 起きた時の視認係数は、起き上がる間は下げない（撃たれた方を向いて確かめる時間を、起き上がった後に取る）。
				m_vision->RaiseVisibility(m_wakeVisibility);
				ApplyVisibilityRates();
				return;
			}

			// 頭は、何もしなければ正面へ戻す。見回し・向き替えが、このフレームの向ける先を書き換える。
			m_lookTarget = 0.0f;
			m_lookSmoothSeconds = LookReturnSmoothSeconds;
			m_hasTurnedThisFrame = false;

			// 状態は前フレームのLateUpdateで確定した視認係数から決める。
			UpdateState();
			switch (m_state) {
			case State::Patrol:
				UpdatePatrol(deltaTime);
				break;
			case State::Caution:
				// 歩かず、気づいた位置へ向いて確かめる。
				if (m_hasKnownPosition) {
					m_moveTarget = m_knownPosition;
					TurnTowards(m_knownPosition - m_transform->GetPosition(), deltaTime);
				}
				break;
			case State::Search:
				UpdateSearch(deltaTime);
				break;
			case State::Discovered:
				UpdateDiscovered(deltaTime);
				break;
			case State::Combat:
				UpdateCombat(deltaTime);
				break;
			case State::Pursuit:
				UpdatePursuit(deltaTime);
				break;
			case State::Sleep:
				break;
			}
			// 向きを変えなかったフレームは、体は止まっている。次に回り始める時は、止まった所から加速する。
			if (!m_hasTurnedThisFrame) {
				m_turnVelocity = 0.0f;
			}
			// 歩かなかったフレーム（立ち止まる・見回す・向き直るのを待つ）は、足も止まっている。次に歩き出す時は、止まった所から加速する。
			if (!m_hasMovedThisFrame) {
				m_moveSpeed = 0.0f;
			}
			UpdateInPlaceTurn();
			UpdateHead(deltaTime);
			// このフレームのLateUpdate（EnemyVision）が、今の状態の緩急で視認係数を動かす。
			ApplyVisibilityRates();
		}

		void EnemyController::Uninit()
		{
			m_transform = nullptr;
			m_vision = nullptr;
			m_state = State::Patrol;
			m_isHalted = false;
			m_waitTimer = 0.0f;
			m_searchPoints.clear();
			ClearPath();
			m_sleepTimer = 0.0f;
			m_sleepCount = 0;
			m_hasKnownPosition = false;
			m_hasArrived = false;
			m_isAfterCombat = false;
			m_returnToNearest = false;
			m_allies.clear();
			m_noticedSleepCounts.clear();
			// 視界は先に片付いているかもしれないので、頭の向きは自分の値だけを戻す。
			m_lookYaw = 0.0f;
			m_lookVelocity = 0.0f;
			m_lookTarget = 0.0f;
			m_moveSpeed = 0.0f;
			m_inPlaceTurn = InPlaceTurn{};
		}

		EnemyController::AlertLevel EnemyController::GetAlertLevel() const noexcept
		{
			switch (m_state) {
			case State::Caution:
				return AlertLevel::Caution;
			case State::Discovered:
			case State::Combat:
			case State::Pursuit:
				return AlertLevel::Combat;
			default:
				return AlertLevel::Normal;
			}
		}

		bool EnemyController::IsRunningPace() const noexcept
		{
			return m_state == State::Combat || (m_state == State::Pursuit && !m_hasArrived);
		}

		void EnemyController::SetHalted(bool halted) noexcept
		{
			m_isHalted = halted;
			if (halted) {
				m_isAiming = false;
				m_isReadyToFire = false;
				m_isHolding = false;
				ResetHead();
				m_turnVelocity = 0.0f;
				m_moveSpeed = 0.0f;
				m_inPlaceTurn = InPlaceTurn{};
			}
		}

		void EnemyController::SetPatrolSpeed(float speed) noexcept
		{
			if (IsFiniteNonNegative(speed)) {
				m_patrolSpeed = speed;
			}
		}

		void EnemyController::SetChaseSpeed(float speed) noexcept
		{
			if (IsFiniteNonNegative(speed)) {
				m_chaseSpeed = speed;
			}
		}

		void EnemyController::SetTurnSpeed(float radiansPerSecond) noexcept
		{
			if (IsFinitePositive(radiansPerSecond)) {
				m_turnSpeed = radiansPerSecond;
			}
		}

		void EnemyController::SetTurnSmoothSeconds(float seconds) noexcept
		{
			if (IsFiniteNonNegative(seconds)) {
				m_turnSmoothSeconds = seconds;
			}
		}

		void EnemyController::SetWaitSeconds(float seconds) noexcept
		{
			if (IsFiniteNonNegative(seconds)) {
				m_waitSeconds = seconds;
			}
		}

		void EnemyController::SetPathLookAhead(float distance) noexcept
		{
			if (IsFiniteNonNegative(distance)) {
				m_pathLookAhead = distance;
			}
		}

		void EnemyController::SetMoveAcceleration(float acceleration) noexcept
		{
			if (IsFiniteNonNegative(acceleration)) {
				m_moveAcceleration = acceleration;
			}
		}

		void EnemyController::SetArriveSlowDistance(float distance) noexcept
		{
			if (IsFiniteNonNegative(distance)) {
				m_arriveSlowDistance = distance;
			}
		}

		void EnemyController::SetSeparation(float radius, float strength) noexcept
		{
			if (IsFiniteNonNegative(radius) && IsFiniteNonNegative(strength)) {
				m_separationRadius = radius;
				m_separationStrength = strength;
			}
		}

		void EnemyController::SetChaseStopDistance(float distance) noexcept
		{
			if (IsFiniteNonNegative(distance)) {
				m_chaseStopDistance = distance;
			}
		}

		void EnemyController::SetHoldDistance(float distance) noexcept
		{
			if (IsFiniteNonNegative(distance)) {
				m_holdDistance = distance;
			}
		}

		void EnemyController::SetSearchParameters(float radius, float lookSeconds) noexcept
		{
			if (IsFinitePositive(radius) && IsFiniteNonNegative(lookSeconds)) {
				m_searchRadius = radius;
				m_searchLookSeconds = lookSeconds;
			}
		}

		void EnemyController::SetHearingReactSeconds(float seconds) noexcept
		{
			if (IsFiniteNonNegative(seconds)) {
				m_hearingReactSeconds = seconds;
			}
		}

		void EnemyController::SetThresholds(float search, float discover, float pursuit, float combatEnd) noexcept
		{
			// 捜索に入る値 < 発見の値、戦闘扱いを解く値 < 追跡に移る値 の順を保つ。
			const float maximum = EnemyVision::MaxVisibility;
			if (IsFiniteNonNegative(search) && std::isfinite(discover) && search < discover && discover <= maximum &&
				IsFiniteNonNegative(combatEnd) && std::isfinite(pursuit) && combatEnd < pursuit && pursuit <= maximum) {
				m_searchThreshold = search;
				m_discoverThreshold = discover;
				m_pursuitThreshold = pursuit;
				m_combatEndThreshold = combatEnd;
			}
		}

		void EnemyController::SetSearchVisibility(float level) noexcept
		{
			if (std::isfinite(level)) {
				m_searchVisibility = std::clamp(level, 0.0f, EnemyVision::MaxVisibility);
			}
		}

		void EnemyController::SetDiscoverReactSeconds(float seconds) noexcept
		{
			if (IsFiniteNonNegative(seconds)) {
				m_discoverReactSeconds = seconds;
			}
		}

		void EnemyController::SetCombatHoldSeconds(float seconds) noexcept
		{
			if (IsFiniteNonNegative(seconds)) {
				m_combatHoldSeconds = seconds;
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
			// 発見の反応中に眠れば、戦闘態勢にならない（周りへも伝わらない）。
			m_state = State::Sleep;
			m_wakeUpTimer = 0.0f;
			m_isAiming = false;
			m_isReadyToFire = false;
			m_isHolding = false;
			m_sleepTimer = seconds;
			m_wakeLookPosition = shooterPosition;
			m_searchPoints.clear();
			m_isLooking = false;
			m_hasArrived = false;
			m_isAfterCombat = false;
			m_reactTimer = 0.0f;
			m_lostTimer = 0.0f;
			ResetProgress();
			ClearPath();
			ResetHead();
			m_turnVelocity = 0.0f;
			m_moveSpeed = 0.0f;
			m_inPlaceTurn = InPlaceTurn{};
			if (m_vision) {
				m_vision->SetBlinded(true);
			}
		}

		void EnemyController::ResetSleep() noexcept
		{
			if (m_state == State::Sleep) {
				m_state = State::Patrol;
				ResetProgress();
				ClearPath();
			}
			m_sleepTimer = 0.0f;
			m_wakeUpTimer = 0.0f;
			if (m_vision) {
				m_vision->SetBlinded(false);
			}
		}

		void EnemyController::ResetState() noexcept
		{
			ResetSleep();
			EnterPatrol(false);
			m_hasKnownPosition = false;
			m_reactTimer = 0.0f;
			m_lostTimer = 0.0f;
			m_searchRetargets = 0;
			m_lastSearchReport = SearchReport{};
			ResetHead();
			m_turnVelocity = 0.0f;
			m_moveSpeed = 0.0f;
			m_inPlaceTurn = InPlaceTurn{};
			ApplyVisibilityRates();
		}

		void EnemyController::SetWakeUpSeconds(float seconds) noexcept
		{
			if (IsFiniteNonNegative(seconds)) {
				m_wakeUpSeconds = seconds;
			}
		}

		void EnemyController::SetWakeVisibility(float level) noexcept
		{
			if (std::isfinite(level)) {
				m_wakeVisibility = std::clamp(level, 0.0f, EnemyVision::MaxVisibility);
			}
		}

		void EnemyController::AddAlly(EnemyController* ally)
		{
			if (ally && ally != this) {
				m_allies.push_back(ally);
				m_noticedSleepCounts.push_back(ally->GetSleepCount());
			}
		}

		void EnemyController::SetAlertRadius(float radius) noexcept
		{
			if (IsFiniteNonNegative(radius)) {
				m_alertRadius = radius;
			}
		}

		void EnemyController::ReceiveAlert(const Engine::Vector3& knownPosition) noexcept
		{
			if (!m_transform || !m_vision || m_isHalted ||
				m_state == State::Sleep || m_state == State::Discovered) {
				return;
			}
			m_knownPosition = knownPosition;
			m_hasKnownPosition = true;
			// 伝えられた側からは、さらに伝えない。
			EnterCombat(false);
			ApplyVisibilityRates();
		}

		bool EnemyController::IsSharingSight() const noexcept
		{
			return (m_state == State::Combat || m_state == State::Pursuit) &&
				m_vision && m_vision->CanSeeTarget() && m_vision->HasLastSeenPosition();
		}

		bool EnemyController::FindAllySighting(Engine::Vector3& outPosition) const noexcept
		{
			for (const EnemyController* ally : m_allies) {
				if (ally && ally->IsSharingSight()) {
					outPosition = ally->m_vision->GetLastSeenPosition();
					return true;
				}
			}
			return false;
		}

		Engine::Vector3 EnemyController::GetPosition() const noexcept
		{
			return m_transform ? m_transform->GetPosition() : Engine::Vector3::Zero;
		}

		void EnemyController::WakeUp() noexcept
		{
			// 撃たれた位置の方を向いて確かめる（警戒）。視認係数が0になれば巡回へ戻る。
			m_sleepTimer = 0.0f;
			m_wakeUpTimer = m_wakeUpSeconds;
			m_knownPosition = m_wakeLookPosition;
			m_hasKnownPosition = true;
			EnterCaution(m_returnToNearest);
			if (m_vision) {
				m_vision->SetBlinded(false);
				m_vision->RaiseVisibility(m_wakeVisibility, m_wakeLookPosition);
			}
			ApplyVisibilityRates();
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

		bool EnemyController::SyncKnownPositionFromSight() noexcept
		{
			if (!m_vision->CanSeeTarget() || !m_vision->HasLastSeenPosition()) {
				return false;
			}
			m_knownPosition = m_vision->GetLastSeenPosition();
			m_hasKnownPosition = true;
			return true;
		}

		void EnemyController::UpdateState() noexcept
		{
			const float visibility = m_vision->GetVisibility();
			const bool isSeeing = SyncKnownPositionFromSight();
			// 自分か、戦闘扱いの仲間に見えているか（戦闘態勢の間だけ使う）。
			bool isKnown = isSeeing;
			// 物音と眠った仲間は、巡回・警戒・捜索の間だけ気にする。発見・戦闘態勢の間は目の前の主人公を優先する。
			Engine::Vector3 noticedPosition;
			switch (m_state) {
			case State::Patrol:
			case State::Caution:
				if (visibility >= m_discoverThreshold) {
					EnterDiscovered();
				}
				else if (visibility > m_searchThreshold) {
					// 見えた位置（見えていないのに上がった時は、視界が覚えている位置）を確かめに行く。
					if (!isSeeing && m_vision->HasLastSeenPosition()) {
						m_knownPosition = m_vision->GetLastSeenPosition();
						m_hasKnownPosition = true;
					}
					EnterSearch(m_hasKnownPosition ? m_knownPosition : m_transform->GetPosition(), false);
				}
				else if (NoticeSleepingAlly(noticedPosition) || HearNoise(noticedPosition)) {
					EnterSearch(noticedPosition, true);
				}
				else if (m_state == State::Patrol) {
					if (visibility > 0.0f) {
						if (!isSeeing && m_vision->HasLastSeenPosition()) {
							m_knownPosition = m_vision->GetLastSeenPosition();
							m_hasKnownPosition = true;
						}
						EnterCaution(false);
					}
				}
				else if (visibility <= 0.0f) {
					// 警戒のまま0になった。中断した地点（捜索から落ち着いた時は、いちばん近い地点）から巡回を続ける。
					EnterPatrol(m_returnToNearest);
				}
				break;
			case State::Search:
				if (visibility >= m_discoverThreshold) {
					EnterDiscovered();
				}
				else if (visibility <= m_searchThreshold) {
					EnterCaution(true);
				}
				else if (NoticeSleepingAlly(noticedPosition) || HearNoise(noticedPosition)) {
					// 捜索の途中で気づいた新しい地点へ行き先を変える。立ち止まり直しはしない。
					RetargetSearch(noticedPosition);
				}
				break;
			case State::Discovered:
				// 反応が終わると、UpdateDiscoveredが戦闘態勢へ移す。
				break;
			case State::Combat:
				// 自分には見えていなくても、戦闘扱いの仲間が見えていれば、その位置を知る。
				if (!isSeeing && FindAllySighting(noticedPosition)) {
					m_knownPosition = noticedPosition;
					m_hasKnownPosition = true;
					isKnown = true;
				}
				if (isKnown) {
					// 誰かに見えている間は100のまま。見失ってからの時間も数え直す。
					m_vision->SetVisibility(EnemyVision::MaxVisibility);
					m_lostTimer = 0.0f;
					// 知った位置から離れていれば向かい直す。もう着いているなら、その場で見回して自分の目でも探す。
					if (isSeeing || HorizontalDistance(m_transform->GetPosition(), m_knownPosition) > LostPositionArriveDistance) {
						m_hasArrived = false;
						m_isLooking = false;
					}
				}
				else if (visibility < m_pursuitThreshold) {
					EnterPursuit();
				}
				break;
			case State::Pursuit:
				if (isSeeing) {
					// 戦闘扱いの間に見つけたら、反応なしで戦闘態勢へ戻り、周りへも伝える。
					EnterCombat(true);
				}
				else if (FindAllySighting(noticedPosition)) {
					// 仲間が見つけた。その位置を知って戦闘態勢へ戻る（自分からは伝えない）。
					m_knownPosition = noticedPosition;
					m_hasKnownPosition = true;
					EnterCombat(false);
				}
				else if (visibility < m_combatEndThreshold) {
					EnterSearchAfterCombat();
				}
				else if (HearNoise(noticedPosition)) {
					// 探す位置を音の地点へ変える（視認係数は変えない）。
					if (Engine::Vector3::DistanceSquared(noticedPosition, m_knownPosition) > RetargetMinDistanceSquared) {
						m_hasArrived = false;
						m_isLooking = false;
						m_searchPoints.clear();
						ClearPath();
					}
					m_knownPosition = noticedPosition;
					m_hasKnownPosition = true;
				}
				break;
			case State::Sleep:
				break;
			}
		}

		void EnemyController::ApplyVisibilityRates() noexcept
		{
			if (!m_vision) {
				return;
			}
			float riseMultiplier = 1.0f;
			float decayPerSecond = 0.0f;
			switch (m_state) {
			case State::Patrol:
			case State::Caution:
				riseMultiplier = m_cautionRiseMultiplier;
				decayPerSecond = m_cautionDecay;
				break;
			case State::Search:
				riseMultiplier = m_isAfterCombat ? m_afterCombatRiseMultiplier : m_searchRiseMultiplier;
				// 行き先に着くまでは下がらない（着く前に落ち着いて引き返さないように）。
				decayPerSecond = !m_hasArrived ? 0.0f : (m_isAfterCombat ? m_afterCombatDecay : m_searchDecay);
				break;
			case State::Discovered:
				break;
			case State::Combat:
				// 見失ってしばらくは100のまま。
				decayPerSecond = m_lostTimer < m_combatHoldSeconds ? 0.0f : m_combatDecay;
				break;
			case State::Pursuit:
				decayPerSecond = m_pursuitDecay;
				break;
			case State::Sleep:
				break;
			}
			m_vision->SetVisibilityRates(riseMultiplier, decayPerSecond);
		}

		bool EnemyController::HearNoise(Engine::Vector3& outPosition) const
		{
			return m_transform &&
				Game::Manager::NoiseManager::Instance().FindNearestAudible(m_transform->GetPosition(), outPosition);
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
				ClearPath();
			}
		}

		void EnemyController::UpdateSearch(float deltaTime) noexcept
		{
			m_moveTarget = m_knownPosition;
			const Engine::Vector3 position = m_transform->GetPosition();
			// 物音・眠った仲間に気づいてからしばらくは、立ち止まって行き先の方を向く。
			if (m_reactTimer > 0.0f) {
				m_reactTimer -= deltaTime;
				TurnTowards(m_knownPosition - position, deltaTime);
				return;
			}

			// 見えている間は見回しをやめ、見えた位置へ歩いて確かめに行く（近づくほど視認係数は速く上がる）。
			if (m_vision->CanSeeTarget()) {
				m_hasArrived = false;
				m_isLooking = false;
				m_searchPoints.clear();
				ResetProgress();
				if (HorizontalDistance(position, m_knownPosition) <= m_chaseStopDistance) {
					TurnTowards(m_knownPosition - position, deltaTime);
					return;
				}
				MoveTowards(m_knownPosition, m_patrolSpeed, m_chaseStopDistance, true, false, deltaTime);
				return;
			}

			if (!m_hasArrived) {
				// 行き先まで歩き、着くか壁に阻まれたら、そこで周りを見回す。
				const MoveResult result = MoveTowards(
					m_knownPosition, m_patrolSpeed, LostPositionArriveDistance, true, true, deltaTime);
				if (result != MoveResult::Moving) {
					m_lastSearchReport.HasValue = true;
					m_lastSearchReport.Arrived = result == MoveResult::Arrived;
					m_lastSearchReport.Target = m_knownPosition;
					m_lastSearchReport.EndPosition = m_transform->GetPosition();
					m_lastSearchReport.Retargets = m_searchRetargets;
					m_hasArrived = true;
					BeginLookAround();
				}
				return;
			}
			UpdateLookAround(deltaTime, true);
		}

		void EnemyController::UpdateDiscovered(float deltaTime) noexcept
		{
			// 立ち止まって、見つけた方を向いて反応する。
			if (m_hasKnownPosition) {
				m_moveTarget = m_knownPosition;
				TurnTowards(m_knownPosition - m_transform->GetPosition(), deltaTime);
			}
			m_reactTimer += deltaTime;
			if (m_reactTimer >= m_discoverReactSeconds) {
				// 反応が終わった。戦闘態勢になり、周りへ伝える。
				EnterCombat(true);
			}
		}

		void EnemyController::UpdateCombat(float deltaTime) noexcept
		{
			const Engine::Vector3 position = m_transform->GetPosition();
			if (!m_hasKnownPosition) {
				m_knownPosition = position;
				m_hasKnownPosition = true;
			}

			// EnemyVisionは見えている間、最後に見た位置を主人公の今の位置へ更新し続ける。
			const Engine::Vector3 target = m_knownPosition;
			if (m_vision->CanSeeTarget()) {
				// 主人公が逃げ続けている間は距離が縮まらないこともあるので、阻まれ判定はしない。
				ResetProgress();
				// 射程の内側なら、近づかずに止まって構える（企画書「警備兵の捜索と戦闘態勢」：見えている間は止まって撃つ）。
				// 射程が無い（0）時は、今までどおり、体が触れる手前まで詰めて向き直るだけ。
				const bool shoots = m_holdDistance > m_chaseStopDistance;
				// 止まった後は、少し離れられただけでは歩き出さない（射程の境目で、止まる・歩き出すを繰り返さない）。
				const float stopDistance = shoots ? m_holdDistance * (m_isHolding ? HoldReleaseRatio : 1.0f) : m_chaseStopDistance;
				if (HorizontalDistance(position, target) <= stopDistance) {
					m_isHolding = shoots;
					m_moveTarget = target;
					const bool isFacing = TurnTowards(target - position, deltaTime);
					m_isAiming = shoots;
					m_isReadyToFire = shoots && isFacing;
					return;
				}
				m_isHolding = false;
				MoveTowards(target, m_chaseSpeed, m_chaseStopDistance, false, false, deltaTime);
				return;
			}
			m_isHolding = false;

			// 見失ったら最後に知った位置まで走り、着いたらその場で見回す。壁に阻まれた場合も同じ。
			m_lostTimer += deltaTime;
			if (!m_hasArrived) {
				const MoveResult result = MoveTowards(
					target, m_chaseSpeed, LostPositionArriveDistance, false, true, deltaTime);
				if (result != MoveResult::Moving) {
					m_hasArrived = true;
					StartLook();
				}
				return;
			}
			UpdateLookAround(deltaTime, false);
		}

		void EnemyController::UpdatePursuit(float deltaTime) noexcept
		{
			if (!m_hasArrived) {
				// 最後に知った位置（音を聞いた時は音の地点）まで走る。
				const MoveResult result = MoveTowards(
					m_knownPosition, m_chaseSpeed, LostPositionArriveDistance, false, true, deltaTime);
				if (result != MoveResult::Moving) {
					m_hasArrived = true;
					BeginLookAround();
				}
				return;
			}
			UpdateLookAround(deltaTime, true);
		}

		void EnemyController::UpdateLookAround(float deltaTime, bool visitPoints) noexcept
		{
			const bool hasNextPoint = visitPoints && m_searchIndex < m_searchPoints.size();
			if (m_isLooking) {
				// 体は止めたまま、頭と上半身で片側→反対側→正面と見る。
				m_lookTimer += deltaTime;
				UpdateLookSweep();
				if (m_lookTimer >= m_searchLookSeconds) {
					m_isLooking = false;
					// 見て回る地点が尽きたら、その場で見回し続ける。
					if (!hasNextPoint) {
						StartLook();
					}
				}
				return;
			}
			if (!hasNextPoint) {
				StartLook();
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
			m_hasArrived = false;
			m_isAfterCombat = false;
			m_returnToNearest = false;
			m_isLooking = false;
			m_searchPoints.clear();
			ResetProgress();
			ClearPath();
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

		void EnemyController::EnterCaution(bool returnToNearestWaypoint) noexcept
		{
			m_state = State::Caution;
			m_returnToNearest = returnToNearestWaypoint;
			m_isLooking = false;
			m_searchPoints.clear();
			ResetProgress();
			ClearPath();
		}

		void EnemyController::EnterSearch(const Engine::Vector3& target, bool react) noexcept
		{
			m_state = State::Search;
			m_knownPosition = target;
			m_hasKnownPosition = true;
			m_hasArrived = false;
			m_returnToNearest = true;
			m_reactTimer = react ? m_hearingReactSeconds : 0.0f;
			m_searchRetargets = 0;
			// 記録は直前の捜索1回分だけにする（前に調べた時の記録を、今回の結果と取り違えない）。
			m_lastSearchReport = SearchReport{};
			m_searchPoints.clear();
			m_isLooking = false;
			ResetProgress();
			ClearPath();
			// 確かめに行くと決めた分だけ視認係数を引き上げる（しきい値ちょうどで見失っても、着いてすぐ引き返さない）。
			m_vision->RaiseVisibility(m_searchVisibility);
		}

		void EnemyController::RetargetSearch(const Engine::Vector3& target) noexcept
		{
			// 同じ物音は2フレーム聞こえるので、行き先が実際に変わった時だけ向かい直す。
			if (Engine::Vector3::DistanceSquared(target, m_knownPosition) > RetargetMinDistanceSquared) {
				++m_searchRetargets;
				// 向かい直すので、前の行き先へ着いた時の記録は消す。
				m_lastSearchReport = SearchReport{};
				m_hasArrived = false;
				m_isLooking = false;
				m_searchPoints.clear();
				ClearPath();
			}
			m_knownPosition = target;
			m_hasKnownPosition = true;
			m_vision->RaiseVisibility(m_searchVisibility);
		}

		void EnemyController::EnterDiscovered() noexcept
		{
			m_state = State::Discovered;
			m_reactTimer = 0.0f;
			m_isAfterCombat = false;
			m_returnToNearest = true;
			m_isLooking = false;
			m_searchPoints.clear();
			ResetProgress();
			ClearPath();
			// 見えていないのに発見になった時（隠れる瞬間を見られた時）は、視界が覚えている位置を使う。
			if (m_vision->HasLastSeenPosition()) {
				m_knownPosition = m_vision->GetLastSeenPosition();
				m_hasKnownPosition = true;
			}
			m_vision->SetVisibility(EnemyVision::MaxVisibility);
		}

		void EnemyController::EnterCombat(bool alertAllies) noexcept
		{
			m_state = State::Combat;
			m_lostTimer = 0.0f;
			m_hasArrived = false;
			m_isAfterCombat = false;
			m_returnToNearest = true;
			m_isLooking = false;
			m_searchPoints.clear();
			ResetProgress();
			ClearPath();
			m_vision->SetVisibility(EnemyVision::MaxVisibility);
			if (!alertAllies || !m_hasKnownPosition) {
				return;
			}
			// 半径内の仲間へ、知っている位置ごと伝える。眠っている仲間・止められている仲間は、受け取っても変わらない。
			const Engine::Vector3 position = m_transform->GetPosition();
			for (EnemyController* ally : m_allies) {
				if (ally && HorizontalDistance(ally->GetPosition(), position) <= m_alertRadius) {
					ally->ReceiveAlert(m_knownPosition);
				}
			}
		}

		void EnemyController::EnterPursuit() noexcept
		{
			m_state = State::Pursuit;
			m_isLooking = false;
			m_searchPoints.clear();
			ResetProgress();
			ClearPath();
			// もう最後に知った位置に着いているなら、そこから周りを見て回る。
			if (m_hasArrived) {
				BeginLookAround();
			}
		}

		void EnemyController::EnterSearchAfterCombat() noexcept
		{
			// 見て回っている途中（地点・見回し）はそのまま続け、歩く速さと緩急だけが変わる。
			m_state = State::Search;
			m_isAfterCombat = true;
			m_returnToNearest = true;
			m_reactTimer = 0.0f;
			m_searchRetargets = 0;
			m_lastSearchReport = SearchReport{};
		}

		void EnemyController::BeginLookAround() noexcept
		{
			m_searchIndex = 0;
			m_searchPoints.clear();
			ResetProgress();
			ClearPath();

			// 今いる所から前・左・右へレイを飛ばし、壁の手前までの範囲で見て回る地点を決める。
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
			// まずその場で見回してから、地点を回る。
			StartLook();
		}

		void EnemyController::StartLook() noexcept
		{
			m_isLooking = true;
			m_lookTimer = 0.0f;
			// 1回ごとに、最初に向く側・向く角度・止まって見る秒数を少しずつ変える。乱数は使わず、回数と鬼ごとの値から決める。
			const float sequence = static_cast<float>(m_lookCount) + m_lookSeed;
			++m_lookCount;
			const float angleRatioA = Fraction(sequence * LookSequenceA);
			const float angleRatioB = Fraction(sequence * LookSequenceB);
			const float holdRatio = Fraction(sequence * LookSequenceC);
			m_lookFirstSide = Fraction(sequence * LookSequenceD + 0.25f) < 0.5f ? 1.0f : -1.0f;
			m_lookAngleA = Lerp(LookAngleMin, LookAngleMax, angleRatioA);
			m_lookAngleB = Lerp(LookAngleMin, LookAngleMax, angleRatioB);
			const float holdLimit = m_searchLookSeconds * LookHoldMaxRatio;
			m_lookHoldA = (std::min)(Lerp(LookHoldMin, LookHoldMax, holdRatio), holdLimit);
			m_lookHoldB = (std::min)(Lerp(LookHoldMin, LookHoldMax, Fraction(holdRatio + 0.5f)), holdLimit);
			ResetProgress();
			ClearPath();
		}

		void EnemyController::UpdateLookSweep() noexcept
		{
			if (!(m_searchLookSeconds > 0.0f)) {
				return;
			}
			// 向きを移す時間を、片側へ1・反対側へ2（倍の角度を回る）・正面へ1の割合で分ける。
			const float travel = (std::max)(0.0f, m_searchLookSeconds - m_lookHoldA - m_lookHoldB) * 0.25f;
			const float endHoldA = travel + m_lookHoldA;
			const float endHoldB = endHoldA + travel * 2.0f + m_lookHoldB;
			float moveSeconds = travel;
			if (m_lookTimer < endHoldA) {
				m_lookTarget = m_lookFirstSide * m_lookAngleA;
			}
			else if (m_lookTimer < endHoldB) {
				m_lookTarget = -m_lookFirstSide * m_lookAngleB;
				moveSeconds = travel * 2.0f;
			}
			else {
				m_lookTarget = 0.0f;
			}
			// ばねは、寄せる秒数の約2倍で9割がた着くので、移す時間の半分にする。
			m_lookSmoothSeconds = (std::max)(moveSeconds * 0.5f, LookMinSmoothSeconds);
		}

		void EnemyController::UpdateHead(float deltaTime) noexcept
		{
			m_lookYaw = Engine::Easing::SmoothDamp(m_lookYaw, m_lookTarget, m_lookVelocity, m_lookSmoothSeconds, deltaTime);
			if (m_vision) {
				m_vision->SetLookYaw(m_lookYaw);
			}
		}

		void EnemyController::ResetHead() noexcept
		{
			m_lookYaw = 0.0f;
			m_lookVelocity = 0.0f;
			m_lookTarget = 0.0f;
			if (m_vision) {
				m_vision->SetLookYaw(0.0f);
			}
		}

		void EnemyController::UpdateLookSeed() noexcept
		{
			// 最初の巡回地点の座標から、0〜10の決まった値を作る（鬼ごとに見回しの形がずれ、そろって同じ向きを見ない）。
			if (m_waypoints.empty()) {
				m_lookSeed = 0.0f;
				return;
			}
			const Engine::Vector3& first = m_waypoints.front();
			m_lookSeed = Fraction(std::abs(first.x * 0.0137f + first.z * 0.0291f)) * 10.0f;
		}

		EnemyController::MoveResult EnemyController::MoveTowards(
			const Engine::Vector3& target,
			float speed,
			float arriveDistance,
			bool requireFacing,
			bool checkProgress,
			float deltaTime)
		{
			m_moveTarget = target;
			const Engine::Vector3 position = m_transform->GetPosition();
			const float distance = HorizontalDistance(position, target);
			if (!std::isfinite(distance) || distance <= (std::max)(arriveDistance, DirectionEpsilon)) {
				ClearPath();
				return MoveResult::Arrived;
			}

			// 経路を引く。初めて向かう時・行き先が大きく動いた時・戦闘態勢で一定時間たった時。
			bool needsPlan = !m_hasPathPlan || HorizontalDistance(target, m_pathGoal) > RepathTargetDistance;
			if (m_state == State::Combat) {
				m_repathTimer -= deltaTime;
				needsPlan = needsPlan || m_repathTimer <= 0.0f;
			}
			if (needsPlan) {
				// 行き先が変わったなら、阻まれたかの判定も数え直す（同じ行き先へ引き直しただけなら続ける）。
				if (!m_hasPathPlan || HorizontalDistance(target, m_pathGoal) > RepathTargetDistance) {
					ResetProgress();
				}
				PlanPath(target);
			}
			if (!m_isPathFound) {
				// 行けない所（床の無い所・囲まれた所）。その場で阻まれたことにして、次の行動へ移らせる。
				ClearPath();
				return MoveResult::Blocked;
			}

			// 経路の最後の点は、今の行き先に置き換えてたどる（経路を引いた後に行き先が少し動いても、最後の区間は今の行き先へ向かう）。
			const auto pointAt = [&](std::size_t index) {
				return index + 1 >= m_path.size() ? target : m_path[index];
			};
			const Game::Manager::NavigationManager& navigation = Game::Manager::NavigationManager::Instance();
			const bool hasMesh = navigation.HasMesh();
			// 着いた・過ぎた曲がり角と、先を見る距離の内側まで来ていて次の点までまっすぐ通れる曲がり角は飛ばす（角を丸く回る）。
			// 過ぎたかは、角へ入って来た向きに角を越えたかで見る（体の向きに沿って歩くので、角の点そのものは通らない事がある）。
			while (m_pathIndex + 1 < m_path.size()) {
				const Engine::Vector3& corner = m_path[m_pathIndex];
				const float cornerDistance = HorizontalDistance(position, corner);
				const bool isReached = cornerDistance <= PathCornerReachDistance;
				Engine::Vector3 incoming = corner - (m_pathIndex == 0 ? m_pathStart : m_path[m_pathIndex - 1]);
				incoming.y = 0.0f;
				const float incomingLength = incoming.Length();
				Engine::Vector3 fromCorner = position - corner;
				fromCorner.y = 0.0f;
				const bool isPassed = incomingLength > DirectionEpsilon &&
					fromCorner.Dot(incoming / incomingLength) > PathCornerPassDistance;
				const bool canCut = hasMesh && cornerDistance <= m_pathLookAhead &&
					navigation.GetMesh().IsStraightWalkable(position, pointAt(m_pathIndex + 1));
				if (!isReached && !isPassed && !canCut) {
					break;
				}
				++m_pathIndex;
			}

			// 向かう点：経路を先を見る距離だけたどった点。そこまでまっすぐ通れなければ（丸めると壁際の通れない所へ入る）、曲がり角そのもの。
			bool isAimingCorner = false;
			const Engine::Vector3 aim = ComputeSteeringPoint(position, target, isAimingCorner);
			m_steerPoint = aim;
			Engine::Vector3 toAim = aim - position;
			toAim.y = 0.0f;
			const float aimDistance = toAim.Length();
			const Engine::Vector3 direction = aimDistance > DirectionEpsilon ? toAim / aimDistance : Engine::Vector3::Zero;

			const bool isFacing = TurnTowards(toAim, deltaTime);
			// 歩き出す前は向き直るのを待つ。歩いている途中は、大きく曲がる角でだけ止まって向き直る。
			const bool mustFace = requireFacing &&
				(!m_isWalkingPath || std::abs(m_turnRemainingThisFrame) > PathCornerStopAngle);
			if (mustFace && !isFacing) {
				m_moveSpeed = 0.0f;
				return MoveResult::Moving;
			}

			// 体の向き（このフレームに回した後）。歩く向きは体の向きにする（体の回る速さの上限で、曲がり角は丸くなる。体の向きと進む向きもずれない）。
			const Engine::Vector3 forward = DirectionOf(GetYaw());
			// 速さ：行き先（着いたとみなす所）までの経路の残りが、減速を始める距離より短ければ、ちょうど止まれる速さまで落とす
			// （残りに対して一定の減速。行き過ぎない）。体が向かう点からそれている間は、それている分だけ遅くする（急な角では減速して回る）。
			// 動き出しと速さが変わる時は、加速度の上限で近づける。
			const float remaining = (std::max)(0.0f, GetRemainingPathLength(position, target) - arriveDistance);
			float wantedSpeed = speed;
			if (m_arriveSlowDistance > 0.0f && remaining < m_arriveSlowDistance) {
				wantedSpeed = speed * std::sqrt(remaining / m_arriveSlowDistance);
			}
			wantedSpeed *= (std::max)(0.0f, forward.Dot(direction));
			if (m_moveAcceleration > 0.0f) {
				const float maxChange = m_moveAcceleration * deltaTime;
				m_moveSpeed += std::clamp(wantedSpeed - m_moveSpeed, -maxChange, maxChange);
			}
			else {
				m_moveSpeed = wantedSpeed;
			}
			m_moveSpeed = std::clamp(m_moveSpeed, 0.0f, (std::max)(speed, 0.0f));
			float step = m_moveSpeed * deltaTime;
			m_isWalkingPath = true;

			const bool isLastLeg = m_pathIndex + 1 >= m_path.size();
			if (isLastLeg && remaining <= step) {
				// 行き過ぎないよう、着いたとみなす距離までぴったり進める。
				Engine::Vector3 toTarget = target - position;
				toTarget.y = 0.0f;
				const float length = toTarget.Length();
				Engine::Vector3 arrived = position;
				if (length > DirectionEpsilon) {
					arrived += toTarget / length * (length - arriveDistance);
				}
				// 着く所に仲間が立っていれば、体が触れる手前で止まる（そこで着いたことにする）。
				arrived = KeepAllyGap(position, arrived);
				m_transform->SetPosition(arrived);
				m_hasMovedThisFrame = true;
				m_moveSpeed = 0.0f;
				ClearPath();
				return MoveResult::Arrived;
			}
			// 体の向きへ進む。その一歩が通れない所へ入る時だけ（丸く回ると内側の壁際へ寄る時）、向かう点の方へまっすぐ進む。
			Engine::Vector3 moveDirection = forward;
			if (hasMesh && step > 0.0f) {
				const Engine::Navigation::NavMesh& mesh = navigation.GetMesh();
				if (mesh.IsStraightWalkable(position, position) && !mesh.IsStraightWalkable(position, position + forward * step)) {
					moveDirection = direction;
				}
			}
			if (isAimingCorner && step >= aimDistance && moveDirection.Dot(direction) > 0.999f) {
				// 曲がり角そのものへまっすぐ向かっている時は、角を越えない（越えると、次のフレームに引き返してしまう）。
				step = aimDistance;
				++m_pathIndex;
			}
			Engine::Vector3 current = position + moveDirection * step;
			// 仲間との間隔：近くの仲間から離れる向きへ押す。押した先が通れない所なら、その分は捨てる。
			const Engine::Vector3 separation = ComputeSeparation(position) * deltaTime;
			if (separation.LengthSquared() > 0.0f) {
				const Engine::Vector3 separated = current + separation;
				if (!hasMesh || navigation.GetMesh().IsWalkable(separated) || !navigation.GetMesh().IsWalkable(current)) {
					current = separated;
				}
			}
			current = KeepAllyGap(position, current);
			m_hasMovedThisFrame = HorizontalDistance(current, position) > 0.0f;
			m_transform->SetPosition(current);

			if (!checkProgress) {
				return MoveResult::Moving;
			}
			// 経路の残りの長さが、しばらく縮まらなければ阻まれている（押し戻されて進めない・押し合っている）。
			// 押し戻しは次のColliderManagerで起きるので、前のフレームまでの押し戻しの結果がここで効く。
			const float remainingAfter = GetRemainingPathLength(current, target);
			if (!m_hasBestDistance || remainingAfter < m_bestDistance - StuckMinProgress) {
				m_bestDistance = remainingAfter;
				m_stuckTimer = 0.0f;
				m_hasBestDistance = true;
				return MoveResult::Moving;
			}
			m_stuckTimer += deltaTime;
			if (m_stuckTimer >= StuckSeconds) {
				ClearPath();
				return MoveResult::Blocked;
			}
			return MoveResult::Moving;
		}

		void EnemyController::ResetProgress() noexcept
		{
			m_hasBestDistance = false;
			m_bestDistance = 0.0f;
			m_stuckTimer = 0.0f;
		}

		void EnemyController::ClearPath() noexcept
		{
			m_path.clear();
			m_pathIndex = 0;
			m_hasPathPlan = false;
			m_isPathFound = false;
			m_isWalkingPath = false;
			m_repathTimer = 0.0f;
		}

		bool EnemyController::PlanPath(const Engine::Vector3& target)
		{
			m_hasPathPlan = true;
			m_pathGoal = target;
			m_pathStart = m_transform->GetPosition();
			m_pathIndex = 0;
			m_repathTimer = CombatRepathSeconds;
			++m_pathPlanCount;
			const Game::Manager::NavigationManager& navigation = Game::Manager::NavigationManager::Instance();
			if (!navigation.HasMesh()) {
				// メッシュが無い（組み立てていないSceneなど）時は、まっすぐ向かって押し戻しに任せる。
				m_path.assign(1, target);
				m_isPathFound = true;
				return true;
			}
			m_isPathFound = navigation.FindPath(m_transform->GetPosition(), target, m_path);
			if (m_isPathFound) {
				WidenPathCorners(m_transform->GetPosition());
			}
			if (m_isPathFound && HorizontalDistance(m_path.back(), target) > PathGoalSnapEpsilon) {
				// 行き先が通れない所（壁際・物の中）にあり、終点が手前へ寄せられた。寄せた点まで経路で行き、
				// 最後は行き先へまっすぐ向かう（着けなければ、押し戻されて阻まれる）。
				m_path.push_back(target);
			}
			return m_isPathFound;
		}

		void EnemyController::WidenPathCorners(const Engine::Vector3& start)
		{
			const Game::Manager::NavigationManager& navigation = Game::Manager::NavigationManager::Instance();
			if (!navigation.HasMesh() || m_path.size() < 2 || !(m_pathLookAhead > 0.0f)) {
				return;
			}
			const Engine::Navigation::NavMesh& mesh = navigation.GetMesh();
			const float clearance = m_pathLookAhead * CornerClearanceRatio;
			const auto flatDirection = [](const Engine::Vector3& from, const Engine::Vector3& to) {
				Engine::Vector3 direction = to - from;
				direction.y = 0.0f;
				const float length = direction.Length();
				return length > DirectionEpsilon ? direction / length : Engine::Vector3::Zero;
			};
			// 最後の点（行き先）は動かさない。曲がり角ごとに、入る向きと出る向きの差（曲がる外側）へずらし、
			// ずらした点と前後の区間が通れる時だけ採る（通れなければ半分だけずらす。それも駄目ならそのまま）。
			Engine::Vector3 previous = start;
			for (std::size_t index = 0; index + 1 < m_path.size(); ++index) {
				const Engine::Vector3 corner = m_path[index];
				const Engine::Vector3& next = m_path[index + 1];
				Engine::Vector3 outward = flatDirection(previous, corner) - flatDirection(corner, next);
				const float length = outward.Length();
				if (length > 1.0e-3f) {
					outward /= length;
					for (const float scale : { 1.0f, 0.5f }) {
						const Engine::Vector3 moved = corner + outward * (clearance * scale);
						if (mesh.IsWalkable(moved) && mesh.IsStraightWalkable(previous, moved) && mesh.IsStraightWalkable(moved, next)) {
							m_path[index] = moved;
							break;
						}
					}
				}
				previous = m_path[index];
			}
		}

		Engine::Vector3 EnemyController::ComputeSteeringPoint(
			const Engine::Vector3& position, const Engine::Vector3& target, bool& outIsCorner) const
		{
			outIsCorner = false;
			const auto pointAt = [&](std::size_t index) {
				return index + 1 >= m_path.size() ? target : m_path[index];
			};
			if (m_path.empty()) {
				return target;
			}
			if (!(m_pathLookAhead > 0.0f)) {
				// 先を見ない時は、曲がり角そのもの（最後の区間なら行き先）へ向かう。
				outIsCorner = m_pathIndex + 1 < m_path.size();
				return pointAt(m_pathIndex);
			}
			// 自分の位置から経路をdistanceだけたどった点。
			const auto pointAlong = [&](float distance) {
				float left = distance;
				Engine::Vector3 previous = position;
				Engine::Vector3 point = pointAt(m_pathIndex);
				for (std::size_t index = m_pathIndex; index < m_path.size(); ++index) {
					point = pointAt(index);
					const float length = HorizontalDistance(previous, point);
					if (length >= left) {
						Engine::Vector3 toPoint = point - previous;
						toPoint.y = 0.0f;
						return length > DirectionEpsilon ? previous + toPoint / length * left : point;
					}
					left -= length;
					previous = point;
				}
				return point;
			};
			// 次の曲がり角より手前の点（1本目の区間の上）なら、そのまま向かう。曲がり角の先の点なら、そこまでまっすぐ通れる時だけ向かう。
			// 通れなければ、先を見る距離を段階的に縮めて探し（角に近づくほど、狙う点が角へ寄って来る）、どれも駄目なら曲がり角そのもの。
			const Engine::Vector3 corner = pointAt(m_pathIndex);
			const bool isLastLeg = m_pathIndex + 1 >= m_path.size();
			const float cornerDistance = HorizontalDistance(position, corner);
			const Game::Manager::NavigationManager& navigation = Game::Manager::NavigationManager::Instance();
			for (const float ratio : LookAheadRatios) {
				const float distance = m_pathLookAhead * ratio;
				const Engine::Vector3 point = pointAlong(distance);
				if (isLastLeg || cornerDistance >= distance || !navigation.HasMesh() ||
					navigation.GetMesh().IsStraightWalkable(position, point)) {
					return point;
				}
			}
			outIsCorner = true;
			return corner;
		}

		Engine::Vector3 EnemyController::ComputeSeparation(const Engine::Vector3& position) const noexcept
		{
			if (!(m_separationRadius > 0.0f) || !(m_separationStrength > 0.0f)) {
				return Engine::Vector3::Zero;
			}
			// 半径の内側の仲間から離れる向きを、近いほど強く足す（眠っている・止められている仲間も、体があるので避ける）。
			Engine::Vector3 push = Engine::Vector3::Zero;
			for (const EnemyController* ally : m_allies) {
				if (!ally) {
					continue;
				}
				Engine::Vector3 away = position - ally->GetPosition();
				away.y = 0.0f;
				const float distance = away.Length();
				if (distance >= m_separationRadius) {
					continue;
				}
				// ちょうど同じ位置なら、自分の右へ離れる。
				away = distance > DirectionEpsilon ? away / distance : DirectionOf(GetYaw() + Engine::PI * 0.5f);
				push += away * (1.0f - distance / m_separationRadius);
			}
			const float length = push.Length();
			if (length > 1.0f) {
				push /= length;
			}
			return push * m_separationStrength;
		}

		Engine::Vector3 EnemyController::KeepAllyGap(const Engine::Vector3& position, const Engine::Vector3& next) const noexcept
		{
			if (!(m_separationRadius > 0.0f) || !(m_separationStrength > 0.0f)) {
				return next;
			}
			// 体が触れる距離より近くなる仲間へは、近づく向きの成分を消す（横へは滑れるので、すれ違える）。鬼どうしには当たり判定が無いので、ここで重ならないようにする。
			Engine::Vector3 move = next - position;
			move.y = 0.0f;
			for (const EnemyController* ally : m_allies) {
				if (!ally) {
					continue;
				}
				const Engine::Vector3 allyPosition = ally->GetPosition();
				if (HorizontalDistance(position + move, allyPosition) >= AllyContactDistance) {
					continue;
				}
				Engine::Vector3 away = position - allyPosition;
				away.y = 0.0f;
				const float distance = away.Length();
				if (distance <= DirectionEpsilon) {
					continue;
				}
				away /= distance;
				const float approach = -move.Dot(away);
				if (approach > 0.0f) {
					move += away * approach;
				}
			}
			return Engine::Vector3(position.x + move.x, next.y, position.z + move.z);
		}

		float EnemyController::GetRemainingPathLength(const Engine::Vector3& position, const Engine::Vector3& target) const noexcept
		{
			if (m_path.empty()) {
				return HorizontalDistance(position, target);
			}
			float length = 0.0f;
			Engine::Vector3 previous = position;
			for (std::size_t index = m_pathIndex; index < m_path.size(); ++index) {
				const Engine::Vector3& point = index + 1 >= m_path.size() ? target : m_path[index];
				length += HorizontalDistance(previous, point);
				previous = point;
			}
			return length;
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
			m_hasTurnedThisFrame = true;

			float turnStep = 0.0f;
			if (!(m_turnSmoothSeconds > 0.0f)) {
				// 緩急なし。上限の速さのまま回る。
				const float maxStep = m_turnSpeed * deltaTime;
				turnStep = std::clamp(yawDelta, -maxStep, maxStep);
				m_turnVelocity = turnStep / deltaTime;
			}
			else {
				// 止まった所から加速し、上限の速さで回り、行き先の手前で減速して止まる（台形の速さ）。
				// 減速は、今の残りからちょうど止まれる速さ sqrt(2 × 加速度 × 残り) を超えないようにする。
				const float acceleration = m_turnSpeed / m_turnSmoothSeconds;
				const float remaining = std::abs(yawDelta);
				const float direction = yawDelta < 0.0f ? -1.0f : 1.0f;
				const float wantedSpeed = (std::min)(m_turnSpeed, std::sqrt(2.0f * acceleration * remaining));
				const float wantedVelocity = direction * wantedSpeed;
				const bool isSameDirection = m_turnVelocity * direction > 0.0f;
				if (isSameDirection && std::abs(m_turnVelocity) > wantedSpeed) {
					// 速すぎる。止まれる速さまで落とす。
					m_turnVelocity = wantedVelocity;
				}
				else {
					const float maxChange = acceleration * deltaTime;
					m_turnVelocity += std::clamp(wantedVelocity - m_turnVelocity, -maxChange, maxChange);
				}
				turnStep = m_turnVelocity * deltaTime;
				// 行き過ぎない。着いたら止める。
				if (turnStep * direction >= remaining) {
					turnStep = yawDelta;
					m_turnVelocity = 0.0f;
				}
			}
			const float remainingAfter = yawDelta - turnStep;
			if (std::abs(remainingAfter) <= TurnSettleAngle) {
				m_turnVelocity = 0.0f;
			}
			m_turnStepThisFrame += turnStep;
			m_turnRemainingThisFrame = remainingAfter;
			if (turnStep != 0.0f) {
				m_transform->SetRotation(Engine::Quaternion::CreateFromYawPitchRoll(
					DirectX::XMScalarModAngle(currentYaw + turnStep), 0.0f, 0.0f));
			}

			// 頭は体より先に、行き先の方を向く（体が追い付くと残りが0になり、頭も正面へ戻る）。
			m_lookTarget = std::clamp(remainingAfter, -HeadLeadMaxAngle, HeadLeadMaxAngle);
			m_lookSmoothSeconds = HeadLeadSmoothSeconds;
			return std::abs(remainingAfter) <= FacingTolerance;
		}

		void EnemyController::FaceDirectionImmediately(const Engine::Vector3& direction) noexcept
		{
			const Engine::Vector3 flat(direction.x, 0.0f, direction.z);
			if (flat.LengthSquared() <= DirectionEpsilon) {
				return;
			}
			m_transform->SetRotation(
				Engine::Quaternion::CreateFromYawPitchRoll(YawOf(flat), 0.0f, 0.0f));
			m_turnVelocity = 0.0f;
			m_inPlaceTurn = InPlaceTurn{};
		}

		void EnemyController::UpdateInPlaceTurn() noexcept
		{
			// 歩かずに体を回したフレームだけが、その場の向き替え。行き先を向いていて回らなかった・歩いた（向きを変えながら歩き出した）フレームで終わる。
			// 向き終えた後も、向きの計算の誤差で、ごくわずかに回し続けるフレームがある。それは回っていない扱いにする
			// （そうしないと、向き終えた後も向き替えが続き、次の向き替えまで1回として数えてしまう）。
			const bool isTurningInPlace = m_hasTurnedThisFrame && !m_hasMovedThisFrame &&
				(std::abs(m_turnStepThisFrame) > InPlaceTurnEpsilon || std::abs(m_turnRemainingThisFrame) > InPlaceTurnEpsilon);
			if (!isTurningInPlace) {
				m_inPlaceTurn = InPlaceTurn{};
				return;
			}
			// 回り始めと、行き先が反対の側へ移って回る向きが変わった時は、そこから数え直す。
			const float total = m_inPlaceTurn.TurnedAngle + m_turnStepThisFrame + m_turnRemainingThisFrame;
			const bool isReversed = m_inPlaceTurn.IsTurning && total * m_inPlaceTurn.TotalAngle < 0.0f;
			if (!m_inPlaceTurn.IsTurning || isReversed) {
				m_inPlaceTurn.IsTurning = true;
				m_inPlaceTurn.TurnedAngle = 0.0f;
			}
			m_inPlaceTurn.TurnedAngle += m_turnStepThisFrame;
			m_inPlaceTurn.TotalAngle = m_inPlaceTurn.TurnedAngle + m_turnRemainingThisFrame;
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

		void EnemyController::OnDrawGizmos()
		{
			// 向かっている目標（白）と、見て回る地点（水色）を床の上に丸で示し、今の経路の残り（橙）を線で結ぶ。
			if (!m_transform) {
				return;
			}
			const Engine::Vector3 lift(0.0f, 2.0f, 0.0f);
			if (m_hasPathPlan && m_isPathFound) {
				Engine::Vector3 previous = m_transform->GetPosition();
				for (std::size_t index = m_pathIndex; index < m_path.size(); ++index) {
					const Engine::Vector3& point = index + 1 >= m_path.size() ? m_moveTarget : m_path[index];
					Engine::Editor::Gizmos::Line(previous + lift, point + lift, PathColor);
					previous = point;
				}
				// 経路の先の、このフレームに向かった点（角を丸く回る時は、角より先の点になる）。
				Engine::Editor::Gizmos::Marker(m_steerPoint + lift, PathColor, MarkerRadius * 0.6f);
			}
			// 仲間から離れる半径（仲間が入ると押し合う）。
			if (m_separationRadius > 0.0f && m_separationStrength > 0.0f) {
				Engine::Editor::Gizmos::CircleXZ(m_transform->GetPosition() + lift, m_separationRadius, SeparationColor, 24);
			}
			if (m_state == State::Search || m_state == State::Pursuit) {
				for (const Engine::Vector3& point : m_searchPoints) {
					Engine::Editor::Gizmos::Marker(point + lift, SearchPointColor, MarkerRadius);
				}
			}
			Engine::Editor::Gizmos::Marker(m_moveTarget + lift, MoveTargetColor, MarkerRadius);
		}

		void EnemyController::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			using Engine::Editor::ReflectFloat;
			ReflectFloat(visitor, "patrolSpeed", "歩く速さ（巡回・捜索）", m_patrolSpeed, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetPatrolSpeed(value); });
			ReflectFloat(visitor, "chaseSpeed", "走る速さ（戦闘態勢・追跡）", m_chaseSpeed, { 0.0f, 300.0f, "%.1f" }, [this](float value) { SetChaseSpeed(value); });
			Engine::Editor::ReflectAngle(visitor, "turnSpeed", "向きを変える速さの上限（度/秒）", m_turnSpeed, 10.0f, 1440.0f, [this](float value) { SetTurnSpeed(value); });
			ReflectFloat(visitor, "turnSmoothSeconds", "向きを変える時に上限まで加速する秒数", m_turnSmoothSeconds, { 0.0f, 1.0f, "%.2f" }, [this](float value) { SetTurnSmoothSeconds(value); });
			ReflectFloat(visitor, "waitSeconds", "巡回地点で立ち止まる秒数", m_waitSeconds, { 0.0f, 10.0f, "%.2f" }, [this](float value) { SetWaitSeconds(value); });
			ReflectFloat(visitor, "chaseStopDistance", "戦闘態勢で止まる距離", m_chaseStopDistance, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetChaseStopDistance(value); });
			ReflectFloat(visitor, "wakeUpSeconds", "眠りから覚めて起き上がる秒数", m_wakeUpSeconds, { 0.0f, 5.0f, "%.2f" }, [this](float value) { SetWakeUpSeconds(value); });
			ReflectFloat(visitor, "holdDistance", "射撃を始める距離（射程。0なら撃たない）", m_holdDistance, { 0.0f, 1000.0f, "%.0f" }, [this](float value) { SetHoldDistance(value); });
			// 歩き方（ステアリング）。
			ReflectFloat(visitor, "pathLookAhead", "経路の先を見る距離（角を丸く回る）", m_pathLookAhead, { 0.0f, 150.0f, "%.1f" }, [this](float value) { SetPathLookAhead(value); });
			ReflectFloat(visitor, "moveAcceleration", "歩く・走る速さを変える加速度（0で一瞬）", m_moveAcceleration, { 0.0f, 2000.0f, "%.0f" }, [this](float value) { SetMoveAcceleration(value); });
			ReflectFloat(visitor, "arriveSlowDistance", "行き先の手前で減速を始める距離（0で減速しない）", m_arriveSlowDistance, { 0.0f, 300.0f, "%.1f" }, [this](float value) { SetArriveSlowDistance(value); });
			ReflectFloat(visitor, "separationRadius", "仲間から離れる半径", m_separationRadius, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetSeparation(value, m_separationStrength); });
			ReflectFloat(visitor, "separationStrength", "仲間から離れる速さの上限（0で離れない）", m_separationStrength, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetSeparation(m_separationRadius, value); });
			float searchRadius = m_searchRadius;
			float searchLookSeconds = m_searchLookSeconds;
			bool changed = visitor.Float("searchRadius", "捜索で見て回る範囲", searchRadius, { 0.0f, 600.0f, "%.0f" });
			changed |= visitor.Float("searchLookSeconds", "1回の見回しの秒数（片側→反対側→正面）", searchLookSeconds, { 0.0f, 10.0f, "%.2f" });
			if (changed) {
				SetSearchParameters(searchRadius, searchLookSeconds);
			}
			ReflectFloat(visitor, "hearingReactSeconds", "物音で立ち止まる秒数", m_hearingReactSeconds, { 0.0f, 5.0f, "%.2f" }, [this](float value) { SetHearingReactSeconds(value); });
			ReflectFloat(visitor, "wakeVisibility", "起きた時の視認係数", m_wakeVisibility, { 0.0f, 100.0f, "%.0f" }, [this](float value) { SetWakeVisibility(value); });

			// 視認係数のしきい値。順が崩れる組み合わせ（捜索 >= 発見 など）は受け付けない。
			float searchThreshold = m_searchThreshold;
			float discoverThreshold = m_discoverThreshold;
			float pursuitThreshold = m_pursuitThreshold;
			float combatEndThreshold = m_combatEndThreshold;
			changed = visitor.Float("searchThreshold", "捜索に入る視認係数（これを超える）", searchThreshold, { 0.0f, 100.0f, "%.0f" });
			changed |= visitor.Float("discoverThreshold", "発見になる視認係数", discoverThreshold, { 0.0f, 100.0f, "%.0f" });
			changed |= visitor.Float("pursuitThreshold", "追跡に移る視認係数（これを下回る）", pursuitThreshold, { 0.0f, 100.0f, "%.0f" });
			changed |= visitor.Float("combatEndThreshold", "戦闘扱いを解く視認係数（これを下回る）", combatEndThreshold, { 0.0f, 100.0f, "%.0f" });
			if (changed) {
				SetThresholds(searchThreshold, discoverThreshold, pursuitThreshold, combatEndThreshold);
			}
			ReflectFloat(visitor, "searchVisibility", "捜索に入った時に引き上げる視認係数", m_searchVisibility, { 0.0f, 100.0f, "%.0f" }, [this](float value) { SetSearchVisibility(value); });
			ReflectFloat(visitor, "discoverReactSeconds", "発見で反応する秒数", m_discoverReactSeconds, { 0.0f, 5.0f, "%.2f" }, [this](float value) { SetDiscoverReactSeconds(value); });
			ReflectFloat(visitor, "combatHoldSeconds", "見失っても100のままの秒数", m_combatHoldSeconds, { 0.0f, 30.0f, "%.1f" }, [this](float value) { SetCombatHoldSeconds(value); });
			ReflectFloat(visitor, "alertRadius", "戦闘態勢を仲間へ伝える半径", m_alertRadius, { 0.0f, 3000.0f, "%.0f" }, [this](float value) { SetAlertRadius(value); });

			// 状態ごとの緩急。上がる倍率と、見えていない間に1秒で下がる量。
			visitor.Float("cautionRiseMultiplier", "上がる倍率（巡回・警戒）", m_cautionRiseMultiplier, { 0.0f, 5.0f, "%.2f" });
			visitor.Float("searchRiseMultiplier", "上がる倍率（捜索）", m_searchRiseMultiplier, { 0.0f, 5.0f, "%.2f" });
			visitor.Float("afterCombatRiseMultiplier", "上がる倍率（戦闘明けの捜索）", m_afterCombatRiseMultiplier, { 0.0f, 5.0f, "%.2f" });
			visitor.Float("cautionDecay", "毎秒下がる量（警戒）", m_cautionDecay, { 0.0f, 100.0f, "%.1f" });
			visitor.Float("searchDecay", "毎秒下がる量（捜索・着いた後）", m_searchDecay, { 0.0f, 100.0f, "%.1f" });
			visitor.Float("combatDecay", "毎秒下がる量（戦闘態勢）", m_combatDecay, { 0.0f, 100.0f, "%.1f" });
			visitor.Float("pursuitDecay", "毎秒下がる量（追跡）", m_pursuitDecay, { 0.0f, 100.0f, "%.1f" });
			visitor.Float("afterCombatDecay", "毎秒下がる量（戦闘明けの捜索）", m_afterCombatDecay, { 0.0f, 100.0f, "%.1f" });

			visitor.SetScope(Engine::Editor::PropertyScope::Instance);
			std::vector<Engine::Vector3> waypoints = m_waypoints;
			if (visitor.WorldPoints("waypoints", "巡回路", waypoints)) {
				// もう動き出している（プレイの途中で止めてエディタで変えた）なら、今いる所から続けられるよう巡回路だけを替える。
				if (m_hasStarted) {
					ReplaceRoute(std::move(waypoints));
				}
				else {
					SetWaypoints(std::move(waypoints));
				}
			}
		}

		void EnemyController::ReplaceRoute(std::vector<Engine::Vector3> waypoints)
		{
			m_waypoints = std::move(waypoints);
			// 向かっていた地点が消えた時は、巡回路の中へ収める。
			if (m_waypoints.empty()) {
				m_targetIndex = 0;
			}
			else if (m_targetIndex >= m_waypoints.size()) {
				m_targetIndex = m_waypoints.size() - 1;
			}
			ResetProgress();
			ClearPath();
		}

		void EnemyController::SetWaypoints(std::vector<Engine::Vector3> waypoints)
		{
			// 眠っていたら起こしてから巡回をやり直す（視界を塞いだまま歩き出さない）。
			ResetSleep();
			m_waypoints = std::move(waypoints);
			// Initと同じく、最初の地点に立ち、次の地点を向いた状態から巡回をやり直す。
			if (m_transform && !m_waypoints.empty()) {
				m_transform->SetPosition(m_waypoints[0]);
				if (m_waypoints.size() >= 2) {
					FaceDirectionImmediately(m_waypoints[1] - m_waypoints[0]);
				}
				m_baseHeight = m_transform->GetPosition().y;
			}
			EnterPatrol(false);
			m_targetIndex = m_waypoints.size() >= 2 ? 1 : 0;
			m_moveSpeed = 0.0f;
			UpdateLookSeed();
			ResetHead();
		}
	} // namespace Component
} // namespace Game
