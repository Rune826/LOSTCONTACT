//! @file EnemyController.h
//! @brief Enemyの状態（巡回〜追跡・眠り）と動きを受け持つEnemyControllerコンポーネント

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "../../../Engine/AI/BehaviorTree.h"

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"
#include "EnemyCover/EnemyCover.h"
#include "EnemyMemory.h"
#include "EnemyMover/EnemyMover.h"
#include "EnemyTactics/EnemyTactics.h"
#include "EnemyTactics/EnemyTacticsTuning.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Engine {
	namespace Component {
		class CapsuleCollider;
	}
	namespace Resource {
		class SoundResource;
	}
}

namespace Game {
	namespace Component {
		class EnemyVision;

		//! Enemyの巡回・警戒・捜索・発見・戦闘態勢・追跡を受け持つ。
		//! @detail 同じGameObjectのEnemyVisionが持つ視認係数（0～100）から状態を決める。
		//!
		//! 通常は巡回路を歩き、気づきかけたら立ち止まって確かめ（警戒）、さらに気づくと見えた位置まで歩いて確かめに来る（捜索）。
		//! 視認係数が発見の値を超えると100になり、短く反応してから（発見）走って追う（戦闘態勢）。
		//! 見失うと視認係数が下がり、最後に知った位置の周りを探す（追跡）。さらに下がると戦闘扱いを解いて、捜索→警戒→巡回の順に戻る。
		//! 仲間と一緒に見失った時は、最後に知った位置にいちばん近い1人だけが確かめに行き、ほかは見張る（誰が近いかは声の名乗りで比べる）。
		//! 確かめた1人が見つけられなければ、見つからないの知らせで、見張っていた仲間も戦闘扱いを解いて警戒→巡回へ戻る。
		//! 視認係数の上がる倍率と下がる速さは状態ごとに違い、毎フレームEnemyVisionへ渡す。
		//!
		//! 巡回・警戒・捜索中に物音（NoiseManager）や眠っている仲間に気づくと、その地点を捜索しに行く。
		//! 自分の目で見て戦闘態勢になった時は、周りの仲間へ伝えて戦闘態勢にする。戦闘扱いの誰かが見えている間は、戦闘扱いの全員が今の位置を知る。
		//! 麻酔銃が当たると、その場で眠って何も見ず・聞かず、起きると撃たれた位置の方を向いて警戒から再開する。
		//!
		//! 移動は、行き先までの経路をNavigationManagerのナビゲーションメッシュから引き、経路の少し先の点へ向かってTransformへ直接書いて進む
		//! （壁や物を回り込み、角は丸く回る）。動き出しは加速し、行き先の手前で減速して止まる。近くの仲間からは離れる向きに押して間を空ける。
		//! 経路が無い（つながっていない）時は、次の行動へ移る。壁との押し戻しは安全策として残る（ColliderManager）。
		//! 見回す時は体（Transform）を止めて、頭の向き（GetLookYaw）だけで左右を見る。視界はEnemyVisionが頭の向きに合わせる。
		//!
		//! 関数の定義は、EnemyController.cpp（状態の移り変わり）・EnemyControllerCombat.cpp（戦闘態勢・追跡の中身）・
		//! EnemyControllerTactics.cpp（見えていない間の立ち位置）・EnemyControllerCover.cpp（物陰で撃ち合う）に分かれている。
		class EnemyController final : public Engine::Component::Component {
		public:
			//! 状態。
			enum class State {
				Patrol,		//!< 巡回路を歩いている。視認係数は0。
				Caution,	//!< 警戒。気づきかけ。立ち止まって確かめている（警戒態勢）。
				Search,		//!< 捜索。見えた位置・音の地点・眠った仲間のそばへ歩いて行き、周りを見回している。
				Discovered,	//!< 発見。視認係数が100になり、立ち止まって反応している。終わると戦闘態勢になる。
				//! 戦闘態勢。射程の外なら走って近づき、Playerが見えている間は止まって銃を構える（撃つのはEnemyGun）。
				//! 見失っても最後に知った位置までは走る。触れても捕まえない（負けは体力が尽きた時だけ）。
				Combat,
				Pursuit,	//!< 追跡。見失って視認係数が下がり、最後に知った位置の周りを探している（戦闘扱いのまま）。
				Sleep,		//!< 麻酔銃で眠っている。動かず、見ず、聞かない。
			};

			//! 状態をまとめた態勢。
			//! @detail 警戒態勢は警戒（Caution）の間だけで、捜索は非戦闘に入れる。
			enum class AlertLevel {
				Normal,		//!< 非戦闘（巡回・捜索・眠り）
				Caution,	//!< 警戒態勢（警戒）
				Combat,		//!< 戦闘（発見・戦闘態勢・追跡）
			};

			//  巡回路を受け取って作る。
			//! @param [in] waypoints 巡回する地点（足元の高さ）。先頭の地点から2番目の地点へ向かって歩き始める
			explicit EnemyController(std::vector<Engine::Vector3> waypoints) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void Uninit() override;

			//! 今の状態を返す。
			//! @return 今の状態
			State GetState() const noexcept { return m_state; }
			//  今の状態をまとめた態勢を返す。
			//! @return 今の態勢
			AlertLevel GetAlertLevel() const noexcept;
			//! 戦闘扱い（発見・戦闘態勢・追跡）かを返す。
			//! @retval true  戦闘扱い
			//! @retval false 非戦闘・警戒態勢
			bool IsInCombat() const noexcept { return GetAlertLevel() == AlertLevel::Combat; }
			//! 一度戦闘になった後、まだ巡回へ戻り切っていないか（戦闘明けの捜索・警戒）を返す。
			//! @retval true  戦闘明けで、まだ巡回へ戻り切っていない
			//! @retval false そうでない
			bool IsAfterCombat() const noexcept { return m_isAfterCombat; }
			//  走って動く状態かを返す。
			//! @retval true  戦闘態勢（出口で構えて待っている間を除く）と、追跡で最後に知った位置へ向かう間
			//! @retval false 歩く・止まっている状態
			bool IsRunningPace() const noexcept;

			//! 直前の捜索で、行き先へ向かい終えた時の記録（自己検証・調査用）。
			//! @detail 着いたのか阻まれたのかと、その時の行き先・位置。
			struct SearchReport {
				bool HasValue = false;									//!< 記録があるか
				bool Arrived = false;									//!< false なら阻まれた（一定時間、目標へ近づけなかった）
				Engine::Vector3 Target = Engine::Vector3::Zero;		//!< 終えた時の行き先
				Engine::Vector3 EndPosition = Engine::Vector3::Zero;	//!< 終えた時の自分の位置
				int Retargets = 0;										//!< 向かっている間に別の物音などで行き先を変えた回数
			};
			//! 直前の捜索の記録を返す。
			//! @return 直前の捜索の記録。まだ向かい終えていなければHasValueがfalse
			const SearchReport& GetLastSearchReport() const noexcept { return m_lastSearchReport; }

			//  止めるかを設定する。
			//! @param [in] halted trueの間は移動も向き直りも状態の変化もしない。止めた時は頭を正面へ戻す
			void SetHalted(bool halted) noexcept;
			//! 止められているかを返す。
			//! @retval true  止められている
			//! @retval false 動いている
			bool IsHalted() const noexcept { return m_isHalted; }

			//! 頭の向き（体＝Transformの向きからのずれ）を返す。
			//! @detail 見回しでは体を止めて頭と上半身だけを向け、向きを変える時は頭が先に行き先を向く。
			//! 視界（EnemyVision）はこの向きに付いて動き、見た目（CharacterFigure）は上半身・首・頭へ配分して回す。
			//! @return 頭の向き（ラジアン。+Xの側へ向くと正）
			float GetLookYaw() const noexcept { return m_lookYaw; }
			//! その場で見回している途中か（体を止めて、頭と上半身で左右を見ている）を返す。
			//! @retval true  見回している途中
			//! @retval false 見回していない
			bool IsLookingAround() const noexcept { return m_isLooking; }

