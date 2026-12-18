//! @file EnemyController.cpp
//! @brief EnemyControllerコンポーネントの実装（状態の移り変わり・巡回・捜索・見回し・眠り・声・調整値）

#include "EnemyController.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <utility>

#include "EnemyControllerDetail.h"
#include "../EnemyVision/EnemyVision.h"
#include "../../Manager/NavigationManager/NavigationManager.h"
#include "../../Manager/CalloutManager/CalloutManager.h"
#include "../../Manager/NoiseManager/NoiseManager.h"
#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/Collider/CapsuleCollider/CapsuleCollider.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/Gizmos/Gizmos.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/AudioManager/AudioManager.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../../Engine/Utility/Easing.h"
#include "../../Prefab/PrefabSettings.h"

namespace Game {
	namespace Component {
		using namespace EnemyDetail;

		namespace {
			//! これより短い向きは0とみなす。
			constexpr float DirectionEpsilon = 1.0e-6f;
			//! 行き先がこれより動いた時だけ、行き先を変えた回数に数える（同じ物音は2フレーム聞こえる）。距離の2乗。
			constexpr float RetargetMinDistanceSquared = 1.0f;

			//! 見て回る向き（見回しを始めた時の正面から、前・左・右）。
			constexpr std::array<float, 3> SearchYawOffsets = { 0.0f, -Engine::PI * 0.5f, Engine::PI * 0.5f };
			//! 見て回る地点は壁からこの距離だけ手前にする。
			constexpr float SearchWallMargin = 30.0f;
			//! これより近い地点しか取れない向きは調べない。
			constexpr float SearchMinDistance = 30.0f;
			//! 壁を調べるレイの高さ（足元から）。Playerの胴と同じくらいの高さで通れるかを見る。
			constexpr float SearchRayHeight = Prefab::PlayerChestHeight;
			//! 見て回る地点を決める時に、レイを遮る物（壁）。
			constexpr Engine::LayerMask SearchBlockMask =
				Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall);
			//! 見回しで向ける角度の下限。
			//! @detail 見回しでは、体を止めたまま頭と上半身で、片側→反対側→正面と向ける。
			//! 向ける角度と止まって見る秒数は、1回ごとにLookAngleMin〜LookAngleMax・LookHoldMin〜LookHoldMaxの範囲で変える。
			constexpr float LookAngleMin = Engine::PI * 40.0f / 180.0f;
			constexpr float LookAngleMax = Engine::PI * 65.0f / 180.0f;	//!< 見回しで向ける角度の上限
			constexpr float LookHoldMin = 0.4f;								//!< 見回しで止まって見る秒数の下限
			constexpr float LookHoldMax = 0.9f;								//!< 見回しで止まって見る秒数の上限
			//! 止まって見る秒数は、それぞれ見回し1回の長さのこの割合まで（短い見回しでも、向きを移す時間を残す）。
			constexpr float LookHoldMaxRatio = 0.35f;
			//! 見回しの形を決める、黄金比などの端数（回数を掛けて端数を取ると、0〜1にむらなく散る）。片側へ向く角度に使う。
			constexpr float LookSequenceA = 0.6180340f;
			constexpr float LookSequenceB = 0.7548777f;	//!< 反対側へ向く角度に使う端数
			constexpr float LookSequenceC = 0.5698403f;	//!< 止まって見る秒数に使う端数
			constexpr float LookSequenceD = 0.4142136f;	//!< 最初に向く側に使う端数
			//! 何もしていない時に、頭を正面へ戻す秒数（ばねでだいたい追い付くまで）。
			constexpr float LookReturnSmoothSeconds = 0.2f;
			constexpr float LookMinSmoothSeconds = 0.05f;	//!< 頭を寄せる秒数の下限
			//! 眠った仲間へ視線を通す高さ（足元から）。体の真ん中あたり。
			constexpr float SleepingAllySightHeight = Prefab::PlayerChestHeight;
			//! 眠った仲間を調べに行く時は、体に触れる手前（自分の側へこの距離）を目指す。
			constexpr float SleepingAllyInspectOffset = 40.0f;

			//! デバッグ表示の目印の半径。
			constexpr float MarkerRadius = 6.0f;
			//! 見て回る地点の色（水色）。
			constexpr ImU32 SearchPointColor = IM_COL32(120, 200, 255, 230);
			//! 推定の範囲（たぶんこの辺り）の円と中心の色。出どころが自分の目なら赤。
			constexpr ImU32 MemorySightColor = IM_COL32(255, 90, 90, 220);
			//! 推定の範囲の円と中心の色。出どころが仲間の声なら橙。
			constexpr ImU32 MemoryCalloutColor = IM_COL32(255, 170, 60, 220);
			//! 推定の範囲の円と中心の色。それ以外（物音など）は黄。
			constexpr ImU32 MemoryOtherColor = IM_COL32(240, 230, 90, 200);
			//! 今の行動の文字を出す高さ（足元から。頭上の状態の印より上）。
			constexpr float ActivityTextHeight = 135.0f;
			//! 今の行動の文字の色。
			constexpr ImU32 ActivityTextColor = IM_COL32(255, 235, 160, 255);

			//----------------------------------------------------------------------------
			//! 水平の向きのヨーを返す。
			//! @param [in] direction 向き
			//! @return ヨー（ラジアン。+Zを0、+Xの側へ正）
			//----------------------------------------------------------------------------
			float YawOf(const Engine::Vector3& direction) noexcept
			{
				return std::atan2(direction.x, direction.z);
			}

			//----------------------------------------------------------------------------
			//! ヨーから、長さ1の水平の向きを返す。
			//! @param [in] yaw ヨー（ラジアン。+Zを0、+Xの側へ正）
			//! @return 長さ1の水平の向き
			//----------------------------------------------------------------------------
			Engine::Vector3 DirectionOf(float yaw) noexcept
			{
				return Engine::Vector3(std::sin(yaw), 0.0f, std::cos(yaw));
			}

			//----------------------------------------------------------------------------
			//! 値が有限で、0より大きいかを調べる。
			//! @param [in] value 調べる値
			//! @retval true  有限で0より大きい
			//! @retval false 0以下か、有限でない
			//----------------------------------------------------------------------------
			bool IsFinitePositive(float value) noexcept
			{
				return std::isfinite(value) && value > 0.0f;
			}

			//----------------------------------------------------------------------------
			//! 値が有限で、0以上かを調べる。
			//! @param [in] value 調べる値
			//! @retval true  有限で0以上
			//! @retval false 負か、有限でない
			//----------------------------------------------------------------------------
			bool IsFiniteNonNegative(float value) noexcept
			{
				return std::isfinite(value) && value >= 0.0f;
			}

			//----------------------------------------------------------------------------
			//! 値の小数部分を返す。
			//! @param [in] value 値
			//! @return 小数部分（0以上1未満）
			//----------------------------------------------------------------------------
			float Fraction(float value) noexcept
			{
				return value - std::floor(value);
			}

			//----------------------------------------------------------------------------
			//! fromからtoへ、ratioの割合で直線に補間する。
			//! @param [in] from  ratioが0の時の値
			//! @param [in] to    ratioが1の時の値
			//! @param [in] ratio 割合
			//! @return 補間した値
			//----------------------------------------------------------------------------
			float Lerp(float from, float to, float ratio) noexcept
			{
				return from + (to - from) * ratio;
			}
		}