			//! 歩かずに、その場で体（Transform）の向きを変えている様子。
			//! @detail 角度はラジアンで、+Xの側へ回ると正（頭の向きと同じ）。
			//! 見た目（CharacterFigure）が、足を踏み替えて回るモーションの再生位置を、体が回った角度に合わせるのに使う。
			using InPlaceTurn = EnemyMover::InPlaceTurn;
			//! その場の向き替えの様子を返す。
			//! @return その場の向き替えの様子
			const InPlaceTurn& GetInPlaceTurn() const noexcept { return m_mover.GetInPlaceTurn(); }

			//  巡回・捜索で歩く速さを設定する。
			//! @param [in] speed 歩く速さ（units/s）。負・有限でない値は無視する
			void SetPatrolSpeed(float speed) noexcept;
			//! 巡回・捜索で歩く速さを返す。
			//! @return 歩く速さ（units/s）
			float GetPatrolSpeed() const noexcept { return m_patrolSpeed; }
			//  戦闘態勢・追跡で走る速さを設定する。
			//! @param [in] speed 走る速さ（units/s）。負・有限でない値は無視する
			void SetChaseSpeed(float speed) noexcept;
			//! 戦闘態勢・追跡で走る速さを返す。
			//! @return 走る速さ（units/s）
			float GetChaseSpeed() const noexcept { return m_chaseSpeed; }
			//  向きを変える速さの上限を設定する。
			//! @param [in] radiansPerSecond 向きを変える速さの上限（ラジアン/秒）。0以下・有限でない値は無視する
			void SetTurnSpeed(float radiansPerSecond) noexcept;
			//! 向きを変える速さの上限を返す。
			//! @return 向きを変える速さの上限（ラジアン/秒）
			float GetTurnSpeed() const noexcept { return m_mover.GetTuning().TurnSpeed; }
			//  向きを変える時に、止まった所から上限の速さまで加速する秒数を設定する。
			//! @param [in] seconds 加速する秒数（止まる手前の減速も同じ緩さ）。0なら等速で回る。負・有限でない値は無視する
			void SetTurnSmoothSeconds(float seconds) noexcept;
			//  巡回の各地点で立ち止まる秒数を設定する。
			//! @param [in] seconds 立ち止まる秒数。負・有限でない値は無視する
			void SetWaitSeconds(float seconds) noexcept;
			//  歩き方（ステアリング）の、経路を先へたどって向かう点までの距離を設定する。
			//! @param [in] distance 向かう点までの距離。負・有限でない値は無視する
			void SetPathLookAhead(float distance) noexcept;
			//! 経路を先へたどって向かう点までの距離を返す。
			//! @return 向かう点までの距離
			float GetPathLookAhead() const noexcept { return m_mover.GetTuning().PathLookAhead; }
			//  速さを変える加速度の上限を設定する。
			//! @param [in] acceleration 加速度の上限（units/s²。0なら一瞬で変わる）。負・有限でない値は無視する
			void SetMoveAcceleration(float acceleration) noexcept;
			//! 速さを変える加速度の上限を返す。
			//! @return 加速度の上限（units/s²）
			float GetMoveAcceleration() const noexcept { return m_mover.GetTuning().MoveAcceleration; }
			//  行き先の手前で減速を始める距離を設定する。
			//! @param [in] distance 減速を始める距離（0なら減速しない）。負・有限でない値は無視する
			void SetArriveSlowDistance(float distance) noexcept;
			//! 行き先の手前で減速を始める距離を返す。
			//! @return 減速を始める距離
			float GetArriveSlowDistance() const noexcept { return m_mover.GetTuning().ArriveSlowDistance; }
			//  仲間から離れる半径と、離れる速さの上限を設定する。
			//! @param [in] radius   仲間から離れる半径
			//! @param [in] strength 離れる速さの上限（units/s。0なら離れない）
			void SetSeparation(float radius, float strength) noexcept;
			//! 仲間から離れる半径を返す。
			//! @return 仲間から離れる半径
			float GetSeparationRadius() const noexcept { return m_mover.GetTuning().SeparationRadius; }
			//! 仲間から離れる速さの上限を返す。
			//! @return 離れる速さの上限（units/s）
			float GetSeparationStrength() const noexcept { return m_mover.GetTuning().SeparationStrength; }
			//! 今の歩く速さを返す。
			//! @return 今の歩く速さ（加減速の途中の値。止まっていれば0）
			float GetMoveSpeed() const noexcept { return m_mover.GetMoveSpeed(); }
			//  Playerが見えている戦闘態勢中に、これ以上は近づかない水平距離を設定する。
			//! @param [in] distance 近づかない水平距離。負・有限でない値は無視する
			void SetChaseStopDistance(float distance) noexcept;
			//! Playerが見えている戦闘態勢中に、これ以上は近づかない水平距離を返す。
			//! @return 近づかない水平距離
			float GetChaseStopDistance() const noexcept { return m_chaseStopDistance; }
			//  射撃を始める距離（射程）を設定する。
			//! @param [in] distance 射程。Playerが見えている戦闘態勢中に、この水平距離の内側なら、近づかずに止まって銃を構える。0なら構えない
			void SetHoldDistance(float distance) noexcept;
			//! 射撃を始める距離（射程）を返す。
			//! @return 射程。0なら構えない
			float GetHoldDistance() const noexcept { return m_holdDistance; }
			//! 銃を構えているかを返す（直前のUpdate）。
			//! @detail 見た目が、構えのモーションを重ねるのに使う。
			//! @retval true  戦闘態勢で、Playerが見えていて、射程の内側で止まって銃を構えている（出口で構えて待つ間・物陰から身を出している間も）
			//! @retval false 構えていない
			bool IsAiming() const noexcept { return m_isAiming; }
			//! 構えていて、さらにPlayerの方を向き終えているか（撃ってよいか）を返す。
			//! @detail EnemyGunが読む。
			//! @retval true  撃ってよい
			//! @retval false 撃たない
			bool IsReadyToFire() const noexcept { return m_isReadyToFire; }
			//  捜索で見て回る範囲と、各地点で見回す秒数を設定する。
			//! @param [in] radius      見て回る範囲。0以下・有限でなければ、両方とも変えない
			//! @param [in] lookSeconds 1回の見回しの秒数。負・有限でなければ、両方とも変えない
			void SetSearchParameters(float radius, float lookSeconds) noexcept;
			//  物音を聞いてから、立ち止まって音の方を向いている秒数を設定する。
			//! @param [in] seconds 立ち止まる秒数。負・有限でない値は無視する
			void SetHearingReactSeconds(float seconds) noexcept;

			//  視認係数のしきい値を設定する。
			//! @param [in] search    捜索に入る値（これを超えると捜索）
			//! @param [in] discover  発見の値（非戦闘でこれ以上なら発見）
			//! @param [in] pursuit   追跡に移る値（戦闘態勢でこれを下回ると追跡）
			//! @param [in] combatEnd 戦闘扱いを解く値（追跡でこれを下回ると捜索へ戻る）
			void SetThresholds(float search, float discover, float pursuit, float combatEnd) noexcept;
			//! 捜索に入る視認係数を返す。
			//! @return 捜索に入る値（これを超えると捜索）
			float GetSearchThreshold() const noexcept { return m_searchThreshold; }
			//! 発見になる視認係数を返す。
			//! @return 発見の値（非戦闘でこれ以上なら発見）
			float GetDiscoverThreshold() const noexcept { return m_discoverThreshold; }
			//! 追跡に移る視認係数を返す。
			//! @return 追跡に移る値（戦闘態勢でこれを下回ると追跡）
			float GetPursuitThreshold() const noexcept { return m_pursuitThreshold; }
			//! 戦闘扱いを解く視認係数を返す。
			//! @return 戦闘扱いを解く値（追跡でこれを下回ると捜索へ戻る）
			float GetCombatEndThreshold() const noexcept { return m_combatEndThreshold; }
			//  捜索に入った時に、視認係数を引き上げる値を設定する。
			//! @param [in] level 引き上げる値（物音・眠った仲間に気づいた時も）。0〜最大に収める。有限でなければ何もしない
			void SetSearchVisibility(float level) noexcept;
			//! 捜索に入った時に、視認係数を引き上げる値を返す。
			//! @return 引き上げる値
			float GetSearchVisibility() const noexcept { return m_searchVisibility; }
			//  発見してから戦闘態勢になるまで、立ち止まって反応している秒数を設定する。
			//! @param [in] seconds 反応している秒数。負・有限でない値は無視する
			void SetDiscoverReactSeconds(float seconds) noexcept;
			//! 発見してから戦闘態勢になるまで、立ち止まって反応している秒数を返す。
			//! @return 反応している秒数
			float GetDiscoverReactSeconds() const noexcept { return m_discoverReactSeconds; }
			//  戦闘態勢で見失ってから、視認係数が100のまま下がらない秒数を設定する。
			//! @param [in] seconds 下がらない秒数。負・有限でない値は無視する
			void SetCombatHoldSeconds(float seconds) noexcept;
			//! 戦闘態勢で見失ってから、視認係数が100のまま下がらない秒数を返す。
			//! @return 下がらない秒数
			float GetCombatHoldSeconds() const noexcept { return m_combatHoldSeconds; }

			//  麻酔銃が当たった時に呼び、seconds秒眠らせる。
			//! @param [in] seconds         眠る秒数。0以下・有限でなければ何もしない
			//! @param [in] shooterPosition 撃った相手の位置。起きるとこの方を向いて警戒になる
			void Sleep(float seconds, const Engine::Vector3& shooterPosition) noexcept;
			//! 眠っているかを返す。
			//! @retval true  眠っている
			//! @retval false 起きている
			bool IsSleeping() const noexcept { return m_state == State::Sleep; }
			//! 眠りの残りの秒数を返す。
			//! @return 眠りの残りの秒数
			float GetSleepRemaining() const noexcept { return m_sleepTimer; }
			//! これまでに眠った回数を返す。
			//! @detail 眠っている仲間に気づいたかを、眠り1回ごとに覚えるために使う。
			//! @return 眠った回数
			std::uint32_t GetSleepCount() const noexcept { return m_sleepCount; }
			//  眠りをすぐに解き、見る状態へ戻して巡回を続ける（警戒にはしない）。
			void ResetSleep() noexcept;
			//  状態を巡回へ戻し、戦闘扱い・捜索の途中の記録を消す（位置と巡回の進み具合はそのまま）。
			void ResetState() noexcept;
			//  起きた時の視認係数を設定する。
			//! @param [in] level 起きた時の視認係数（0～100に収める）。有限でなければ何もしない
			void SetWakeVisibility(float level) noexcept;
			//  眠って倒れる時に鳴らす音と、その大きさを設定する。
			//! @param [in] path   鳴らす音のファイル。無ければ鳴らさない
			//! @param [in] volume 大きさ（0～1に収める）。有限でなければ今の大きさのまま
			void SetCollapseSound(std::filesystem::path path, float volume);
			//  倒れる音を鳴らす時刻（眠ってからの秒数）を設定する。
			//! @param [in] kneeSeconds    倒れるモーションで、膝が床に着く時刻。負・有限でなければ変えない
			//! @param [in] bodySeconds    倒れるモーションで、体が床に着く時刻。負・有限でなければ変えない
			//! @param [in] kneeVolumeRate 膝の音の大きさ（体の音に対する割合 0～1。0なら膝では鳴らさない）。有限でなければ変えない
			void SetCollapseSoundTiming(float kneeSeconds, float bodySeconds, float kneeVolumeRate) noexcept;
			//! 倒れるモーションで、膝が床に着く時刻を返す。
			//! @return 眠ってからの秒数
			float GetCollapseKneeSeconds() const noexcept { return m_collapseKneeSeconds; }
			//! 倒れるモーションで、体が床に着く時刻を返す。
			//! @return 眠ってからの秒数
			float GetCollapseBodySeconds() const noexcept { return m_collapseBodySeconds; }
			//! 倒れる音を読めているかを返す（自己検証で、鳴らせる状態かを確かめる）。
			//! @retval true  読めている
			//! @retval false 読めていない（パスが無い・ファイルが無い）
			bool HasCollapseSound() const noexcept { return m_collapseSound != nullptr; }
			//! 倒れる音を鳴らそうとした回数を返す（自己検証用）。
			//! @return 鳴らそうとした回数（膝と体を別に数える。消音中・音が無い時も数える）
			std::uint32_t GetCollapseSoundPlayCount() const noexcept { return m_collapseSoundPlayCount; }
			//  眠りから覚めて、起き上がるまでの秒数を設定する。
			//! @param [in] seconds 起き上がるまでの秒数。負・有限でない値は無視する
			void SetWakeUpSeconds(float seconds) noexcept;
			//! 眠りから覚めて、起き上がるまでの秒数を返す。
			//! @return 起き上がるまでの秒数
			float GetWakeUpSeconds() const noexcept { return m_wakeUpSeconds; }
			//! 起き上がっている途中かを返す。
			//! @retval true  起き上がっている途中
			//! @retval false そうでない
			bool IsGettingUp() const noexcept { return m_wakeUpTimer > 0.0f; }
			//  仲間のEnemyを加える。
			//! @param [in] ally 仲間（Sceneが所有し、このComponentより長く生存させる）。nullと自分は加えない
			void AddAlly(EnemyController* ally);
			//! 声（CalloutManager）で名乗る番号を設定する。
			//! @detail 置いた順に1から振る。自分の声を聞かないためと、譲る順を決めるために使う。
			//! @param [in] id 名乗る番号
			void SetCalloutId(std::uint32_t id) noexcept { m_calloutId = id; }
			//! 声で名乗る番号を返す。
			//! @return 名乗る番号
			std::uint32_t GetCalloutId() const noexcept { return m_calloutId; }
			//  声の届く半径（水平）を設定する。
			//! @param [in] radius 声の届く半径。負・有限でない値は無視する
			void SetAlertRadius(float radius) noexcept;
			//! 声の届く半径（水平）を返す。
			//! @return 声の届く半径
			float GetAlertRadius() const noexcept { return m_tactics.AlertRadius; }
			//  声が届くまでの秒数を設定する。
			//! @param [in] seconds 声が届くまでの秒数（聞いて、何が起きたか分かるまでの間）。負・有限でない値は無視する
			void SetCalloutDelay(float seconds) noexcept;
			//! 声が届くまでの秒数を返す。
			//! @return 声が届くまでの秒数
			float GetCalloutDelay() const noexcept { return m_tactics.CalloutDelay; }
			//  見ている間に居場所を叫ぶ間隔を設定する。
			//! @param [in] seconds 叫ぶ間隔（秒）。0以下・有限でない値は無視する
			void SetSpottedCalloutInterval(float seconds) noexcept;
			//! 見ている間に居場所を叫ぶ間隔を返す。
			//! @return 叫ぶ間隔（秒）
			float GetSpottedCalloutInterval() const noexcept { return m_tactics.SpottedCalloutInterval; }
			//  推定の広がりを設定する。
			//! @param [in] calloutRadius 仲間の声で知った位置の最初の半径
			//! @param [in] assumedSpeed  知ってからPlayerが動いたと見る速さ
			//! @param [in] maxRadius     広がりの上限
			void SetUncertaintyParameters(float calloutRadius, float assumedSpeed, float maxRadius) noexcept;
			//! 「連携」の調整値の束を返す。
			//! @return 「連携」の調整値の束
			const EnemyTacticsTuning& GetTacticsTuning() const noexcept { return m_tactics; }
			//  今の「たぶんこの辺り」の半径を返す。
			//! @return 半径。知らなければ0
			float GetUncertaintyRadius() const noexcept;
			//! 物陰で撃ち合う段階。
			enum class CoverPhase : std::uint8_t {
				Moving,		//!< 物陰へ向かう
				Hiding,		//!< 隠れる（低い物陰ではしゃがむ）
				Exposing,	//!< 身を出して撃つ
			};
			//  見えているPlayerと、物陰から撃ち合うかを設定する。
			//! @param [in] enabled trueで撃ち合う。falseにすると、今の物陰も出る
			void SetCoverEnabled(bool enabled) noexcept;
			//! 物陰で撃ち合っているかを返す。
			//! @retval true  物陰で撃ち合っている
			//! @retval false 撃ち合っていない
			bool IsInCoverFight() const noexcept { return m_cover.IsActive; }
			//! 物陰で撃ち合う段階を返す。
			//! @return 段階（物陰で撃ち合っている間だけ意味がある）
			CoverPhase GetCoverPhase() const noexcept { return m_cover.Phase; }
			//! 物陰で隠れる所を返す。
			//! @return 隠れる所（物陰で撃ち合っている間だけ意味がある）
			const Engine::Vector3& GetCoverPosition() const noexcept { return m_cover.Choice.Position; }
			//  段階の名前を返す（インスペクター用）。
			//! @return 段階の名前。物陰で撃ち合っていなければ空
			std::string GetCoverText() const;
			//  しゃがむか立つかを設定する。
			//! @param [in] crouched trueでしゃがむ（目の高さと体の当たり判定の高さを低くする）。falseで立つ（元へ戻す）
			void SetCrouched(bool crouched) noexcept;
			//! しゃがんでいるかを返す。
			//! @retval true  しゃがんでいる
			//! @retval false 立っている
			bool IsCrouched() const noexcept { return m_isCrouched; }
			//  出口を押さえる・回り込むを使うかを設定する（自己検証で、使わない時と比べる）。
			//! @param [in] useHoldExit trueで出口を押さえる役を使う
			//! @param [in] useFlank    trueで回り込む役を使う
			void SetTacticsEnabled(bool useHoldExit, bool useFlank) noexcept;
			//! 見失った後に、仲間と探す所を分けるかを設定する（自己検証で、使わない時と比べる）。
			//! @param [in] enabled trueで分ける
			void SetSplitSearchEnabled(bool enabled) noexcept { m_tactics.UseSplitSearch = enabled; }
			//! 見失った後に、いちばん近い1人だけが確かめに行き、ほかは見張るかを設定する（自己検証で、使わない時と比べる）。
			//! @param [in] enabled trueで1人だけが確かめる。falseで全員が最後に知った所へ向かう（前の挙動）
			void SetSingleInvestigatorEnabled(bool enabled) noexcept { m_tactics.UseSingleInvestigator = enabled; }
			//! 見失った後に、最後に知った所を確かめる役かを返す。
			//! @retval true  確かめる役（名乗りがいちばん小さい。仲間のいない1人の時も）
			//! @retval false そうでない（見失っていない・様子を見ている・見張り役）
			bool IsLostInvestigator() const noexcept { return m_lost.Role == LostRole::Investigator; }
			//! 見失った後に、見張り役かを返す。
			//! @retval true  見張り役（出口を押さえるか、物陰・その場で最後に知った所へ構えて見張る）
			//! @retval false そうでない
			bool IsLostWatcher() const noexcept { return m_lost.Role == LostRole::Watcher; }
			//! 戦闘態勢で見えていない間の役と行き先を、宣言しているかを返す。
			//! @retval true  宣言している
			//! @retval false 宣言していない（GetTacticRole・GetTacticDestinationは使わない）
			bool HasTacticIntent() const noexcept { return m_intent.HasValue; }
			//! 宣言している役を返す。
			//! @return 宣言している役
			EnemyTactics::Role GetTacticRole() const noexcept { return m_intent.IntentRole; }
			//! 宣言している行き先を返す。
			//! @return 宣言している行き先
			const Engine::Vector3& GetTacticDestination() const noexcept { return m_intent.Destination; }
			//  出口に着いて、部屋の方を向いて構えて待っているかを返す。
			//! @retval true  戦闘態勢で、出口の役で、出口に着いている
			//! @retval false そうでない
			bool IsTacticHolding() const noexcept;
			//  役の名前と、決めてからの秒数を返す（インスペクター用）。
			//! @return 「役の名前（決めて 秒数 秒）」。戦闘態勢・追跡で宣言している間でなければ空
			std::string GetTacticText() const;
			//  声を経ずに、すぐ戦闘態勢を知らせる（自己検証で条件をそろえる時に使う）。
			//! @param [in] knownPosition 知らせるPlayerの位置。反応なしで戦闘態勢になり、ここへ走る
			void ReceiveAlert(const Engine::Vector3& knownPosition) noexcept;
			//! 最後に知ったPlayerの位置を持っているかを返す。
			//! @retval true  持っている
			//! @retval false 持っていない（GetKnownPositionは使わない）
			bool HasKnownPosition() const noexcept { return m_memory.HasValue; }
			//! 最後に知ったPlayerの位置を返す。
			//! @return 最後に知ったPlayerの位置。HasKnownPositionがfalseの間は使わない
			const Engine::Vector3& GetKnownPosition() const noexcept { return m_memory.Center; }
			//! Playerについて知っている事（中心・知った時刻・出どころ）を返す。
			//! @return Playerについて知っている事
			const EnemyMemory& GetMemory() const noexcept { return m_memory; }
			//  足元の位置を返す。
			//! @return 足元の位置。Transformがなければ原点
			Engine::Vector3 GetPosition() const noexcept;
			//! 巡回で地点に着いた回数を返す（巡回路がステージと合っているかの検査に使う）。
			//! @return 地点に着いた回数
			std::uint32_t GetPatrolArrivedCount() const noexcept { return m_patrolArrivedCount; }
			//! 巡回で壁に阻まれて次の地点へ移った回数を返す（巡回路がステージと合っているかの検査に使う）。
			//! @return 阻まれて次の地点へ移った回数
			std::uint32_t GetPatrolBlockedCount() const noexcept { return m_patrolBlockedCount; }