		//----------------------------------------------------------------------------
		//! 巡回路を受け取って作る。
		//! @detail 同じGameObjectへEnemyVisionを先に追加しておく（Initで探す）。
		//----------------------------------------------------------------------------
		EnemyController::EnemyController(std::vector<Engine::Vector3> waypoints) noexcept
			: m_waypoints(std::move(waypoints))
		{
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのComponentを探し、最初の地点に立って次の地点を向いた状態から巡回を始める。
		//! @detail TransformかEnemyVisionが無ければ、エラーを出してこのコンポーネントを止める。
		//! 戦闘態勢・追跡のビヘイビアツリーをまだ組み立てていなければ組み立て、倒れる音を読む。
		//----------------------------------------------------------------------------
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
				m_mover.FaceImmediately(m_waypoints[1] - m_waypoints[0]);
			}
			if (m_transform) {
				m_baseHeight = m_transform->GetPosition().y;
			}
			m_targetIndex = m_waypoints.size() >= 2 ? 1 : 0;
			m_state = State::Patrol;
			if (!m_combatTree.HasRoot()) {
				BuildCombatTree();
			}
			m_mover.ResetProgress();
			m_mover.ClearPath();
			UpdateLookSeed();
			ResetHead();
			ApplyVisibilityRates();
			LoadCollapseSound();
			m_collapseSoundCount = m_sleepCount;
		}

		//----------------------------------------------------------------------------
		//! 状態を決め、今の状態の動きをする（眠っている・起き上がっている間は動かない）。
		//! @detail 止められている間と、TransformかEnemyVisionが無い間は何もしない。
		//! 状態は前フレームのLateUpdateで確定した視認係数から決め、最後に今の状態の緩急をEnemyVisionへ渡す。
		//----------------------------------------------------------------------------
		void EnemyController::Update(float deltaTime)
		{
			if (!m_transform || !m_vision) {
				ResolveComponents();
			}
			if (!m_transform || !m_vision || m_isHalted || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			m_hasStarted = true;
			// 眠った後の最初のUpdateから、倒れる音の時刻を数え始める（Sleepはnoexceptなので、そこでは鳴らさない）。
			// 倒れるモーションは、眠ったフレームのLateUpdateで頭から再生され、次のフレームから進む（CharacterFigure）ので、
			// ここで数える秒数と、モーションの再生位置が合う。
			if (m_sleepCount > m_collapseSoundCount) {
				m_collapseSoundCount = m_sleepCount;
				m_collapseStage = CollapseStage::Knee;
				m_collapseElapsed = 0.0f;
			}
			UpdateCollapseSound(deltaTime);
			// このフレームに体を回した角度と、位置を動かしたかは、毎フレーム数え直す。
			m_mover.BeginFrame();
			// 構えているか・撃ってよいかも、毎フレーム決め直す（戦闘態勢で、見えていて、射程の内側で止まっている間だけ）。
			m_isAiming = false;
			m_isReadyToFire = false;

			// Playerや壁との押し戻しで高さがずれても、巡回路の高さへ戻す（床とは判定しないため）。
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
				m_mover.Stop();
				return;
			}
			// 眠りから覚めた直後は、起き上がるまで動かない・向きも変えない（状態も変えない）。見えてはいるので、視界は今の緩急で動かす。
			if (m_wakeUpTimer > 0.0f) {
				m_wakeUpTimer -= deltaTime;
				m_mover.Stop();
				// 起きた時の視認係数は、起き上がる間は下げない（撃たれた方を向いて確かめる時間を、起き上がった後に取る）。
				m_vision->RaiseVisibility(m_wakeVisibility);
				ApplyVisibilityRates();
				return;
			}

			// 頭は、何もしなければ正面へ戻す。見回し・向き替えが、このフレームの向ける先を書き換える。
			m_lookTarget = 0.0f;
			m_lookSmoothSeconds = LookReturnSmoothSeconds;

			// 状態は前フレームのLateUpdateで確定した視認係数から決める。
			UpdateState();
			// 戦闘態勢で見えている間は、居場所を叫ぶ。
			UpdateSpottedCallout(deltaTime);
			switch (m_state) {
			case State::Patrol:
				UpdatePatrol(deltaTime);
				break;
			case State::Caution:
				// 歩かず、気づいた位置へ向いて確かめる。
				if (m_memory.HasValue) {
					m_mover.SetMoveTarget(m_memory.Center);
					m_mover.TurnTowards(m_memory.Center - m_transform->GetPosition(), deltaTime);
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
			// 回らなかった・歩かなかったフレームは止まった所から加速し直す。その場の向き替えの様子を進める。
			m_mover.EndFrame();
			UpdateHead(deltaTime);
			// このフレームのLateUpdate（EnemyVision）が、今の状態の緩急で視認係数を動かす。
			ApplyVisibilityRates();
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのComponentと仲間への参照を手放し、状態・眠り・記憶・頭の向きを初めへ戻す。
		//----------------------------------------------------------------------------
		void EnemyController::Uninit()
		{
			m_transform = nullptr;
			m_vision = nullptr;
			m_state = State::Patrol;
			m_isHalted = false;
			m_waitTimer = 0.0f;
			m_searchPoints.clear();
			m_mover.ClearPath();
			m_sleepTimer = 0.0f;
			m_sleepCount = 0;
			m_collapseSoundCount = 0;
			m_collapseStage = CollapseStage::Done;
			m_collapseElapsed = 0.0f;
			m_collapseSound.reset();
			m_memory.Forget();
			m_lost = LostDuty{};
			m_hasArrived = false;
			m_isAfterCombat = false;
			m_returnToNearest = false;
			m_allies.clear();
			m_noticedSleepCounts.clear();
			// 視界は先に片付いているかもしれないので、頭の向きは自分の値だけを戻す。
			m_lookYaw = 0.0f;
			m_lookVelocity = 0.0f;
			m_lookTarget = 0.0f;
			m_mover.Stop();
		}

		//----------------------------------------------------------------------------
		//! 今の状態をまとめた態勢を返す。
		//! @detail 警戒は警戒態勢、発見・戦闘態勢・追跡は戦闘、それ以外（巡回・捜索・眠り）は非戦闘。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 走って動く状態かを返す。
		//! @detail 見た目のモーションの切り替えに使う。
		//----------------------------------------------------------------------------
		bool EnemyController::IsRunningPace() const noexcept
		{
			// 出口に着いて構えて待っている間・見失った後に見張っている間は走りではない。見張る所・出口へ向かう間は走る。
			if ((m_state == State::Combat || m_state == State::Pursuit) && IsWatchingRole()) {
				return !IsWatchStanding();
			}
			return (m_state == State::Combat && !IsTacticHolding()) || (m_state == State::Pursuit && !m_hasArrived);
		}

		//----------------------------------------------------------------------------
		//! 止めるかを設定する。
		//! @detail 決着した後に全てのEnemyを止めるために使う。止めた時は、構え・頭の向き・回る速さと歩く速さも戻す。
		//----------------------------------------------------------------------------
		void EnemyController::SetHalted(bool halted) noexcept
		{
			m_isHalted = halted;
			if (halted) {
				m_isAiming = false;
				m_isReadyToFire = false;
				m_isHolding = false;
				ResetHead();
				m_mover.Stop();
			}
		}

		//----------------------------------------------------------------------------
		//! 巡回・捜索で歩く速さを設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetPatrolSpeed(float speed) noexcept
		{
			if (IsFiniteNonNegative(speed)) {
				m_patrolSpeed = speed;
			}
		}

		//----------------------------------------------------------------------------
		//! 戦闘態勢・追跡で走る速さを設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetChaseSpeed(float speed) noexcept
		{
			if (IsFiniteNonNegative(speed)) {
				m_chaseSpeed = speed;
			}
		}

		//----------------------------------------------------------------------------
		//! 向きを変える速さの上限を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetTurnSpeed(float radiansPerSecond) noexcept
		{
			if (IsFinitePositive(radiansPerSecond)) {
				m_mover.GetTuning().TurnSpeed = radiansPerSecond;
			}
		}

		//----------------------------------------------------------------------------
		//! 向きを変える時に、止まった所から上限の速さまで加速する秒数を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetTurnSmoothSeconds(float seconds) noexcept
		{
			if (IsFiniteNonNegative(seconds)) {
				m_mover.GetTuning().TurnSmoothSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 巡回の各地点で立ち止まる秒数を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetWaitSeconds(float seconds) noexcept
		{
			if (IsFiniteNonNegative(seconds)) {
				m_waitSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 歩き方（ステアリング）の、経路を先へたどって向かう点までの距離を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetPathLookAhead(float distance) noexcept
		{
			if (IsFiniteNonNegative(distance)) {
				m_mover.GetTuning().PathLookAhead = distance;
			}
		}

		//----------------------------------------------------------------------------
		//! 速さを変える加速度の上限を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetMoveAcceleration(float acceleration) noexcept
		{
			if (IsFiniteNonNegative(acceleration)) {
				m_mover.GetTuning().MoveAcceleration = acceleration;
			}
		}

		//----------------------------------------------------------------------------
		//! 行き先の手前で減速を始める距離を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetArriveSlowDistance(float distance) noexcept
		{
			if (IsFiniteNonNegative(distance)) {
				m_mover.GetTuning().ArriveSlowDistance = distance;
			}
		}

		//----------------------------------------------------------------------------
		//! 仲間から離れる半径と、離れる速さの上限を設定する。
		//! @detail どちらかが負・有限でなければ、両方とも変えない。
		//----------------------------------------------------------------------------
		void EnemyController::SetSeparation(float radius, float strength) noexcept
		{
			if (IsFiniteNonNegative(radius) && IsFiniteNonNegative(strength)) {
				m_mover.GetTuning().SeparationRadius = radius;
				m_mover.GetTuning().SeparationStrength = strength;
			}
		}

		//----------------------------------------------------------------------------
		//! Playerが見えている戦闘態勢中に、これ以上は近づかない水平距離を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetChaseStopDistance(float distance) noexcept
		{
			if (IsFiniteNonNegative(distance)) {
				m_chaseStopDistance = distance;
			}
		}

		//----------------------------------------------------------------------------
		//! 射撃を始める距離（射程）を設定する。
		//! @detail 0なら構えず、今までどおり、体が触れる手前（SetChaseStopDistance）まで詰める
		//! （撃たないEnemy。自己検証で、追い方だけを見る時にも使う）。
		//----------------------------------------------------------------------------
		void EnemyController::SetHoldDistance(float distance) noexcept
		{
			if (IsFiniteNonNegative(distance)) {
				m_holdDistance = distance;
			}
		}

		//----------------------------------------------------------------------------
		//! 捜索で見て回る範囲と、各地点で見回す秒数を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetSearchParameters(float radius, float lookSeconds) noexcept
		{
			if (IsFinitePositive(radius) && IsFiniteNonNegative(lookSeconds)) {
				m_searchRadius = radius;
				m_searchLookSeconds = lookSeconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 物音を聞いてから、立ち止まって音の方を向いている秒数を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetHearingReactSeconds(float seconds) noexcept
		{
			if (IsFiniteNonNegative(seconds)) {
				m_hearingReactSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 視認係数のしきい値を設定する。
		//! @detail 順が崩れる・負・最大を超える・有限でない組み合わせは、全部を無視する。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 捜索に入った時に、視認係数を引き上げる値を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetSearchVisibility(float level) noexcept
		{
			if (std::isfinite(level)) {
				m_searchVisibility = std::clamp(level, 0.0f, EnemyVision::MaxVisibility);
			}
		}

		//----------------------------------------------------------------------------
		//! 発見してから戦闘態勢になるまで、立ち止まって反応している秒数を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetDiscoverReactSeconds(float seconds) noexcept
		{
			if (IsFiniteNonNegative(seconds)) {
				m_discoverReactSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 戦闘態勢で見失ってから、視認係数が100のまま下がらない秒数を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetCombatHoldSeconds(float seconds) noexcept
		{
			if (IsFiniteNonNegative(seconds)) {
				m_combatHoldSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 麻酔銃が当たった時に呼び、seconds秒眠らせる。
		//! @detail 眠っている間に当たったら、眠りの残りをsecondsへ戻す（眠りの回数は増やさない）。
		//! 眠ると立ち、構え・見回し・戦闘明けの印を解き、視界を塞ぐ。
		//----------------------------------------------------------------------------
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
			SetCrouched(false);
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
			// 眠ると名乗りも宣言も止まり、仲間はやがて忘れる（確かめる役なら、次に近い仲間が引き継ぐ）。
			m_lost = LostDuty{};
			m_mover.ResetProgress();
			m_mover.ClearPath();
			ResetHead();
			m_mover.Stop();
			if (m_vision) {
				m_vision->SetBlinded(true);
			}
		}

		//----------------------------------------------------------------------------
		//! 眠りをすぐに解き、見る状態へ戻して巡回を続ける（警戒にはしない）。
		//! @detail 自己検証で条件をそろえる時に使う。起き上がりの途中も解く。
		//----------------------------------------------------------------------------
		void EnemyController::ResetSleep() noexcept
		{
			if (m_state == State::Sleep) {
				m_state = State::Patrol;
				m_mover.ResetProgress();
				m_mover.ClearPath();
			}
			m_sleepTimer = 0.0f;
			m_wakeUpTimer = 0.0f;
			if (m_vision) {
				m_vision->SetBlinded(false);
			}
		}

		//----------------------------------------------------------------------------
		//! 状態を巡回へ戻し、戦闘扱い・捜索の途中の記録を消す（位置と巡回の進み具合はそのまま）。
		//! @detail 自己検証で条件をそろえる時に使う。眠り・記憶・立ち位置・聞いた宣言も消し、立って頭を正面へ戻す。
		//----------------------------------------------------------------------------
		void EnemyController::ResetState() noexcept
		{
			ResetSleep();
			EnterPatrol(false);
			m_memory.Forget();
			ClearTactics();
			m_lost = LostDuty{};
			SetCrouched(false);
			m_heardIntents.clear();
			m_reactTimer = 0.0f;
			m_lostTimer = 0.0f;
			m_searchRetargets = 0;
			m_lastSearchReport = SearchReport{};
			ResetHead();
			m_mover.Stop();
			ApplyVisibilityRates();
		}

		//----------------------------------------------------------------------------
		//! 眠りから覚めて、起き上がるまでの秒数を設定する。
		//! @detail その間は動かず、向きも変えない（倒れた姿勢から立ち上がる見た目に合わせる）。
		//! 目は覚めているので、見えていれば視認係数は上がる。
		//----------------------------------------------------------------------------
		void EnemyController::SetWakeUpSeconds(float seconds) noexcept
		{
			if (IsFiniteNonNegative(seconds)) {
				m_wakeUpSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 起きた時の視認係数を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetWakeVisibility(float level) noexcept
		{
			if (std::isfinite(level)) {
				m_wakeVisibility = std::clamp(level, 0.0f, EnemyVision::MaxVisibility);
			}
		}

		//----------------------------------------------------------------------------
		//! 眠って倒れる時に鳴らす音と、その大きさを設定する。
		//! @detail 音は渡された時とInitで読む（無ければ鳴らさない）。
		//! 眠り1回につき、倒れるモーションに合わせて鳴らす（SetCollapseSoundTiming。眠っている間に撃ち直されても鳴らし直さない）。
		//! AddComponentはInitを先に呼ぶので、Initの後に渡されても読めるよう、渡された時にも読む。
		//----------------------------------------------------------------------------
		void EnemyController::SetCollapseSound(std::filesystem::path path, float volume)
		{
			m_collapseSoundPath = std::move(path);
			if (std::isfinite(volume)) {
				m_collapseVolume = std::clamp(volume, 0.0f, 1.0f);
			}
			// AddComponentはInitを先に呼ぶので、ここでも読む（Initの時はまだパスが無い）。
			LoadCollapseSound();
		}

		//----------------------------------------------------------------------------
		//! 倒れる音を鳴らす時刻（眠ってからの秒数）を設定する。
		//! @detail 倒れるモーション（膝から崩れて、うつ伏せに倒れる）の、膝が床に着く時刻と、体が床に着く時刻。
		//! モーションを替えたら、測り直して渡す。
		//! 渡さなければ、眠った後の最初のUpdateで、体の音を1回だけ鳴らす。
		//----------------------------------------------------------------------------
		void EnemyController::SetCollapseSoundTiming(float kneeSeconds, float bodySeconds, float kneeVolumeRate) noexcept
		{
			if (std::isfinite(kneeSeconds) && kneeSeconds >= 0.0f) {
				m_collapseKneeSeconds = kneeSeconds;
			}
			if (std::isfinite(bodySeconds) && bodySeconds >= 0.0f) {
				m_collapseBodySeconds = bodySeconds;
			}
			if (std::isfinite(kneeVolumeRate)) {
				m_collapseKneeVolumeRate = std::clamp(kneeVolumeRate, 0.0f, 1.0f);
			}
		}

		//----------------------------------------------------------------------------
		//! 眠ってからの秒数を進め、膝が着く時刻・体が着く時刻を過ぎたフレームに、倒れる音を鳴らす。
		//! @detail 膝の音は、膝の音の大きさの割合が0より大きい時だけ鳴らす。
		//----------------------------------------------------------------------------
		void EnemyController::UpdateCollapseSound(float deltaTime)
		{
			if (m_collapseStage == CollapseStage::Done) {
				return;
			}
			// 倒れ切る前に起きたら、残りは鳴らさない。
			if (m_state != State::Sleep) {
				m_collapseStage = CollapseStage::Done;
				return;
			}
			m_collapseElapsed += deltaTime;
			Engine::Manager::AudioManager& audio = Engine::Manager::AudioManager::Instance();
			// 膝が床に着く時（小さめ）。
			if (m_collapseStage == CollapseStage::Knee && m_collapseElapsed >= m_collapseKneeSeconds) {
				m_collapseStage = CollapseStage::Body;
				if (m_collapseKneeVolumeRate > 0.0f) {
					++m_collapseSoundPlayCount;
					audio.Play(m_collapseSound, m_collapseVolume * m_collapseKneeVolumeRate);
				}
			}
			// 体が床に着く時。
			if (m_collapseStage == CollapseStage::Body && m_collapseElapsed >= m_collapseBodySeconds) {
				m_collapseStage = CollapseStage::Done;
				++m_collapseSoundPlayCount;
				audio.Play(m_collapseSound, m_collapseVolume);
			}
		}

		//----------------------------------------------------------------------------
		//! 倒れる音を、渡されたパスから読み直す（無ければ持たない）。
		//----------------------------------------------------------------------------
		void EnemyController::LoadCollapseSound()
		{
			// ファイルが無ければ、読み込みの失敗を出さずに鳴らさない。
			m_collapseSound.reset();
			std::error_code error;
			if (!m_collapseSoundPath.empty() && std::filesystem::exists(m_collapseSoundPath, error)) {
				m_collapseSound = Engine::Manager::AudioManager::Instance().Load(m_collapseSoundPath);
			}
		}

		//----------------------------------------------------------------------------
		//! 仲間のEnemyを加える。
		//! @detail 仲間は、眠っているのに気づく相手で、経路の上で間をあける相手でもある（知らせは声で届くので、直接は渡さない）。
		//! 加えた時の仲間の眠った回数を、もう気づいた回数として覚える。
		//----------------------------------------------------------------------------
		void EnemyController::AddAlly(EnemyController* ally)
		{
			if (ally && ally != this) {
				m_allies.push_back(ally);
				m_noticedSleepCounts.push_back(ally->GetSleepCount());
			}
		}

		//----------------------------------------------------------------------------
		//! 声の届く半径（水平）を設定する。
		//! @detail 自分の目で見て戦闘態勢になった時の発見の叫びと、見ている間の居場所の叫びが、この内側の仲間に届く。
		//----------------------------------------------------------------------------
		void EnemyController::SetAlertRadius(float radius) noexcept
		{
			if (IsFiniteNonNegative(radius)) {
				m_tactics.AlertRadius = radius;
			}
		}

		//----------------------------------------------------------------------------
		//! 声が届くまでの秒数を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetCalloutDelay(float seconds) noexcept
		{
			if (IsFiniteNonNegative(seconds)) {
				m_tactics.CalloutDelay = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 見ている間に居場所を叫ぶ間隔を設定する。
		//----------------------------------------------------------------------------
		void EnemyController::SetSpottedCalloutInterval(float seconds) noexcept
		{
			// 0だと毎フレーム叫ぶ。叫びすぎないよう、1フレームより短くはしない。
			if (std::isfinite(seconds) && seconds > 0.0f) {
				m_tactics.SpottedCalloutInterval = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 推定の広がりを設定する。
		//! @detail どれかが負・有限でなければ、全部を変えない。
		//----------------------------------------------------------------------------
		void EnemyController::SetUncertaintyParameters(float calloutRadius, float assumedSpeed, float maxRadius) noexcept
		{
			if (IsFiniteNonNegative(calloutRadius) && IsFiniteNonNegative(assumedSpeed) && IsFiniteNonNegative(maxRadius)) {
				m_tactics.CalloutUncertainty = calloutRadius;
				m_tactics.AssumedTargetSpeed = assumedSpeed;
				m_tactics.MaxUncertainty = maxRadius;
			}
		}

		//----------------------------------------------------------------------------
		//! しゃがむか立つかを設定する。
		//! @detail しゃがむと目の高さ（EnemyVision）と体の当たり判定の高さを低くし、立つと元へ戻す。
		//! 物陰で撃ち合う間に使う。眠る・状態をやり直す時は立つ。
		//----------------------------------------------------------------------------
		void EnemyController::SetCrouched(bool crouched) noexcept
		{
			if (crouched == m_isCrouched) {
				return;
			}
			if (!m_vision || !m_body) {
				ResolveComponents();
			}
			if (crouched) {
				// しゃがむ前の高さを覚えておき、目と体を低くする（体の当たり判定は、足元から上へ縮める）。
				if (m_vision) {
					m_standEyeHeight = m_vision->GetEyeHeight();
					m_vision->SetEyeHeight(m_crouchEyeHeight);
				}
				if (m_body) {
					m_standBodyHeight = m_body->GetHeight();
					m_body->SetHeight(m_crouchBodyHeight);
					m_body->SetCenter(Engine::Vector3(0.0f, m_crouchBodyHeight * 0.5f, 0.0f));
				}
			}
			else {
				if (m_vision && m_standEyeHeight > 0.0f) {
					m_vision->SetEyeHeight(m_standEyeHeight);
				}
				if (m_body && m_standBodyHeight > 0.0f) {
					m_body->SetHeight(m_standBodyHeight);
					m_body->SetCenter(Engine::Vector3(0.0f, m_standBodyHeight * 0.5f, 0.0f));
				}
			}
			m_isCrouched = crouched;
		}

		//----------------------------------------------------------------------------
		//! 出口を押さえる・回り込むを使うかを設定する（自己検証で、使わない時と比べる）。
		//----------------------------------------------------------------------------
		void EnemyController::SetTacticsEnabled(bool useHoldExit, bool useFlank) noexcept
		{
			m_tactics.UseHoldExit = useHoldExit;
			m_tactics.UseFlank = useFlank;
		}

		//----------------------------------------------------------------------------
		//! 今の「たぶんこの辺り」の半径を返す。
		//! @detail ギズモと自己検証で使う。
		//----------------------------------------------------------------------------
		float EnemyController::GetUncertaintyRadius() const noexcept
		{
			// 自分の目・物音・眠った仲間・撃たれた方は、知った時は1点。仲間の声は、最初から少しあいまい。
			const float initialRadius = m_memory.Origin == EnemyMemory::Source::Callout ? m_tactics.CalloutUncertainty : 0.0f;
			return m_memory.GetUncertaintyRadius(Game::Manager::CalloutManager::Instance().GetNow(),
				initialRadius, m_tactics.AssumedTargetSpeed, m_tactics.MaxUncertainty);
		}

		//----------------------------------------------------------------------------
		//! 声を経ずに、すぐ戦闘態勢を知らせる（自己検証で条件をそろえる時に使う）。
		//! @detail 眠っている間・止められている間・自分の発見の反応中は変わらない。知らされた側は叫ばない。
		//----------------------------------------------------------------------------
		void EnemyController::ReceiveAlert(const Engine::Vector3& knownPosition) noexcept
		{
			if (!m_transform || !m_vision || m_isHalted ||
				m_state == State::Sleep || m_state == State::Discovered) {
				return;
			}
			Remember(knownPosition, EnemyMemory::Source::Callout);
			// 知らされた側は叫ばない。
			EnterCombat(false);
			ApplyVisibilityRates();
		}

		//----------------------------------------------------------------------------
		//! このフレームに届いた仲間の声を聞く。
		//! @detail 発見の叫びなら（巡回・警戒・捜索の間）戦闘態勢になる。
		//! 戦闘態勢・追跡の間は、自分の知っている事より新しい位置なら覚える。行き先の宣言は、覚えておくだけ。
		//! 見つからないの知らせは、見失った後に様子を見ている・見張っている時（戦闘態勢でも追跡でも）に、自分の知っている位置と
		//! 同じ所で、知った時刻が自分の記憶より古くない物だけを聞き、同じフレームに新しい位置を知らなければ、
		//! 戦闘扱いを解いた警戒へ移る（それ以外の時は何もしない）。
		//----------------------------------------------------------------------------
		bool EnemyController::HearCallouts() noexcept
		{
			using Game::Manager::CalloutManager;
			// 届いたかは、叫んだ時の位置と、聞く側のこのフレームの始めの位置（まだ動いていない）で測る。
			const Engine::Vector3 position = m_transform->GetPosition();
			bool heardNewer = false;
			bool heardAllClear = false;
			for (const CalloutManager::Callout& callout : CalloutManager::Instance().GetArrived()) {
				if (callout.SpeakerId == m_calloutId || !CalloutManager::Reaches(callout, position)) {
					continue;
				}
				if (callout.Type == CalloutManager::Kind::Intent) {
					// 行き先の宣言は覚えておくだけ（自分の役を決める時に、仲間の受け持ちとして使う）。
					StoreAllyIntent({ callout.SpeakerId, static_cast<EnemyTactics::Role>(callout.Role),
						callout.Destination, callout.EntryDirection, callout.DecidedTime, callout.ClaimDistance, callout.Subject });
					continue;
				}
				if (callout.Type == CalloutManager::Kind::AllClear) {
					// 確かめた仲間が見つけられなかった。見失った後に名乗って（様子を見ている・見張っている）、見えていない時だけ、
					// 同じ所を知っていて、仲間の知った時刻が自分の記憶より古くない物を聞く（後から新しい位置を知った見張り役は、
					// 古い知らせで戦闘扱いを解かない）。自分の目で最後に見た時刻は、最後の居場所の叫びより叫ぶ間隔ぶん新しい事がある。
					const bool isListening = (m_state == State::Combat || m_state == State::Pursuit) &&
						IsWatchingRole() && !m_vision->CanSeeTarget();
					if (m_tactics.UseSingleInvestigator && isListening && m_memory.HasValue &&
						HorizontalDistance(callout.Subject, m_memory.Center) <= m_tactics.ClaimSameSpotRadius &&
						callout.ObservedTime + m_tactics.SpottedCalloutInterval >= m_memory.ObservedTime) {
						heardAllClear = true;
					}
					continue;
				}
				if (callout.Type != CalloutManager::Kind::Alert && callout.Type != CalloutManager::Kind::Spotted) {
					continue;
				}
				const bool isFighting = m_state == State::Combat || m_state == State::Pursuit;
				if (!isFighting) {
					// 発見の叫びだけが、まだ戦っていない仲間を戦闘態勢にする（自分の発見の反応中は、自分の反応を優先する）。
					if (callout.Type == CalloutManager::Kind::Alert &&
						(m_state == State::Patrol || m_state == State::Caution || m_state == State::Search)) {
						m_memory.Remember(callout.Subject, callout.ObservedTime, EnemyMemory::Source::Callout);
						// 聞いた側は叫び直さない（叫びは連鎖しない）。
						EnterCombat(false);
						heardNewer = true;
					}
					continue;
				}
				// 送った側が見た時刻で比べる。遅れて届いた声より、同じ瞬間の自分の目を新しいと見る。
				if (!m_memory.HasValue || callout.ObservedTime > m_memory.ObservedTime) {
					m_memory.Remember(callout.Subject, callout.ObservedTime, EnemyMemory::Source::Callout);
					heardNewer = true;
				}
			}
			// 同じフレームに新しい位置を知った時は、そちらを優先する（戦闘扱いのまま）。
			if (heardAllClear && !heardNewer) {
				EnterCautionAfterCombat();
			}
			return heardNewer;
		}

		//----------------------------------------------------------------------------
		//! 戦闘態勢でPlayerが見えている間、決めた間隔で居場所を叫ぶ。
		//----------------------------------------------------------------------------
		void EnemyController::UpdateSpottedCallout(float deltaTime) noexcept
		{
			if (m_state != State::Combat) {
				return;
			}
			m_spottedCalloutTimer = (std::max)(m_spottedCalloutTimer - deltaTime, 0.0f);
			if (m_spottedCalloutTimer <= 0.0f && m_vision->CanSeeTarget() && m_memory.HasValue) {
				EmitCallout(static_cast<std::uint8_t>(Game::Manager::CalloutManager::Kind::Spotted));
				m_spottedCalloutTimer = m_tactics.SpottedCalloutInterval;
			}
		}

		//----------------------------------------------------------------------------
		//! 知っている位置を、声にして叫ぶ。
		//! @detail 声は、自分の位置から声の届く半径へ、声が届くまでの秒数の後に届く。
		//----------------------------------------------------------------------------
		void EnemyController::EmitCallout(std::uint8_t kind) noexcept
		{
			using Game::Manager::CalloutManager;
			CalloutManager::Callout callout;
			callout.Type = static_cast<CalloutManager::Kind>(kind);
			callout.SpeakerId = m_calloutId;
			callout.SpeakerPosition = m_transform->GetPosition();
			callout.Radius = m_tactics.AlertRadius;
			callout.Subject = m_memory.Center;
			callout.ObservedTime = m_memory.ObservedTime;
			CalloutManager::Instance().Emit(callout, m_tactics.CalloutDelay);
		}

		//----------------------------------------------------------------------------
		//! 足元の位置を返す。
		//----------------------------------------------------------------------------
		Engine::Vector3 EnemyController::GetPosition() const noexcept
		{
			return m_transform ? m_transform->GetPosition() : Engine::Vector3::Zero;
		}

		//----------------------------------------------------------------------------
		//! 眠りから覚め、撃たれた位置の方を向いて警戒になる。
		//! @detail 起き上がるまでの秒数を数え始め、視界を開いて、視認係数を起きた時の値まで引き上げる。
		//----------------------------------------------------------------------------
		void EnemyController::WakeUp() noexcept
		{
			// 撃たれた位置の方を向いて確かめる（警戒）。視認係数が0になれば巡回へ戻る。
			m_sleepTimer = 0.0f;
			m_wakeUpTimer = m_wakeUpSeconds;
			Remember(m_wakeLookPosition, EnemyMemory::Source::Shot);
			EnterCaution(m_returnToNearest);
			if (m_vision) {
				m_vision->SetBlinded(false);
				m_vision->RaiseVisibility(m_wakeVisibility, m_wakeLookPosition);
			}
			ApplyVisibilityRates();
		}

		//----------------------------------------------------------------------------
		//! まだ気づいていない眠った仲間が見えたら、そのそばの調べに行く位置を返す。
		//! @detail 仲間の眠り1回につき、気づくのは1回だけ。調べに行く位置は、仲間の体に触れる手前（自分の側）。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 同じGameObjectのTransform・EnemyVision・CapsuleColliderを探し直し、体を動かす部品へ渡す。
		//----------------------------------------------------------------------------
		void EnemyController::ResolveComponents() noexcept
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner
				? owner->GetComponent<Engine::Component::Transform>()
				: nullptr;
			m_vision = owner
				? owner->GetComponent<EnemyVision>()
				: nullptr;
			m_body = owner
				? owner->GetComponent<Engine::Component::CapsuleCollider>()
				: nullptr;
			m_mover.Bind(m_transform, &m_allies, &m_lookTarget, &m_lookSmoothSeconds);
		}

		//----------------------------------------------------------------------------
		//! 見えていれば、最後に知った位置をPlayerの今の位置にする。
		//----------------------------------------------------------------------------
		bool EnemyController::SyncKnownPositionFromSight() noexcept
		{
			if (!m_vision->CanSeeTarget() || !m_vision->HasLastSeenPosition()) {
				return false;
			}
			Remember(m_vision->GetLastSeenPosition(), EnemyMemory::Source::Sight);
			return true;
		}

		//----------------------------------------------------------------------------
		//! Playerの位置を、今の時刻と出どころ付きで覚える。
		//! @detail 時刻はCalloutManagerの時計（ゲームの時間）で数える。
		//----------------------------------------------------------------------------
		void EnemyController::Remember(const Engine::Vector3& position, EnemyMemory::Source source) noexcept
		{
			m_memory.Remember(position, Game::Manager::CalloutManager::Instance().GetNow(), source);
		}

		//----------------------------------------------------------------------------
		//! 眠った仲間か物音に気づいたら、調べる位置と出どころを返す（眠った仲間を先に見る）。
		//----------------------------------------------------------------------------
		bool EnemyController::NoticeSleepingAllyOrNoise(Engine::Vector3& outPosition, EnemyMemory::Source& outSource)
		{
			if (NoticeSleepingAlly(outPosition)) {
				outSource = EnemyMemory::Source::SleepingAlly;
				return true;
			}
			if (HearNoise(outPosition)) {
				outSource = EnemyMemory::Source::Noise;
				return true;
			}
			return false;
		}

		//----------------------------------------------------------------------------
		//! 視認係数・見えているか・仲間の声・物音・眠った仲間から、状態を決める。
		//! @detail 発見の反応が終わった時の戦闘態勢へはUpdateDiscoveredが、眠る・起きるはSleep・WakeUpが移す。
		//! 自己検証などの外からの呼び出し（ReceiveAlert・ResetState・SetWaypoints）も状態を変える。
		//----------------------------------------------------------------------------
		void EnemyController::UpdateState() noexcept
		{
			const float visibility = m_vision->GetVisibility();
			const bool isSeeing = SyncKnownPositionFromSight();
			// 仲間の声を聞く（発見の叫びなら、ここで戦闘態勢になる。見つからないの知らせなら、ここで警戒になる）。
			const State stateBeforeCallouts = m_state;
			const bool heardNewer = HearCallouts();
			if (m_state == State::Caution && stateBeforeCallouts != State::Caution) {
				// 視認係数は聞く前の値なので、このフレームは警戒の判定をしない。
				return;
			}
			// 自分に見えているか、仲間の声で新しい位置を知ったか（戦闘態勢の間だけ使う）。
			bool isKnown = isSeeing;
			// 物音と眠った仲間は、巡回・警戒・捜索の間だけ気にする。発見・戦闘態勢の間は目の前のPlayerを優先する。
			Engine::Vector3 noticedPosition;
			EnemyMemory::Source noticedSource = EnemyMemory::Source::None;
			switch (m_state) {
			case State::Patrol:
			case State::Caution:
				if (visibility >= m_discoverThreshold) {
					EnterDiscovered();
				}
				else if (visibility > m_searchThreshold) {
					// 見えた位置（見えていないのに上がった時は、視界が覚えている位置）を確かめに行く。
					if (!isSeeing && m_vision->HasLastSeenPosition()) {
						Remember(m_vision->GetLastSeenPosition(), EnemyMemory::Source::Sight);
					}
					if (m_memory.HasValue) {
						EnterSearch(m_memory.Center, false, m_memory.Origin);
					}
					else {
						EnterSearch(m_transform->GetPosition(), false, EnemyMemory::Source::Assumed);
					}
				}
				else if (NoticeSleepingAllyOrNoise(noticedPosition, noticedSource)) {
					EnterSearch(noticedPosition, true, noticedSource);
				}
				else if (m_state == State::Patrol) {
					if (visibility > 0.0f) {
						if (!isSeeing && m_vision->HasLastSeenPosition()) {
							Remember(m_vision->GetLastSeenPosition(), EnemyMemory::Source::Sight);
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
				else if (NoticeSleepingAllyOrNoise(noticedPosition, noticedSource)) {
					// 捜索の途中で気づいた新しい地点へ行き先を変える。立ち止まり直しはしない。
					RetargetSearch(noticedPosition, noticedSource);
				}
				break;
			case State::Discovered:
				// 反応が終わると、UpdateDiscoveredが戦闘態勢へ移す。
				break;
			case State::Combat:
				// 自分には見えていなくても、仲間の居場所の叫びで新しい位置を知れば、見えているのと同じに扱う。
				if (heardNewer) {
					isKnown = true;
				}
				if (isKnown) {
					// 自分か仲間に見えている間は100のまま。見失ってからの時間も数え直す。
					m_vision->SetVisibility(EnemyVision::MaxVisibility);
					m_lostTimer = 0.0f;
					// 知った位置から離れていれば向かい直す。もう着いているなら、その場で見回して自分の目でも探す。
					if (isSeeing || HorizontalDistance(m_transform->GetPosition(), m_memory.Center) > LostPositionArriveDistance) {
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
				else if (heardNewer) {
					// 仲間の声で新しい位置を知った。戦闘態勢へ戻る（自分からは叫ばない）。
					EnterCombat(false);
				}
				else if (visibility < m_combatEndThreshold) {
					if (IsWatchingRole() && (m_lost.Role == LostRole::Pending || HasNearerClaimant())) {
						// 見張り役は、確かめる役の宣言が聞こえている間（様子を見ている間も）、戦闘扱いを解かずに待つ。
						m_vision->SetVisibility(m_combatEndThreshold);
					}
					else if (m_lost.Role == LostRole::Watcher) {
						// 確かめる役の宣言が聞こえなくなった（眠った・声の届かない所へ行った）。引き継いで確かめに行く。
						ChangeLostRole(LostRole::Investigator, Game::Manager::CalloutManager::Instance().GetNow());
					}
					else {
						EnterSearchAfterCombat();
					}
				}
				else if (HearNoise(noticedPosition)) {
					// 探す位置を音の地点へ変える（視認係数は変えない）。
					if (Engine::Vector3::DistanceSquared(noticedPosition, m_memory.Center) > RetargetMinDistanceSquared) {
						m_hasArrived = false;
						m_isLooking = false;
						m_searchPoints.clear();
						m_mover.ClearPath();
					}
					Remember(noticedPosition, EnemyMemory::Source::Noise);
				}
				break;
			case State::Sleep:
				break;
			}
		}

		//----------------------------------------------------------------------------
		//! 今の状態に合わせた、視認係数の上がる倍率と下がる速さをEnemyVisionへ渡す。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 届いている物音があれば、その発生位置を返す。
		//! @detail 届いている物音のうち、いちばん近い物（NoiseManager::FindNearestAudible）。
		//----------------------------------------------------------------------------
		bool EnemyController::HearNoise(Engine::Vector3& outPosition) const
		{
			return m_transform &&
				Game::Manager::NoiseManager::Instance().FindNearestAudible(m_transform->GetPosition(), outPosition);
		}

		//----------------------------------------------------------------------------
		//! 巡回路の次の地点へ歩き、着いたら立ち止まってから次の地点へ向かう。
		//! @detail 壁に阻まれて近づけない時も、次の地点へ移る。巡回路が2地点より少なければ何もしない。
		//----------------------------------------------------------------------------
		void EnemyController::UpdatePatrol(float deltaTime) noexcept
		{
			if (m_waypoints.size() < 2) {
				return;
			}

			const Engine::Vector3& target = m_waypoints[m_targetIndex];
			// 地点で立ち止まっている間も、次の地点へ向き直っておく。
			if (m_waitTimer > 0.0f) {
				m_mover.SetMoveTarget(target);
				m_mover.TurnTowards(target - m_transform->GetPosition(), deltaTime);
				m_waitTimer -= deltaTime;
				return;
			}

			const MoveResult result = m_mover.MoveTowards(
				target, m_patrolSpeed, WaypointArriveDistance, true, true, false, deltaTime);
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
				m_mover.ResetProgress();
				m_mover.ClearPath();
			}
		}

		//----------------------------------------------------------------------------
		//! 捜索で、行き先へ歩いて行き、着いたら周りを見回す。
		//! @detail 向かい終えた時（着いた・阻まれた）に、直前の捜索の記録を残す。
		//----------------------------------------------------------------------------
		void EnemyController::UpdateSearch(float deltaTime) noexcept
		{
			const Engine::Vector3 knownPosition = m_memory.Center;
			m_mover.SetMoveTarget(knownPosition);
			const Engine::Vector3 position = m_transform->GetPosition();
			// 物音・眠った仲間に気づいてからしばらくは、立ち止まって行き先の方を向く。
			if (m_reactTimer > 0.0f) {
				m_reactTimer -= deltaTime;
				m_mover.TurnTowards(knownPosition - position, deltaTime);
				return;
			}

			// 見えている間は見回しをやめ、見えた位置へ歩いて確かめに行く（近づくほど視認係数は速く上がる）。
			if (m_vision->CanSeeTarget()) {
				m_hasArrived = false;
				m_isLooking = false;
				m_searchPoints.clear();
				m_mover.ResetProgress();
				if (HorizontalDistance(position, knownPosition) <= m_chaseStopDistance) {
					m_mover.TurnTowards(knownPosition - position, deltaTime);
					return;
				}
				m_mover.MoveTowards(knownPosition, m_patrolSpeed, m_chaseStopDistance, true, false, false, deltaTime);
				return;
			}

			if (!m_hasArrived) {
				// 行き先まで歩き、着くか壁に阻まれたら、そこで周りを見回す。
				const MoveResult result = m_mover.MoveTowards(
					knownPosition, m_patrolSpeed, LostPositionArriveDistance, true, true, false, deltaTime);
				if (result != MoveResult::Moving) {
					m_lastSearchReport.HasValue = true;
					m_lastSearchReport.Arrived = result == MoveResult::Arrived;
					m_lastSearchReport.Target = knownPosition;
					m_lastSearchReport.EndPosition = m_transform->GetPosition();
					m_lastSearchReport.Retargets = m_searchRetargets;
					m_hasArrived = true;
					BeginLookAround();
				}
				return;
			}
			UpdateLookAround(deltaTime, true);
		}

		//----------------------------------------------------------------------------
		//! 発見で、立ち止まって見つけた方を向いて反応し、終わったら戦闘態勢になる。
		//----------------------------------------------------------------------------
		void EnemyController::UpdateDiscovered(float deltaTime) noexcept
		{
			// 立ち止まって、見つけた方を向いて反応する。
			if (m_memory.HasValue) {
				m_mover.SetMoveTarget(m_memory.Center);
				m_mover.TurnTowards(m_memory.Center - m_transform->GetPosition(), deltaTime);
			}
			m_reactTimer += deltaTime;
			if (m_reactTimer >= m_discoverReactSeconds) {
				// 反応が終わった。戦闘態勢になり、周りへ伝える。
				EnterCombat(true);
			}
		}

		//----------------------------------------------------------------------------
		//! 着いた所で見回し、visitPointsなら捜索の地点も歩いて回る。
		//! @detail 1回見回すごとに次の地点へ歩く。地点が尽きたら、その場で見回し続ける。
		//----------------------------------------------------------------------------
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

			const MoveResult result = m_mover.MoveTowards(
				m_searchPoints[m_searchIndex], m_patrolSpeed, WaypointArriveDistance, true, true, false, deltaTime);
			if (result != MoveResult::Moving) {
				++m_searchIndex;
				StartLook();
			}
		}

		//----------------------------------------------------------------------------
		//! 巡回へ移る。
		//! @detail 戦闘明けの印・見回し・経路を解く。fromNearestWaypointでなければ、中断した地点から続ける。
		//----------------------------------------------------------------------------
		void EnemyController::EnterPatrol(bool fromNearestWaypoint) noexcept
		{
			m_state = State::Patrol;
			m_waitTimer = 0.0f;
			m_hasArrived = false;
			m_isAfterCombat = false;
			m_returnToNearest = false;
			m_isLooking = false;
			m_searchPoints.clear();
			m_mover.ResetProgress();
			m_mover.ClearPath();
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

		//----------------------------------------------------------------------------
		//! 警戒へ移る。
		//! @detail 見回しと経路を解く。巡回へ戻る時にどの地点から続けるかを覚えておく。
		//----------------------------------------------------------------------------
		void EnemyController::EnterCaution(bool returnToNearestWaypoint) noexcept
		{
			m_state = State::Caution;
			m_returnToNearest = returnToNearestWaypoint;
			m_isLooking = false;
			m_searchPoints.clear();
			m_mover.ResetProgress();
			m_mover.ClearPath();
		}

		//----------------------------------------------------------------------------
		//! targetを捜索しに行く。
		//! @detail 巡回へ戻る時は、いちばん近い地点から続ける。
		//----------------------------------------------------------------------------
		void EnemyController::EnterSearch(const Engine::Vector3& target, bool react, EnemyMemory::Source source) noexcept
		{
			m_state = State::Search;
			Remember(target, source);
			m_hasArrived = false;
			m_returnToNearest = true;
			m_reactTimer = react ? m_hearingReactSeconds : 0.0f;
			m_searchRetargets = 0;
			// 記録は直前の捜索1回分だけにする（前に調べた時の記録を、今回の結果と取り違えない）。
			m_lastSearchReport = SearchReport{};
			m_searchPoints.clear();
			m_isLooking = false;
			m_mover.ResetProgress();
			m_mover.ClearPath();
			// 確かめに行くと決めた分だけ視認係数を引き上げる（しきい値ちょうどで見失っても、着いてすぐ引き返さない）。
			m_vision->RaiseVisibility(m_searchVisibility);
		}

		//----------------------------------------------------------------------------
		//! 捜索の途中で行き先を変える。立ち止まり直しはしない。
		//! @detail 視認係数は、捜索に入った時と同じく引き上げる。
		//----------------------------------------------------------------------------
		void EnemyController::RetargetSearch(const Engine::Vector3& target, EnemyMemory::Source source) noexcept
		{
			// 同じ物音は2フレーム聞こえるので、行き先が実際に変わった時だけ向かい直す。
			if (Engine::Vector3::DistanceSquared(target, m_memory.Center) > RetargetMinDistanceSquared) {
				++m_searchRetargets;
				// 向かい直すので、前の行き先へ着いた時の記録は消す。
				m_lastSearchReport = SearchReport{};
				m_hasArrived = false;
				m_isLooking = false;
				m_searchPoints.clear();
				m_mover.ClearPath();
			}
			Remember(target, source);
			m_vision->RaiseVisibility(m_searchVisibility);
		}

		//----------------------------------------------------------------------------
		//! 発見へ移る。
		//! @detail 視認係数を100にし、反応の秒数を数え始める。
		//----------------------------------------------------------------------------
		void EnemyController::EnterDiscovered() noexcept
		{
			m_state = State::Discovered;
			m_reactTimer = 0.0f;
			m_isAfterCombat = false;
			m_returnToNearest = true;
			m_isLooking = false;
			m_searchPoints.clear();
			m_mover.ResetProgress();
			m_mover.ClearPath();
			// 見えていないのに発見になった時（隠れる瞬間を見られた時）は、視界が覚えている位置を使う。
			if (m_vision->HasLastSeenPosition()) {
				Remember(m_vision->GetLastSeenPosition(), EnemyMemory::Source::Sight);
			}
			m_vision->SetVisibility(EnemyVision::MaxVisibility);
		}

		//----------------------------------------------------------------------------
		//! 戦闘態勢へ移る。
		//! @detail ビヘイビアツリーと立ち位置をやり直し、視認係数を100にする。
		//! 発見の叫びは、alertAlliesで、最後に知った位置を持っている時だけ上げる。
		//----------------------------------------------------------------------------
		void EnemyController::EnterCombat(bool alertAllies) noexcept
		{
			m_state = State::Combat;
			m_combatTree.Reset(*this);
			ClearTactics();
			// 戦闘態勢へ戻るのは、見つけた・新しい位置を知った時なので、見失った後の受け持ちは消す。
			m_lost = LostDuty{};
			m_lostTimer = 0.0f;
			m_hasArrived = false;
			m_isAfterCombat = false;
			m_returnToNearest = true;
			m_isLooking = false;
			m_searchPoints.clear();
			m_mover.ResetProgress();
			m_mover.ClearPath();
			m_vision->SetVisibility(EnemyVision::MaxVisibility);
			// 聞いて戦闘態勢になった時は、見えればすぐ居場所を叫ぶ。自分で見つけた時は、発見の叫びの後、間隔をあける。
			m_spottedCalloutTimer = alertAllies ? m_tactics.SpottedCalloutInterval : 0.0f;
			if (!alertAllies || !m_memory.HasValue) {
				return;
			}
			// 発見の叫び。届いた起きている仲間が、少し遅れて戦闘態勢になる（眠っている仲間・止められている仲間は聞かない）。
			EmitCallout(static_cast<std::uint8_t>(Game::Manager::CalloutManager::Kind::Alert));
		}

		//----------------------------------------------------------------------------
		//! 追跡へ移る。
		//! @detail ビヘイビアツリーと立ち位置をやり直し、見失った後にもう見た所を空にする。
		//! 見失った後の受け持ちは続け、見張っている（様子を見ている）なら、見張る所・押さえている出口の決めた物も消さない。
		//----------------------------------------------------------------------------
		void EnemyController::EnterPursuit() noexcept
		{
			m_state = State::Pursuit;
			m_combatTree.Reset(*this);
			const bool keepsWatch = IsWatchingRole();
			const EnemyTactics::CurrentIntent intent = m_intent;
			const EnemyTactics::Decision decision = m_decision;
			const bool tacticArrived = m_tacticArrived;
			ClearTactics();
			if (keepsWatch) {
				m_intent = intent;
				m_decision = decision;
				m_tacticArrived = tacticArrived;
			}
			m_searchedPoints.clear();
			m_isLooking = false;
			m_searchPoints.clear();
			m_mover.ResetProgress();
			m_mover.ClearPath();
			// もう最後に知った位置に着いているなら、そこから周りを見て回る（見張っているなら見張り続ける）。
			if (m_hasArrived && !keepsWatch) {
				BeginLookAround();
			}
		}

		//----------------------------------------------------------------------------
		//! 追跡から、戦闘扱いを解いた捜索（戦闘明けの捜索）へ移る。
		//! @detail 最後に知った所を確かめた役（仲間のいない1人の時も）は、見つからないの知らせを上げ、同じ所を見張っていた仲間の戦闘扱いも解かせる。
		//----------------------------------------------------------------------------
		void EnemyController::EnterSearchAfterCombat() noexcept
		{
			if (m_lost.Role == LostRole::Investigator && m_memory.HasValue) {
				EmitCallout(static_cast<std::uint8_t>(Game::Manager::CalloutManager::Kind::AllClear));
			}
			// 見て回っている途中（地点・見回し）はそのまま続け、歩く速さと緩急だけが変わる。探す地点の宣言はやめる。
			m_state = State::Search;
			ClearTactics();
			m_lost = LostDuty{};
			m_isAfterCombat = true;
			m_returnToNearest = true;
			m_reactTimer = 0.0f;
			m_searchRetargets = 0;
			m_lastSearchReport = SearchReport{};
		}

		//----------------------------------------------------------------------------
		//! 確かめた仲間の「見つからない」を聞いて、戦闘扱いを解いた警戒（戦闘明け）へ移る。
		//! @detail 宣言と物陰・見張りの決めた物を消して立ち、視認係数を捜索に入る値以下へ下げる。
		//! その後は警戒の流れ（視認係数が0になれば、いちばん近い巡回地点から巡回へ戻る）。
		//----------------------------------------------------------------------------
		void EnemyController::EnterCautionAfterCombat() noexcept
		{
			ClearTactics();
			m_lost = LostDuty{};
			m_hasArrived = false;
			m_reactTimer = 0.0f;
			m_lostTimer = 0.0f;
			EnterCaution(true);
			m_isAfterCombat = true;
			if (m_vision && m_vision->GetVisibility() > m_searchThreshold) {
				m_vision->SetVisibility(m_searchThreshold);
			}
		}

		//----------------------------------------------------------------------------
		//! 着いた所から見て回る地点を決めて、見回しを始める。
		//! @detail 今いる所から前・左・右へレイを飛ばし、壁の手前までの範囲で地点を決める。
		//----------------------------------------------------------------------------
		void EnemyController::BeginLookAround() noexcept
		{
			m_searchIndex = 0;
			m_searchPoints.clear();
			m_mover.ResetProgress();
			m_mover.ClearPath();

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

		//----------------------------------------------------------------------------
		//! 1回の見回しを始める。
		//! @detail 最初に向く側・向く角度・止まって見る秒数を、この1回の分だけ決める。
		//----------------------------------------------------------------------------
		void EnemyController::StartLook() noexcept
		{
			m_isLooking = true;
			m_lookTimer = 0.0f;
			// 1回ごとに、最初に向く側・向く角度・止まって見る秒数を少しずつ変える。乱数は使わず、回数とEnemyごとの値から決める。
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
			m_mover.ResetProgress();
			m_mover.ClearPath();
		}

		//----------------------------------------------------------------------------
		//! 見回しの途中の時刻から、頭を向ける先と、そこへ寄せる秒数を決める。
		//! @detail 片側→止まる→反対側→止まる→正面の順に向ける。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 頭の向きを、このフレームの向ける先へ寄せ、視界へ渡す。
		//----------------------------------------------------------------------------
		void EnemyController::UpdateHead(float deltaTime) noexcept
		{
			m_lookYaw = Engine::Easing::SmoothDamp(m_lookYaw, m_lookTarget, m_lookVelocity, m_lookSmoothSeconds, deltaTime);
			if (m_vision) {
				m_vision->SetLookYaw(m_lookYaw);
			}
		}

		//----------------------------------------------------------------------------
		//! 頭をすぐ正面へ戻す。
		//! @detail 止めた時・眠った時・状態をやり直した時に使う。
		//----------------------------------------------------------------------------
		void EnemyController::ResetHead() noexcept
		{
			m_lookYaw = 0.0f;
			m_lookVelocity = 0.0f;
			m_lookTarget = 0.0f;
			if (m_vision) {
				m_vision->SetLookYaw(0.0f);
			}
		}

		//----------------------------------------------------------------------------
		//! 巡回路の最初の地点から、見回しの形をEnemyごとにずらす決まった値を作る。
		//----------------------------------------------------------------------------
		void EnemyController::UpdateLookSeed() noexcept
		{
			// 最初の巡回地点の座標から、0〜10の決まった値を作る（Enemyごとに見回しの形がずれ、そろって同じ向きを見ない）。
			if (m_waypoints.empty()) {
				m_lookSeed = 0.0f;
				return;
			}
			const Engine::Vector3& first = m_waypoints.front();
			m_lookSeed = Fraction(std::abs(first.x * 0.0137f + first.z * 0.0291f)) * 10.0f;
		}

		//----------------------------------------------------------------------------
		//! 体の向き（ヨー）を返す。
		//! @detail Transformの回転で+Zを向けた向きを水平にして測る。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 向かっている目標・今の経路と、捜索で見て回る地点などを、エディタのギズモとして床の上に描く。
		//! @detail 立ち位置・物陰・今の行動の文字・Playerについて知っている所（推定の中心と範囲）も描く。
		//----------------------------------------------------------------------------
		void EnemyController::OnDrawGizmos()
		{
			// 向かっている目標（白）・今の経路の残り（橙）・仲間から離れる半径は、体を動かす部品が描く。見て回る地点（水色）はここで描く。
			if (!m_transform) {
				return;
			}
			m_mover.DrawGizmos();
			DrawTacticsGizmos();
			DrawCoverGizmos();
			const Engine::Vector3 lift(0.0f, 2.0f, 0.0f);
			// 戦闘態勢・追跡の間は、今の行動（ビヘイビアツリーの走っている枝）を頭の上に出す。
			const std::string activity = GetActivityText();
			if (!activity.empty()) {
				Engine::Editor::Gizmos::Text(m_transform->GetPosition() + Engine::Vector3(0.0f, ActivityTextHeight, 0.0f),
					activity.c_str(), ActivityTextColor);
			}
			if (m_state == State::Search || m_state == State::Pursuit) {
				for (const Engine::Vector3& point : m_searchPoints) {
					Engine::Editor::Gizmos::Marker(point + lift, SearchPointColor, MarkerRadius);
				}
			}
			// Playerについて知っている所（推定の中心と、たぶんこの辺りの範囲）。巡回中は描かない。
			if (m_memory.HasValue && m_state != State::Patrol && m_state != State::Sleep) {
				const ImU32 color = m_memory.Origin == EnemyMemory::Source::Sight ? MemorySightColor
					: m_memory.Origin == EnemyMemory::Source::Callout ? MemoryCalloutColor
					: MemoryOtherColor;
				Engine::Editor::Gizmos::Marker(m_memory.Center + lift, color, MarkerRadius);
				const float radius = GetUncertaintyRadius();
				if (radius > 0.0f) {
					Engine::Editor::Gizmos::CircleXZ(m_memory.Center + lift, radius, color);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 速さ・待ち時間・捜索の値・視認係数のしきい値と緩急などをEnemyの調整値として、巡回路を1体ごとの置き方としてvisitorへ渡す。
		//! @detail 調整値はPropertyScope::Kind（種類ごとの値）で、「連携」「物陰」のまとまりも含む。
		//! 巡回路はPropertyScope::Instance（1体ごとの値）で渡し、表示するだけの値（今の行動・立ち位置の役・物陰・知っている所）も出す。
		//----------------------------------------------------------------------------
		void EnemyController::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			using Engine::Reflection::ReflectFloat;
			ReflectFloat(visitor, "patrolSpeed", "歩く速さ（巡回・捜索）", m_patrolSpeed, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetPatrolSpeed(value); });
			ReflectFloat(visitor, "chaseSpeed", "走る速さ（戦闘態勢・追跡）", m_chaseSpeed, { 0.0f, 300.0f, "%.1f" }, [this](float value) { SetChaseSpeed(value); });
			Engine::Reflection::ReflectAngle(visitor, "turnSpeed", "向きを変える速さの上限（度/秒）", m_mover.GetTuning().TurnSpeed, 10.0f, 1440.0f, [this](float value) { SetTurnSpeed(value); });
			ReflectFloat(visitor, "turnSmoothSeconds", "向きを変える時に上限まで加速する秒数", m_mover.GetTuning().TurnSmoothSeconds, { 0.0f, 1.0f, "%.2f" }, [this](float value) { SetTurnSmoothSeconds(value); });
			ReflectFloat(visitor, "waitSeconds", "巡回地点で立ち止まる秒数", m_waitSeconds, { 0.0f, 10.0f, "%.2f" }, [this](float value) { SetWaitSeconds(value); });
			ReflectFloat(visitor, "chaseStopDistance", "戦闘態勢で止まる距離", m_chaseStopDistance, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetChaseStopDistance(value); });
			ReflectFloat(visitor, "wakeUpSeconds", "眠りから覚めて起き上がる秒数", m_wakeUpSeconds, { 0.0f, 5.0f, "%.2f" }, [this](float value) { SetWakeUpSeconds(value); });
			ReflectFloat(visitor, "collapseVolume", "眠って倒れる音の音量", m_collapseVolume, { 0.0f, 1.0f, "%.2f" }, [this](float value) {
				if (std::isfinite(value)) {
					m_collapseVolume = std::clamp(value, 0.0f, 1.0f);
				}
			});
			// 倒れる音を鳴らす時刻。倒れるモーションで、膝・体が床に着く時刻に合わせてある。
			ReflectFloat(visitor, "collapseKneeSeconds", "倒れる音：眠ってから膝が床に着くまでの秒数", m_collapseKneeSeconds, { 0.0f, 5.0f, "%.2f" }, [this](float value) {
				SetCollapseSoundTiming(value, m_collapseBodySeconds, m_collapseKneeVolumeRate);
			});
			ReflectFloat(visitor, "collapseBodySeconds", "倒れる音：眠ってから体が床に着くまでの秒数", m_collapseBodySeconds, { 0.0f, 5.0f, "%.2f" }, [this](float value) {
				SetCollapseSoundTiming(m_collapseKneeSeconds, value, m_collapseKneeVolumeRate);
			});
			ReflectFloat(visitor, "collapseKneeVolumeRate", "倒れる音：膝の音の大きさ（体の音に対する割合。0で鳴らさない）", m_collapseKneeVolumeRate, { 0.0f, 1.0f, "%.2f" }, [this](float value) {
				SetCollapseSoundTiming(m_collapseKneeSeconds, m_collapseBodySeconds, value);
			});
			ReflectFloat(visitor, "holdDistance", "射撃を始める距離（射程。0なら撃たない）", m_holdDistance, { 0.0f, 1000.0f, "%.0f" }, [this](float value) { SetHoldDistance(value); });
			// 歩き方（ステアリング）。
			ReflectFloat(visitor, "pathLookAhead", "経路の先を見る距離（角を丸く回る）", m_mover.GetTuning().PathLookAhead, { 0.0f, 150.0f, "%.1f" }, [this](float value) { SetPathLookAhead(value); });
			ReflectFloat(visitor, "moveAcceleration", "歩く・走る速さを変える加速度（0で一瞬）", m_mover.GetTuning().MoveAcceleration, { 0.0f, 2000.0f, "%.0f" }, [this](float value) { SetMoveAcceleration(value); });
			ReflectFloat(visitor, "arriveSlowDistance", "行き先の手前で減速を始める距離（0で減速しない）", m_mover.GetTuning().ArriveSlowDistance, { 0.0f, 300.0f, "%.1f" }, [this](float value) { SetArriveSlowDistance(value); });
			ReflectFloat(visitor, "separationRadius", "仲間から離れる半径", m_mover.GetTuning().SeparationRadius, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetSeparation(value, m_mover.GetTuning().SeparationStrength); });
			ReflectFloat(visitor, "separationStrength", "仲間から離れる速さの上限（0で離れない）", m_mover.GetTuning().SeparationStrength, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetSeparation(m_mover.GetTuning().SeparationRadius, value); });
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
			// 連携（声と推定の広がり）。後で難易度の段階として束ごと差し替える。
			if (visitor.BeginGroup("連携")) {
				ReflectFloat(visitor, "alertRadius", "声の届く半径（発見・居場所の叫び）", m_tactics.AlertRadius, { 0.0f, 3000.0f, "%.0f" }, [this](float value) { SetAlertRadius(value); });
				ReflectFloat(visitor, "calloutDelay", "声が仲間に届くまでの秒数", m_tactics.CalloutDelay, { 0.0f, 3.0f, "%.2f" }, [this](float value) { SetCalloutDelay(value); });
				ReflectFloat(visitor, "spottedCalloutInterval", "見ている間に居場所を叫ぶ間隔（秒）", m_tactics.SpottedCalloutInterval, { 0.05f, 5.0f, "%.2f" }, [this](float value) { SetSpottedCalloutInterval(value); });
				float calloutUncertainty = m_tactics.CalloutUncertainty;
				float assumedTargetSpeed = m_tactics.AssumedTargetSpeed;
				float maxUncertainty = m_tactics.MaxUncertainty;
				bool uncertaintyChanged = visitor.Float("calloutUncertainty", "声で知った位置の最初のあいまいさ（半径）", calloutUncertainty, { 0.0f, 300.0f, "%.0f" });
				uncertaintyChanged |= visitor.Float("assumedTargetSpeed", "知ってから主人公が動いたと見る速さ", assumedTargetSpeed, { 0.0f, 400.0f, "%.0f" });
				uncertaintyChanged |= visitor.Float("maxUncertainty", "あいまいさの上限（半径）", maxUncertainty, { 0.0f, 2000.0f, "%.0f" });
				if (uncertaintyChanged) {
					SetUncertaintyParameters(calloutUncertainty, assumedTargetSpeed, maxUncertainty);
				}
				// 立ち位置（見えていない間の役）。
				visitor.Bool("useHoldExit", "出口を押さえる", m_tactics.UseHoldExit);
				visitor.Bool("useFlank", "回り込む", m_tactics.UseFlank);
				visitor.Bool("useSplitSearch", "見失った後、仲間と探す所を分ける", m_tactics.UseSplitSearch);
				const auto positive = [](float& target) {
					return [&target](float value) {
						if (std::isfinite(value) && value >= 0.0f) {
							target = value;
						}
					};
				};
				ReflectFloat(visitor, "tacticDecideInterval", "役を決め直す間隔（秒）", m_tactics.DecideInterval, { 0.05f, 5.0f, "%.2f" }, positive(m_tactics.DecideInterval));
				ReflectFloat(visitor, "tacticCommitSeconds", "一度決めた役を続ける秒数", m_tactics.CommitSeconds, { 0.0f, 10.0f, "%.2f" }, positive(m_tactics.CommitSeconds));
				ReflectFloat(visitor, "tacticJumpDistance", "推定がこれだけ動いたらすぐ決め直す距離", m_tactics.RedecideJumpDistance, { 0.0f, 1000.0f, "%.0f" }, positive(m_tactics.RedecideJumpDistance));
				ReflectFloat(visitor, "freshSightSeconds", "見失ってからまっすぐ追う秒数", m_tactics.FreshSightSeconds, { 0.0f, 10.0f, "%.2f" }, positive(m_tactics.FreshSightSeconds));
				ReflectFloat(visitor, "intentRepeatSeconds", "行き先の宣言を念押しする間隔（秒）", m_tactics.IntentRepeatSeconds, { 0.1f, 10.0f, "%.2f" }, positive(m_tactics.IntentRepeatSeconds));
				ReflectFloat(visitor, "intentForgetSeconds", "聞いた宣言を忘れる秒数", m_tactics.IntentForgetSeconds, { 0.1f, 20.0f, "%.2f" }, positive(m_tactics.IntentForgetSeconds));
				ReflectFloat(visitor, "exitMarginSeconds", "出口へ主人公より先に着くべき秒数", m_tactics.ExitMarginSeconds, { 0.0f, 10.0f, "%.2f" }, positive(m_tactics.ExitMarginSeconds));
				ReflectFloat(visitor, "holdExitMaxSeconds", "出口を押さえ続ける推定の古さ（秒）", m_tactics.HoldMaxSeconds, { 0.0f, 60.0f, "%.1f" }, positive(m_tactics.HoldMaxSeconds));
				ReflectFloat(visitor, "flankMinAngle", "回り込む時、仲間と違えるべき入る向きの角度（度）", m_tactics.FlankMinAngleDegrees, { 0.0f, 180.0f, "%.0f" }, positive(m_tactics.FlankMinAngleDegrees));
				ReflectFloat(visitor, "flankMaxAge", "回り込むのをやめる推定の古さ（秒）", m_tactics.FlankMaxAge, { 0.0f, 30.0f, "%.1f" }, positive(m_tactics.FlankMaxAge));
				ReflectFloat(visitor, "flankRadius", "開けた所で回り込む点の、推定の中心からの距離", m_tactics.FlankRadius, { 0.0f, 600.0f, "%.0f" }, positive(m_tactics.FlankRadius));
				ReflectFloat(visitor, "searchMinRadius", "見失った後に探す地点を選ぶ範囲（推定の中心からの道のり）", m_tactics.SearchMinRadius, { 0.0f, 2000.0f, "%.0f" }, positive(m_tactics.SearchMinRadius));
				// 見失った後（いちばん近い1人だけが確かめ、ほかは見張る）。
				visitor.Bool("useSingleInvestigator", "見失った後、いちばん近い1人だけが確かめに行き、ほかは見張る", m_tactics.UseSingleInvestigator);
				ReflectFloat(visitor, "lostConfirmSeconds", "見えないまま、知ってからこの秒数で見失ったとみなす", m_tactics.LostConfirmSeconds, { 0.0f, 10.0f, "%.2f" }, positive(m_tactics.LostConfirmSeconds));
				ReflectFloat(visitor, "claimSameSpotRadius", "確かめる役を比べる、仲間の知る位置との距離", m_tactics.ClaimSameSpotRadius, { 0.0f, 1000.0f, "%.0f" }, positive(m_tactics.ClaimSameSpotRadius));
				ReflectFloat(visitor, "watchCoverMaxRange", "見張りの物陰の、最後に知った所からの距離の上限", m_tactics.WatchCoverMaxRange, { 0.0f, 2000.0f, "%.0f" }, positive(m_tactics.WatchCoverMaxRange));
				visitor.EndGroup();
			}
			// 物陰で撃ち合う（見えている間）。後で難易度の段階として束ごと差し替える。
			if (visitor.BeginGroup("物陰")) {
				const auto positive = [](float& target) {
					return [&target](float value) {
						if (std::isfinite(value) && value >= 0.0f) {
							target = value;
						}
					};
				};
				visitor.Bool("useCover", "物陰に隠れて撃ち合う", m_tactics.UseCover);
				ReflectFloat(visitor, "coverMaxTravel", "物陰までの道のりの上限", m_tactics.CoverMaxTravel, { 0.0f, 2000.0f, "%.0f" }, positive(m_tactics.CoverMaxTravel));
				ReflectFloat(visitor, "coverMinRange", "主人公にこれより近い物陰は使わない", m_tactics.CoverMinRange, { 0.0f, 1000.0f, "%.0f" }, positive(m_tactics.CoverMinRange));
				ReflectFloat(visitor, "coverPreferredRange", "物陰を選ぶ時に好む主人公との距離", m_tactics.CoverPreferredRange, { 0.0f, 1000.0f, "%.0f" }, positive(m_tactics.CoverPreferredRange));
				ReflectFloat(visitor, "coverKeepSeconds", "見失ってから物陰に留まる秒数", m_tactics.CoverKeepSeconds, { 0.0f, 30.0f, "%.1f" }, positive(m_tactics.CoverKeepSeconds));
				ReflectFloat(visitor, "coverHideSeconds", "隠れる秒数", m_tactics.CoverHideSeconds, { 0.0f, 10.0f, "%.2f" }, positive(m_tactics.CoverHideSeconds));
				ReflectFloat(visitor, "coverHideSpread", "隠れる秒数の揺れ幅（±）", m_tactics.CoverHideSpread, { 0.0f, 5.0f, "%.2f" }, positive(m_tactics.CoverHideSpread));
				ReflectFloat(visitor, "coverExposeMaxSeconds", "身を出している秒数の上限", m_tactics.CoverExposeMaxSeconds, { 0.1f, 10.0f, "%.2f" }, positive(m_tactics.CoverExposeMaxSeconds));
				visitor.Int("coverBurstsPerExpose", "1回身を出して撃つ連射の数", m_tactics.CoverBurstsPerExpose, 1, 10);
				ReflectFloat(visitor, "coverRecheckInterval", "物陰を見直す間隔（秒）", m_tactics.CoverRecheckInterval, { 0.05f, 5.0f, "%.2f" }, positive(m_tactics.CoverRecheckInterval));
				visitor.Int("coverReloadBelow", "隠れている間に弾倉を替える残りの弾数", m_tactics.CoverReloadBelow, 0, 100);
				visitor.EndGroup();
			}

			// 状態ごとの緩急。上がる倍率と、見えていない間に1秒で下がる量。
			visitor.Float("cautionRiseMultiplier", "上がる倍率（巡回・警戒）", m_cautionRiseMultiplier, { 0.0f, 5.0f, "%.2f" });
			visitor.Float("searchRiseMultiplier", "上がる倍率（捜索）", m_searchRiseMultiplier, { 0.0f, 5.0f, "%.2f" });
			visitor.Float("afterCombatRiseMultiplier", "上がる倍率（戦闘明けの捜索）", m_afterCombatRiseMultiplier, { 0.0f, 5.0f, "%.2f" });
			visitor.Float("cautionDecay", "毎秒下がる量（警戒）", m_cautionDecay, { 0.0f, 100.0f, "%.1f" });
			visitor.Float("searchDecay", "毎秒下がる量（捜索・着いた後）", m_searchDecay, { 0.0f, 100.0f, "%.1f" });
			visitor.Float("combatDecay", "毎秒下がる量（戦闘態勢）", m_combatDecay, { 0.0f, 100.0f, "%.1f" });
			visitor.Float("pursuitDecay", "毎秒下がる量（追跡）", m_pursuitDecay, { 0.0f, 100.0f, "%.1f" });
			visitor.Float("afterCombatDecay", "毎秒下がる量（戦闘明けの捜索）", m_afterCombatDecay, { 0.0f, 100.0f, "%.1f" });

			visitor.SetScope(Engine::Reflection::PropertyScope::Instance);
			// 表示するだけの値（保存しない）。戦闘態勢・追跡の間の、今の行動。
			if (const std::string activity = GetActivityText(); !activity.empty()) {
				visitor.Text("今の行動", activity);
			}
			if (const std::string tactic = GetTacticText(); !tactic.empty()) {
				visitor.Text("立ち位置の役", tactic);
			}
			if (const std::string lostDuty = GetLostDutyText(); !lostDuty.empty()) {
				visitor.Text("見失った後", lostDuty);
			}
			if (const std::string cover = GetCoverText(); !cover.empty()) {
				visitor.Text("物陰", cover);
			}
			if (m_memory.HasValue) {
				char memoryText[96];
				std::snprintf(memoryText, sizeof(memoryText), "%s・%.1f 秒前・半径 %.0f",
					EnemyMemory::GetSourceName(m_memory.Origin),
					m_memory.GetAge(Game::Manager::CalloutManager::Instance().GetNow()), GetUncertaintyRadius());
				visitor.Text("主人公を知っている所", memoryText);
			}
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

		//----------------------------------------------------------------------------
		//! 巡回路だけを差し替える。今いる位置と状態はそのまま。
		//! @detail プレイの途中で止めて、エディタで巡回路を変えた時に使う。
		//----------------------------------------------------------------------------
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
			m_mover.ResetProgress();
			m_mover.ClearPath();
		}

		//----------------------------------------------------------------------------
		//! 巡回路を差し替え、最初の地点に立って次の地点を向いた状態から巡回をやり直す。
		//! @detail 読み込み時と、最初の配置で巡回路を変えた時に使う。
		//----------------------------------------------------------------------------
		void EnemyController::SetWaypoints(std::vector<Engine::Vector3> waypoints)
		{
			// 眠っていたら起こしてから巡回をやり直す（視界を塞いだまま歩き出さない）。
			ResetSleep();
			m_waypoints = std::move(waypoints);
			// Initと同じく、最初の地点に立ち、次の地点を向いた状態から巡回をやり直す。
			if (m_transform && !m_waypoints.empty()) {
				m_transform->SetPosition(m_waypoints[0]);
				if (m_waypoints.size() >= 2) {
					m_mover.FaceImmediately(m_waypoints[1] - m_waypoints[0]);
				}
				m_baseHeight = m_transform->GetPosition().y;
			}
			EnterPatrol(false);
			m_targetIndex = m_waypoints.size() >= 2 ? 1 : 0;
			m_mover.StopWalking();
			UpdateLookSeed();
			ResetHead();
		}
	} // namespace Component
} // namespace Game