			//  戦闘態勢・追跡の間に、今どの行動をしているかを返す（インスペクター・ギズモに出す）。
			//! @return ビヘイビアツリーの走っている枝の名前（「戦闘 > 戦闘態勢 > …」）。それ以外の状態では空
			std::string GetActivityText() const;

			//! 今の経路の残りを返す（自己検証・ギズモ用）。
			//! @return 曲がる角と行き先の並び。行き先に着く・向かい終えると空
			const std::vector<Engine::Vector3>& GetPath() const noexcept { return m_mover.GetPath(); }
			//! 経路の、次に向かう点の番号を返す。
			//! @return 次に向かう点の番号
			std::size_t GetPathIndex() const noexcept { return m_mover.GetPathIndex(); }
			//! これまでに経路を引いた回数を返す（自己検証用）。
			//! @return 経路を引いた回数
			std::uint32_t GetPathPlanCount() const noexcept { return m_mover.GetPathPlanCount(); }

			//  向かっている目標・今の経路と、捜索で見て回る地点などを、エディタのギズモとして床の上に描く。
			void OnDrawGizmos() override;

			//  巡回路を差し替え、最初の地点に立って次の地点を向いた状態から巡回をやり直す。
			//! @param [in] waypoints 巡回する地点（足元の高さ）
			void SetWaypoints(std::vector<Engine::Vector3> waypoints);
			//  巡回路だけを差し替える。今いる位置と状態はそのまま。
			//! @param [in] waypoints 巡回する地点（足元の高さ）
			void ReplaceRoute(std::vector<Engine::Vector3> waypoints);
			//! 巡回路を返す。
			//! @return 巡回する地点の並び
			const std::vector<Engine::Vector3>& GetWaypoints() const noexcept { return m_waypoints; }

			//! 型名「EnemyController」を返す。
			//! @return "EnemyController"
			const char* GetTypeName() const noexcept override { return "EnemyController"; }
			//  速さ・待ち時間・捜索の値・視認係数のしきい値と緩急などをEnemyの調整値として、巡回路を1体ごとの置き方としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			//! MoveTowardsの結果（EnemyMover::MoveResult）。
			using MoveResult = EnemyMover::MoveResult;

			//! 見失った後の受け持ち。
			enum class LostRole : std::uint8_t {
				None,			//!< 見失っていない（名乗っていない）
				Pending,		//!< 名乗って、仲間の名乗りが届くまで、その場で構えて様子を見ている
				Investigator,	//!< 最後に知った所を確かめる役（名乗りがいちばん小さい）
				Watcher,		//!< 見張り役（出口を押さえるか、物陰・その場で最後に知った所へ構えて見張る）
			};

			//! 見失った後の受け持ち（名乗りと見張る所）。
			struct LostDuty {
				LostRole Role = LostRole::None;							//!< 受け持ち
				float ClaimDistance = -1.0f;							//!< 名乗った、最後に知った位置までの道のり（負は名乗っていない）
				Engine::Vector3 ClaimCenter = Engine::Vector3::Zero;	//!< 名乗った時の、最後に知った位置
				float ClaimTime = 0.0f;									//!< 名乗った時刻
				bool HasSpot = false;									//!< 見張る所を選んだか
				bool IsCoverSpot = false;								//!< 見張る所が物陰か（falseなら選んだ時にいた所）
				bool IsLowCover = false;								//!< 見張る所が低い物陰か（着いたらしゃがむ）
				Engine::Vector3 Spot = Engine::Vector3::Zero;			//!< 見張る所
				bool IsSpotArrived = false;								//!< 見張る所に着いたか
			};

			//  同じGameObjectのTransform・EnemyVision・CapsuleColliderを探し直し、体を動かす部品へ渡す。
			void ResolveComponents() noexcept;
			//  倒れる音を、渡されたパスから読み直す（無ければ持たない）。
			void LoadCollapseSound();
			//  眠ってからの秒数を進め、膝が着く時刻・体が着く時刻を過ぎたフレームに、倒れる音を鳴らす。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateCollapseSound(float deltaTime);
			//  視認係数・見えているか・仲間の声・物音・眠った仲間から、状態を決める。
			void UpdateState() noexcept;
			//  巡回路の次の地点へ歩き、着いたら立ち止まってから次の地点へ向かう。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdatePatrol(float deltaTime) noexcept;
			//  捜索で、行き先へ歩いて行き、着いたら周りを見回す。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateSearch(float deltaTime) noexcept;
			//  発見で、立ち止まって見つけた方を向いて反応し、終わったら戦闘態勢になる。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateDiscovered(float deltaTime) noexcept;
			//  戦闘態勢の中身を動かす（ビヘイビアツリーで「どう動くか」を決める。状態は変えない）。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateCombat(float deltaTime) noexcept;
			//  追跡の中身を動かす（ビヘイビアツリーで「どう動くか」を決める。状態は変えない）。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdatePursuit(float deltaTime) noexcept;
			//  戦闘態勢・追跡の中身のビヘイビアツリーを組み立てる。
			void BuildCombatTree();
			//  戦闘態勢かを返す（ビヘイビアツリーの条件）。
			//! @retval true  戦闘態勢
			//! @retval false そうでない
			bool IsCombatState() const;
			//  追跡かを返す（ビヘイビアツリーの条件）。
			//! @retval true  追跡
			//! @retval false そうでない
			bool IsPursuitState() const;
			//  Playerが見えているかを返す（ビヘイビアツリーの条件）。
			//! @retval true  見えている
			//! @retval false 見えていない
			bool IsTargetVisible() const;
			//  最後に知った所へまだ着いていないかを返す（ビヘイビアツリーの条件）。
			//! @retval true  まだ着いていない
			//! @retval false 着いた（阻まれて向かい終えた時も）
			bool IsNotArrived() const;
			//  見えているPlayerへ、射程の内側なら止まって構え、外なら走って近づく。
			//! @param [in] deltaTime 前のフレームからの秒数
			//! @return いつもRunning
			Engine::AI::NodeStatus ActEngage(float deltaTime);
			//  戦闘態勢で、最後に知った所へ走る。
			//! @param [in] deltaTime 前のフレームからの秒数
			//! @return 着いたら（阻まれた時も）Success。向かっている間はRunning
			Engine::AI::NodeStatus ActRunToKnownInCombat(float deltaTime);
			//  追跡で、最後に知った所へ走る。
			//! @param [in] deltaTime 前のフレームからの秒数
			//! @return 着いたら（阻まれた時も）Success。向かっている間はRunning
			Engine::AI::NodeStatus ActRunToKnownInPursuit(float deltaTime);
			//  戦闘態勢で、着いた所でその場で見回す。
			//! @param [in] deltaTime 前のフレームからの秒数
			//! @return いつもRunning
			Engine::AI::NodeStatus ActLookAroundHere(float deltaTime);
			//  追跡で、着いた所の周りの地点を歩いて回って見回す。
			//! @param [in] deltaTime 前のフレームからの秒数
			//! @return いつもRunning
			Engine::AI::NodeStatus ActSearchAround(float deltaTime);
			//  見えていない間に役と行き先を決め直し、宣言する。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateTactics(float deltaTime) noexcept;
			//  役と行き先を決め直す。
			//! @param [in] now      今の時刻
			//! @param [in] isForced trueなら、一度決めた役を続ける秒数の内でも替える（推定が大きく動いた時）
			void DecideTactics(float now, bool isForced) noexcept;
			//  決めた役と行き先を自分の宣言にし、声で知らせる。
			//! @param [in] decision 決めた役と行き先
			//! @param [in] now      決めた時刻
			void AdoptDecision(const EnemyTactics::Decision& decision, float now) noexcept;
			//  今の宣言を、声にして知らせる。
			void EmitIntent() noexcept;
			//  聞いた仲間の宣言を、番号ごとに最新の1つだけ覚える。
			//! @param [in] intent 聞いた仲間の宣言
			void StoreAllyIntent(const EnemyTactics::AllyIntent& intent) noexcept;
			//  先に決めた仲間が、同じ出口・同じ向きを受け持っていて、自分が譲るべきかを返す。
			//! @retval true  譲るべき
			//! @retval false 譲らない（宣言していない時も）
			bool IsYieldingIntent() const noexcept;
			//  立ち位置と物陰の決めた物を消し、立つ。
			void ClearTactics() noexcept;
			//  出口を押さえる役かを返す（ビヘイビアツリーの条件）。
			//! @retval true  出口を押さえる役を宣言している
			//! @retval false そうでない
			bool IsHoldingExitRole() const;
			//  回り込む役かを返す（ビヘイビアツリーの条件）。
			//! @retval true  回り込む役を宣言している
			//! @retval false そうでない
			bool IsFlankingRole() const;
			//  出口へ走り、着いたら部屋の方を向いて構えて待つ。
			//! @param [in] deltaTime 前のフレームからの秒数
			//! @return 行けなければ役をやめてFailure。それ以外はRunning
			Engine::AI::NodeStatus ActHoldExit(float deltaTime);
			//  回り込む点へ走り、着いたら役を「追う」に替える。
			//! @param [in] deltaTime 前のフレームからの秒数
			//! @return 着いたら（阻まれた時も）Failure（次の枝で推定の中心へ入る）。向かっている間はRunning
			Engine::AI::NodeStatus ActFlank(float deltaTime);
			//  宣言している役と行き先を、ギズモとして描く。
			void DrawTacticsGizmos() const;
			//  全員が見失った扱いか（見失った後の受け持ちを決める時か）を返す。
			//! @param [in] now 今の時刻
			//! @retval true  1人だけが確かめる設定で、自分に見えておらず、追跡か、知ってから決めた秒数が過ぎた戦闘態勢
			//! @retval false そうでない
			bool IsLostConfirmed(float now) const noexcept;
			//  見失った後の受け持ち（名乗り・確かめる役・見張り役）を決め直す（戦闘態勢・追跡の間、毎フレーム）。
			//! @param [in] now 今の時刻
			void UpdateLostDuty(float now) noexcept;
			//  最後に知った位置までの道のりを名乗り、様子を見始める。
			//! @param [in] now 今の時刻
			void ClaimLostDuty(float now) noexcept;
			//  確かめる役・見張り役を替える。
			//! @param [in] next 新しい受け持ち（確かめる役か見張り役）
			//! @param [in] now  今の時刻
			void ChangeLostRole(LostRole next, float now) noexcept;
			//  見失った後の受け持ちを消す（見張りの宣言も消し、立つ）。
			void ClearLostDuty() noexcept;
			//  聞いた仲間の宣言を、自分の物を除いて番号順に並べて返す。
			//! @return 聞いた仲間の宣言（番号順）
			std::vector<EnemyTactics::AllyIntent> GetHeardAllies() const;
			//  見張る所（物陰。選べなければ今いる所）を選ぶ。
			//! @param [in] now 今の時刻
			void ChooseWatchSpot(float now) noexcept;
			//  見張る役と行き先（見張る所）を作る。
			//! @param [in] now 今の時刻
			//! @return 役「見張る」の決めた物
			EnemyTactics::Decision MakeWatchDecision(float now) noexcept;
			//  見失った後に、様子を見ているか見張り役かを返す（ビヘイビアツリーの条件）。
			//! @retval true  様子を見ているか見張り役
			//! @retval false そうでない
			bool IsWatchingRole() const;
			//  見張る所へ走り、着いたら（低い物陰ではしゃがんで）最後に知った所へ構えて見回す。出口の役なら出口を押さえる。
			//! @param [in] deltaTime 前のフレームからの秒数
			//! @return いつもRunning（見張る所・出口へ行けなくても、その場で見張る）
			Engine::AI::NodeStatus ActWatch(float deltaTime);
			//  見張る所で構えて止まっているかを返す（走りのモーションにしない）。
			//! @retval true  様子を見ている・見張る所に着いている・出口に着いている
			//! @retval false 見張っていないか、見張る所・出口へ向かっている
			bool IsWatchStanding() const noexcept;
			//  見失った後の受け持ちの名前を返す（インスペクター用）。
			//! @return 「確かめる役（名乗り 道のり）」など。見失っていなければ空
			std::string GetLostDutyText() const;
			//  見えている間に物陰を選び、撃ち合う間は物陰を見直す。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateCover(float deltaTime) noexcept;
			//  物陰を選び、選べたら向かい始めて、役「物陰」として宣言する。
			//! @param [in] now      今の時刻
			//! @param [in] excluded 選ばない候補点の番号（無ければ負）
			//! @retval true  選べた
			//! @retval false 選べなかった（今の撃ち合いはそのまま）
			bool ChooseCover(float now, int excluded) noexcept;
			//  物陰を出る（物陰の宣言を消し、立つ）。
			void LeaveCover() noexcept;
			//  物陰を選ぶ時の材料を、自分の位置・知っている位置・宣言・聞いた仲間の宣言・仲間の今の位置から作る。
			//! @param [in] now 今の時刻
			//! @return 物陰を選ぶ時の材料（選ばない候補点は入れない）
			EnemyCover::Input MakeCoverInput(float now) const;
			//  物陰を選ぶ時の調整値を、自分の調整値から作る。
			//! @return 物陰を選ぶ時の調整値
			EnemyCover::Settings MakeCoverSettings() const noexcept;
			//  物陰に隠れる段階へ移る。
			void EnterCoverHide() noexcept;
			//  物陰から身を出す段階へ移る。
			void EnterCoverExpose() noexcept;
			//  物陰で撃ち合っているかを返す（ビヘイビアツリーの条件）。
			//! @retval true  物陰を決めている
			//! @retval false 決めていない
			bool IsCoverFighting() const;
			//  物陰へ向かい、隠れては身を出して撃つ。
			//! @param [in] deltaTime 前のフレームからの秒数
			//! @return 物陰を決めていない・行けなくて物陰を出た時はFailure。それ以外はRunning
			Engine::AI::NodeStatus ActCoverFight(float deltaTime);
			//  物陰と身を出す所・段階の名前を、ギズモとして描く。
			void DrawCoverGizmos() const;
			//  聞いた宣言を忘れ、宣言を念押しする（戦闘態勢・追跡の間、毎フレーム）。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateIntentUpkeep(float deltaTime) noexcept;
			//  見失った後に、仲間と分けて探すかを返す（ビヘイビアツリーの条件）。
			//! @retval true  分けて探す
			//! @retval false 分けない（使わない設定か、選び直しを待っている）
			bool IsSplitSearchEnabled() const;
			//  見失った後、仲間と分けて探す地点を選び、歩いて行って見回す。
			//! @param [in] deltaTime 前のフレームからの秒数
			//! @return 選べる地点が無ければFailure（周りを見て回る）。それ以外はRunning
			Engine::AI::NodeStatus ActSplitSearch(float deltaTime);
			//  着いた所で見回し、visitPointsなら捜索の地点も歩いて回る。
			//! @param [in] deltaTime   前のフレームからの秒数
			//! @param [in] visitPoints trueなら、見て回る地点も歩いて回る（地点が尽きたら、その場で見回し続ける）
			void UpdateLookAround(float deltaTime, bool visitPoints) noexcept;
			//  見回しの途中の時刻から、頭を向ける先と、そこへ寄せる秒数を決める。
			void UpdateLookSweep() noexcept;
			//  頭の向きを、このフレームの向ける先へ寄せ、視界へ渡す。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateHead(float deltaTime) noexcept;
			//  頭をすぐ正面へ戻す。
			void ResetHead() noexcept;
			//  巡回路の最初の地点から、見回しの形をEnemyごとにずらす決まった値を作る。
			void UpdateLookSeed() noexcept;
			//  今の状態に合わせた、視認係数の上がる倍率と下がる速さをEnemyVisionへ渡す。
			void ApplyVisibilityRates() noexcept;
			//  見えていれば、最後に知った位置をPlayerの今の位置にする。
			//! @retval true  見えていた
			//! @retval false 見えていない
			bool SyncKnownPositionFromSight() noexcept;
			//  このフレームに届いた仲間の声を聞く。
			//! @retval true  新しい位置を知った
			//! @retval false 知らなかった
			bool HearCallouts() noexcept;
			//  戦闘態勢でPlayerが見えている間、決めた間隔で居場所を叫ぶ。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateSpottedCallout(float deltaTime) noexcept;
			//  知っている位置を、声にして叫ぶ。
			//! @param [in] kind 声の種類（CalloutManager::Kindの値）
			void EmitCallout(std::uint8_t kind) noexcept;
			//  Playerの位置を、今の時刻と出どころ付きで覚える。
			//! @param [in] position Playerの位置
			//! @param [in] source   出どころ
			void Remember(const Engine::Vector3& position, EnemyMemory::Source source) noexcept;
			//  眠った仲間か物音に気づいたら、調べる位置と出どころを返す（眠った仲間を先に見る）。
			//! @param [out] outPosition 調べる位置
			//! @param [out] outSource   出どころ（眠った仲間か物音）
			//! @retval true  気づいた
			//! @retval false 気づかなかった
			bool NoticeSleepingAllyOrNoise(Engine::Vector3& outPosition, EnemyMemory::Source& outSource);
			//  届いている物音があれば、その発生位置を返す。
			//! @param [out] outPosition 物音の発生位置
			//! @retval true  届いている物音がある
			//! @retval false 無い
			bool HearNoise(Engine::Vector3& outPosition) const;
			//  まだ気づいていない眠った仲間が見えたら、そのそばの調べに行く位置を返す。
			//! @param [out] outPosition 調べに行く位置
			//! @retval true  気づいた
			//! @retval false 気づかなかった
			bool NoticeSleepingAlly(Engine::Vector3& outPosition);
			//  眠りから覚め、撃たれた位置の方を向いて警戒になる。
			void WakeUp() noexcept;

			//  巡回へ移る。
			//! @param [in] fromNearestWaypoint trueなら、いちばん近い巡回地点から続ける
			void EnterPatrol(bool fromNearestWaypoint) noexcept;
			//  警戒へ移る。
			//! @param [in] returnToNearestWaypoint trueなら、巡回へ戻る時に、いちばん近い巡回地点から続ける
			void EnterCaution(bool returnToNearestWaypoint) noexcept;
			//  targetを捜索しに行く。
			//! @param [in] target 調べに行く位置
			//! @param [in] react  trueなら、歩き出す前に立ち止まって行き先の方を向く（物音・眠った仲間）
			//! @param [in] source 出どころ
			void EnterSearch(const Engine::Vector3& target, bool react, EnemyMemory::Source source) noexcept;
			//  捜索の途中で行き先を変える。立ち止まり直しはしない。
			//! @param [in] target 新しい行き先
			//! @param [in] source 出どころ
			void RetargetSearch(const Engine::Vector3& target, EnemyMemory::Source source) noexcept;
			//  発見へ移る。
			void EnterDiscovered() noexcept;
			//  戦闘態勢へ移る。
			//! @param [in] alertAllies trueなら、発見の叫びを上げる（自分の目で見て戦闘態勢になった時）
			void EnterCombat(bool alertAllies) noexcept;
			//  追跡へ移る。
			void EnterPursuit() noexcept;
			//  追跡から、戦闘扱いを解いた捜索へ移る。
			void EnterSearchAfterCombat() noexcept;
			//  確かめた仲間の「見つからない」を聞いて、戦闘扱いを解いた警戒へ移る。
			void EnterCautionAfterCombat() noexcept;
			//  同じ所を知る仲間に、自分より小さく名乗った者（確かめる役）がいるかを返す。
			//! @retval true  いる（その宣言が聞こえている）
			//! @retval false いない（自分が名乗っていない時も）
			bool HasNearerClaimant() const;
			//  着いた所から見て回る地点を決めて、見回しを始める。
			void BeginLookAround() noexcept;
			//  1回の見回しを始める。
			void StartLook() noexcept;

			//  体の向き（ヨー）を返す。
			//! @return ヨー（ラジアン。+Zを0、+Xの側へ正）。Transformが無ければ0
			float GetYaw() const noexcept;

			Engine::Component::Transform* m_transform = nullptr;	//!< 体。同じGameObjectが所有する。
			EnemyVision* m_vision = nullptr;						//!< 視界。同じGameObjectが所有する。
			//! 体の当たり判定。同じGameObjectが所有する。しゃがむと高さを変える。
			Engine::Component::CapsuleCollider* m_body = nullptr;

			//--------------------------------------------------------------
			//! @name 姿勢
			//--------------------------------------------------------------
			//!@{

			bool m_isCrouched = false;			//!< しゃがんでいるか
			float m_standEyeHeight = 0.0f;		//!< しゃがむ前の目の高さ（立つ時に戻す）
			float m_standBodyHeight = 0.0f;		//!< しゃがむ前の体の高さ（立つ時に戻す）
			float m_crouchEyeHeight = 50.0f;	//!< しゃがんだ時の目の高さ
			float m_crouchBodyHeight = 55.0f;	//!< しゃがんだ時の体の高さ

			//!@}

			std::vector<Engine::Vector3> m_waypoints;	//!< 巡回する地点（足元の高さ）
			std::size_t m_targetIndex = 1;	//!< 次に向かう巡回地点。
			//! 1回でも動いたか（Updateで進んだか）。動き出した後は、巡回路を変えても最初の地点へ飛ばさない。
			bool m_hasStarted = false;
			float m_waitTimer = 0.0f;		//!< 0より大きい間は巡回地点で立ち止まっている。
			std::uint32_t m_patrolArrivedCount = 0;	//!< 巡回で地点に着いた回数
			std::uint32_t m_patrolBlockedCount = 0;	//!< 巡回で壁に阻まれて次の地点へ移った回数
			float m_baseHeight = 0.0f;		//!< 足元の高さ。押し合いで上下へずれないよう毎フレーム戻す。

			//--------------------------------------------------------------
			//! @name 調整値
			//! @detail 企画書には数値を載せない。正本はPrefabs.json、無いキーはここの初期値。
			//--------------------------------------------------------------
			//!@{

			float m_patrolSpeed = 65.0f;		//!< 巡回・捜索で歩く速さ（units/s）
			float m_chaseSpeed = 120.0f;		//!< 戦闘態勢・追跡で走る速さ（units/s）
			float m_waitSeconds = 1.0f;			//!< 巡回の各地点で立ち止まる秒数
			float m_chaseStopDistance = 35.0f;	//!< Playerが見えている戦闘態勢中に、これ以上は近づかない水平距離
			float m_holdDistance = 380.0f;		//!< 射撃を始める距離（射程）。0なら構えない

			//!@}

			//! 射程の内側で止まっているか（止まった後は、少し離れられただけでは歩き出さない）。
			bool m_isHolding = false;
			bool m_isAiming = false;		//!< このフレームに構えているか
			bool m_isReadyToFire = false;	//!< このフレームに撃ってよいか
			float m_searchRadius = 150.0f;			//!< 捜索で見て回る範囲
			float m_searchLookSeconds = 2.6f;		//!< 1回の見回しの秒数
			float m_hearingReactSeconds = 0.5f;		//!< 物音を聞いてから、立ち止まって音の方を向いている秒数
			float m_wakeVisibility = 20.0f;			//!< 起きた時の視認係数
			float m_wakeUpSeconds = 1.0f;			//!< 眠りから覚めて、起き上がるまでの秒数
			float m_wakeUpTimer = 0.0f;	//!< 起き上がり終えるまでの残り秒数

			//--------------------------------------------------------------
			//! @name 視認係数のしきい値
			//! @detail 企画書「警備兵の状態と視認係数」。
			//--------------------------------------------------------------
			//!@{

			float m_searchThreshold = 25.0f;		//!< 捜索に入る値（これを超えると捜索）
			float m_discoverThreshold = 70.0f;		//!< 発見の値（非戦闘でこれ以上なら発見）
			float m_pursuitThreshold = 80.0f;		//!< 追跡に移る値（戦闘態勢でこれを下回ると追跡）
			float m_combatEndThreshold = 50.0f;		//!< 戦闘扱いを解く値（追跡でこれを下回ると捜索へ戻る）
			float m_searchVisibility = 40.0f;		//!< 捜索に入った時に、視認係数をここまで引き上げる
			float m_discoverReactSeconds = 0.7f;	//!< 発見してから戦闘態勢になるまで、立ち止まって反応している秒数
			float m_combatHoldSeconds = 3.0f;		//!< 戦闘態勢で見失ってから、視認係数が100のまま下がらない秒数

			//!@}

			//! 声・推定の広がりなどの調整値の束（企画書「警備兵の連携」）。
			EnemyTacticsTuning m_tactics;
			float m_spottedCalloutTimer = 0.0f;	//!< 次に居場所を叫ぶまでの残り秒数（戦闘態勢の間に数える）
			std::uint32_t m_calloutId = 0;		//!< 声で名乗る番号

			//! 聞いた仲間の宣言と、聞いた時刻。
			struct HeardIntent {
				EnemyTactics::AllyIntent Intent;	//!< 聞いた仲間の宣言
				float HeardTime = 0.0f;				//!< 聞いた時刻
			};

			//--------------------------------------------------------------
			//! @name 立ち位置
			//--------------------------------------------------------------
			//!@{

			std::vector<HeardIntent> m_heardIntents;	//!< 聞いた仲間の宣言（番号ごとに最新の1つ）
			EnemyTactics::CurrentIntent m_intent;		//!< 今の自分の宣言
			EnemyTactics::Decision m_decision;			//!< 今の自分の宣言の、決めた中身
			float m_decideTimer = 0.0f;					//!< 次に決め直すまでの秒数
			float m_intentRepeatTimer = 0.0f;			//!< 次に宣言を念押しするまでの秒数
			bool m_tacticArrived = false;				//!< 行き先に着いたか
			Engine::Vector3 m_decisionCenter = Engine::Vector3::Zero;	//!< 決めた時の推定の中心
			//! 回り込む点に着いて、推定の中心へ入り始めたか。
			//! @detail 推定が大きく動く・Playerが見えるまでは、同じ推定に対して回り込みへ戻らない（点と中心の間を行き来しない）。
			bool m_hasFlanked = false;
			Engine::Vector3 m_flankedCenter = Engine::Vector3::Zero;	//!< 回り込み終えた時の推定の中心
			Engine::Vector3 m_flankedEntry = Engine::Vector3::Zero;		//!< 回り込み終えた時の、推定の中心へ入る向き
			//! 見失った後に、もう見た所（追跡を始めた時に空にする）。
			std::vector<Engine::Vector3> m_searchedPoints;
			//! 見失った後の受け持ち。
			//! @detail 戦闘態勢から追跡へ移っても消さない。見えた時・新しい位置を知った時（見失った扱いでなくなった時）に消す。
			LostDuty m_lost;

			//!@}

			//! 物陰で撃ち合う様子。
			struct CoverFight {
				bool IsActive = false;					//!< 物陰で撃ち合っているか
				EnemyCover::Choice Choice;				//!< 選んだ物陰
				CoverPhase Phase = CoverPhase::Moving;	//!< 段階
				float PhaseTimer = 0.0f;				//!< 段階の秒数（隠れる間は残り、身を出す間は経った秒数）
				float BlindTimer = 0.0f;				//!< 見えないまま身を出している秒数
				std::uint32_t ShotsAtExpose = 0;		//!< 身を出した時の、銃の撃った回数
			};
			CoverFight m_cover;					//!< 物陰で撃ち合う様子
			float m_coverTimer = 0.0f;			//!< 物陰を次に選ぶ（見直す）までの秒数
			std::uint32_t m_coverCount = 0;		//!< 隠れた回数（隠れる秒数の揺れに使う）

			//--------------------------------------------------------------
			//! @name 状態ごとの緩急
			//! @detail 企画書「視認係数の上がり方と下がり方（初版の値）」。上がる倍率と、見えていない間に1秒で下がる量。
			//--------------------------------------------------------------
			//!@{

			float m_cautionRiseMultiplier = 1.0f;		//!< 上がる倍率（巡回・警戒）
			float m_searchRiseMultiplier = 1.0f;		//!< 上がる倍率（捜索）
			float m_afterCombatRiseMultiplier = 1.5f;	//!< 上がる倍率（戦闘明けの捜索）
			float m_cautionDecay = 12.5f;				//!< 毎秒下がる量（巡回・警戒）
			float m_searchDecay = 3.0f;					//!< 毎秒下がる量（捜索・着いた後）
			float m_combatDecay = 5.0f;					//!< 毎秒下がる量（戦闘態勢）
			float m_pursuitDecay = 3.0f;				//!< 毎秒下がる量（追跡）
			float m_afterCombatDecay = 2.5f;			//!< 毎秒下がる量（戦闘明けの捜索）

			//!@}

			//--------------------------------------------------------------
			//! @name 眠り
			//--------------------------------------------------------------
			//!@{

			float m_sleepTimer = 0.0f;			//!< 眠りの残りの秒数
			std::uint32_t m_sleepCount = 0;		//!< 眠った回数
			std::filesystem::path m_collapseSoundPath;							//!< 倒れる音のファイル
			std::shared_ptr<Engine::Resource::SoundResource> m_collapseSound;	//!< 倒れる音
			float m_collapseVolume = 1.0f;										//!< 倒れる音の大きさ
			//! 音を鳴らし始めた眠りの回数（m_sleepCountがこれより大きければ、新しい眠り）。
			std::uint32_t m_collapseSoundCount = 0;
			float m_collapseKneeSeconds = 0.0f;		//!< 倒れる音を鳴らす時刻（眠ってから膝が床に着くまでの秒数）
			float m_collapseBodySeconds = 0.0f;		//!< 倒れる音を鳴らす時刻（眠ってから体が床に着くまでの秒数）
			float m_collapseKneeVolumeRate = 0.0f;	//!< 膝の音の大きさの割合（体の音に対する割合）
			//! 倒れる音の進み具合（次に鳴らす音）。
			enum class CollapseStage { Knee, Body, Done };
			CollapseStage m_collapseStage = CollapseStage::Done;	//!< 次に鳴らす音（膝 → 体 → 鳴らし終えた）
			float m_collapseElapsed = 0.0f;							//!< 倒れる音を鳴らすための、眠ってからの秒数
			std::uint32_t m_collapseSoundPlayCount = 0;				//!< 倒れる音を鳴らそうとした回数
			Engine::Vector3 m_wakeLookPosition = Engine::Vector3::Zero;	//!< 起きた時に向く位置（撃った相手の位置）

			//!@}

			std::vector<EnemyController*> m_allies;				//!< 仲間のEnemy（非所有）
			std::vector<std::uint32_t> m_noticedSleepCounts;	//!< 仲間の何回目の眠りに気づいたか（m_alliesと同じ並び）

			//! Playerについて知っている事。
			//! @detail 中心は最後に知った位置（見えた位置・音の地点・眠った仲間のそば）で、警戒で向く先と、捜索・戦闘態勢・追跡の行き先。
			EnemyMemory m_memory;
			bool m_hasArrived = false;			//!< 行き先（最後に知った位置）に着いたか、阻まれて向かい終えたか。
			bool m_isAfterCombat = false;		//!< 一度戦闘になった後、まだ巡回へ戻り切っていないか。
			bool m_returnToNearest = false;		//!< 巡回へ戻る時、中断した地点でなく、いちばん近い地点から続けるか。
			//! 捜索で歩き出す前に立ち止まっている残り秒数と、発見で反応している秒数。
			float m_reactTimer = 0.0f;
			float m_lostTimer = 0.0f;			//!< 戦闘態勢で見失ってからの秒数。
			int m_searchRetargets = 0;			//!< 今の捜索で、行き先を変えた回数
			SearchReport m_lastSearchReport;	//!< 直前の捜索で、行き先へ向かい終えた時の記録

			//--------------------------------------------------------------
			//! @name 見回し
			//--------------------------------------------------------------
			//!@{

			//! 見て回る地点。行き先に着いた時に、壁の手前までの範囲で決める。
			std::vector<Engine::Vector3> m_searchPoints;
			std::size_t m_searchIndex = 0;	//!< 次に見て回る地点の番号
			float m_lookTimer = 0.0f;		//!< 今の見回しを始めてからの秒数
			bool m_isLooking = false;		//!< その場で見回している途中か
			float m_lookFirstSide = 1.0f;	//!< 1回の見回しで最初に向く側（+1か-1。StartLookで決める）
			float m_lookAngleA = 0.0f;		//!< 1回の見回しで片側へ向く角度
			float m_lookAngleB = 0.0f;		//!< 1回の見回しで反対側へ向く角度
			float m_lookHoldA = 0.0f;		//!< 片側で止まって見る秒数
			float m_lookHoldB = 0.0f;		//!< 反対側で止まって見る秒数
			//! これまでに始めた見回しの回数。
			//! @detail 乱数を使わず、これとm_lookSeedから見回しの形を決める（自己検証が毎回同じに動く）。
			std::uint32_t m_lookCount = 0;
			float m_lookSeed = 0.0f;		//!< 見回しの形をEnemyごとにずらす値

			//!@}

			//--------------------------------------------------------------
			//! @name 頭の向き
			//! @detail 毎フレーム、向ける先（m_lookTarget）へばねで寄せる。向ける先は、何もしなければ正面（0）。
			//! 見回し・向き替えが、そのフレームの向ける先と寄せる秒数を書く。
			//--------------------------------------------------------------
			//!@{

			float m_lookYaw = 0.0f;				//!< 頭の向き（体からのずれ。ラジアン）
			float m_lookVelocity = 0.0f;		//!< 頭の向きの変わる速さ
			float m_lookTarget = 0.0f;			//!< このフレームに頭を向ける先
			float m_lookSmoothSeconds = 0.2f;	//!< 向ける先へ寄せる秒数

			//!@}

			//! 体を動かす部品（経路・歩き方・向き替え・仲間との間隔）。
			EnemyMover m_mover;
			//! 戦闘態勢・追跡の中身のビヘイビアツリー（Initで組み立てる）。
			Engine::AI::Tree<EnemyController> m_combatTree;

			State m_state = State::Patrol;	//!< 今の状態
			bool m_isHalted = false;		//!< 止められているか
		};
	} // namespace Component
} // namespace Game
