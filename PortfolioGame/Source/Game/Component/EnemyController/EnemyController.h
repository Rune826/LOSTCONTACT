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

		// 鬼の巡回・警戒・捜索・発見・戦闘態勢・追跡を受け持つ。同じGameObjectのEnemyVisionが持つ視認係数（0～100）から状態を決める。
		// 通常は巡回路を歩き、気づきかけたら立ち止まって確かめ（警戒）、さらに気づくと見えた位置まで歩いて確かめに来る（捜索）。
		// 視認係数が発見の値を超えると100になり、短く反応してから（発見）走って追う（戦闘態勢）。
		// 見失うと視認係数が下がり、最後に知った位置の周りを探す（追跡）。さらに下がると戦闘扱いを解いて、捜索→警戒→巡回の順に戻る。
		// 視認係数の上がる倍率と下がる速さは状態ごとに違い、毎フレームEnemyVisionへ渡す。
		// 巡回・警戒・捜索中に物音（NoiseManager）や眠っている仲間に気づくと、その地点を捜索しに行く。
		// 自分の目で見て戦闘態勢になった時は、周りの仲間へ伝えて戦闘態勢にする。戦闘扱いの誰かが見えている間は、戦闘扱いの全員が今の位置を知る。
		// 麻酔銃が当たると、その場で眠って何も見ず・聞かず、起きると撃たれた位置の方を向いて警戒から再開する。
		// 移動は、行き先までの経路をNavigationManagerのナビゲーションメッシュから引き、経路の少し先の点へ向かってTransformへ直接書いて進む
		// （壁や物を回り込み、角は丸く回る）。動き出しは加速し、行き先の手前で減速して止まる。近くの仲間からは離れる向きに押して間を空ける。
		// 経路が無い（つながっていない）時は、次の行動へ移る。壁との押し戻しは安全策として残る（ColliderManager）。
		// 見回す時は体（Transform）を止めて、頭の向き（GetLookYaw）だけで左右を見る。視界はEnemyVisionが頭の向きに合わせる。
		class EnemyController final : public Engine::Component::Component {
		public:
			enum class State {
				Patrol,		// 巡回路を歩いている。視認係数は0。
				Caution,	// 警戒。気づきかけ。立ち止まって確かめている（警戒態勢）。
				Search,		// 捜索。見えた位置・音の地点・眠った仲間のそばへ歩いて行き、周りを見回している。
				Discovered,	// 発見。視認係数が100になり、立ち止まって反応している。終わると戦闘態勢になる。
				Combat,		// 戦闘態勢。射程の外なら走って近づき、主人公が見えている間は止まって銃を構える（撃つのはEnemyGun）。見失っても最後に知った位置までは走る。触れても捕まえない（負けは体力が尽きた時だけ）。
				Pursuit,	// 追跡。見失って視認係数が下がり、最後に知った位置の周りを探している（戦闘扱いのまま）。
				Sleep,		// 麻酔銃で眠っている。動かず、見ず、聞かない。
			};

			// 状態をまとめた態勢。警戒態勢は警戒（Caution）の間だけで、捜索は非戦闘に入れる。
			enum class AlertLevel {
				Normal,		// 非戦闘（巡回・捜索・眠り）
				Caution,	// 警戒態勢（警戒）
				Combat,		// 戦闘（発見・戦闘態勢・追跡）
			};

			// waypointsは巡回する地点（足元の高さ）。先頭の地点から2番目の地点へ向かって歩き始める。
			// 同じGameObjectへEnemyVisionを先に追加しておく。
			explicit EnemyController(std::vector<Engine::Vector3> waypoints) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void Uninit() override;

			State GetState() const noexcept { return m_state; }
			AlertLevel GetAlertLevel() const noexcept;
			// 戦闘扱い（発見・戦闘態勢・追跡）か。
			bool IsInCombat() const noexcept { return GetAlertLevel() == AlertLevel::Combat; }
			// 一度戦闘になった後、まだ巡回へ戻り切っていないか（戦闘明けの捜索・警戒）。
			bool IsAfterCombat() const noexcept { return m_isAfterCombat; }
			// 走って動く状態か（戦闘態勢と、追跡で最後に知った位置へ向かう間）。見た目のモーションの切り替えに使う。
			bool IsRunningPace() const noexcept;

			// 直前の捜索で、行き先へ向かい終えた時の記録（自己検証・調査用）。着いたのか阻まれたのかと、その時の行き先・位置。
			struct SearchReport {
				bool HasValue = false;
				bool Arrived = false;			// false なら阻まれた（一定時間、目標へ近づけなかった）
				Engine::Vector3 Target = Engine::Vector3::Zero;		// 終えた時の行き先
				Engine::Vector3 EndPosition = Engine::Vector3::Zero;	// 終えた時の自分の位置
				int Retargets = 0;				// 向かっている間に別の物音などで行き先を変えた回数
			};
			const SearchReport& GetLastSearchReport() const noexcept { return m_lastSearchReport; }

			// trueの間は移動も向き直りも状態の変化もしない。決着した後に全ての鬼を止めるために使う。止めた時は頭を正面へ戻す。
			void SetHalted(bool halted) noexcept;
			bool IsHalted() const noexcept { return m_isHalted; }

			// 頭の向き（体＝Transformの向きからのずれ。ラジアン。+Xの側へ向くと正）。見回しでは体を止めて頭と上半身だけを向け、
			// 向きを変える時は頭が先に行き先を向く。視界（EnemyVision）はこの向きに付いて動き、見た目（CharacterFigure）は上半身・首・頭へ配分して回す。
			float GetLookYaw() const noexcept { return m_lookYaw; }
			// その場で見回している途中か（体を止めて、頭と上半身で左右を見ている）。
			bool IsLookingAround() const noexcept { return m_isLooking; }

			// 歩かずに、その場で体（Transform）の向きを変えている様子。角度はラジアンで、+Xの側へ回ると正（頭の向きと同じ）。
			// 見た目（CharacterFigure）が、足を踏み替えて回るモーションの再生位置を、体が回った角度に合わせるのに使う。
			using InPlaceTurn = EnemyMover::InPlaceTurn;
			const InPlaceTurn& GetInPlaceTurn() const noexcept { return m_mover.GetInPlaceTurn(); }

			// 巡回・捜索で歩く速さと、戦闘態勢・追跡で走る速さ（units/s）。
			void SetPatrolSpeed(float speed) noexcept;
			float GetPatrolSpeed() const noexcept { return m_patrolSpeed; }
			void SetChaseSpeed(float speed) noexcept;
			float GetChaseSpeed() const noexcept { return m_chaseSpeed; }
			// 向きを変える速さの上限（ラジアン/秒）と、巡回の各地点で立ち止まる秒数。
			void SetTurnSpeed(float radiansPerSecond) noexcept;
			float GetTurnSpeed() const noexcept { return m_mover.GetTuning().TurnSpeed; }
			// 向きを変える時に、止まった所から上限の速さまで加速する秒数（止まる手前の減速も同じ緩さ）。0なら等速で回る。
			void SetTurnSmoothSeconds(float seconds) noexcept;
			void SetWaitSeconds(float seconds) noexcept;
			// 歩き方（ステアリング）。経路を先へたどって向かう点までの距離、速さを変える加速度の上限（units/s²。0なら一瞬で変わる）、
			// 行き先の手前で減速を始める距離（0なら減速しない）、仲間から離れる半径と、離れる速さの上限（units/s。0なら離れない）。
			void SetPathLookAhead(float distance) noexcept;
			float GetPathLookAhead() const noexcept { return m_mover.GetTuning().PathLookAhead; }
			void SetMoveAcceleration(float acceleration) noexcept;
			float GetMoveAcceleration() const noexcept { return m_mover.GetTuning().MoveAcceleration; }
			void SetArriveSlowDistance(float distance) noexcept;
			float GetArriveSlowDistance() const noexcept { return m_mover.GetTuning().ArriveSlowDistance; }
			void SetSeparation(float radius, float strength) noexcept;
			float GetSeparationRadius() const noexcept { return m_mover.GetTuning().SeparationRadius; }
			float GetSeparationStrength() const noexcept { return m_mover.GetTuning().SeparationStrength; }
			// 今の歩く速さ（加減速の途中の値。止まっていれば0）。
			float GetMoveSpeed() const noexcept { return m_mover.GetMoveSpeed(); }
			// 主人公が見えている戦闘態勢中に、これ以上は近づかない水平距離。
			void SetChaseStopDistance(float distance) noexcept;
			float GetChaseStopDistance() const noexcept { return m_chaseStopDistance; }
			// 射撃を始める距離（射程）。主人公が見えている戦闘態勢中に、この水平距離の内側なら、近づかずに止まって銃を構える。
			// 0なら構えず、今までどおり、体が触れる手前（SetChaseStopDistance）まで詰める（撃たない警備兵。自己検証で、追い方だけを見る時にも使う）。
			void SetHoldDistance(float distance) noexcept;
			float GetHoldDistance() const noexcept { return m_holdDistance; }
			// 戦闘態勢で、主人公が見えていて、射程の内側で止まって銃を構えているか（直前のUpdate）。見た目が、構えのモーションを重ねるのに使う。
			bool IsAiming() const noexcept { return m_isAiming; }
			// 構えていて、さらに主人公の方を向き終えているか（撃ってよいか）。EnemyGunが読む。
			bool IsReadyToFire() const noexcept { return m_isReadyToFire; }
			// 捜索で見て回る範囲と、各地点で見回す秒数。
			void SetSearchParameters(float radius, float lookSeconds) noexcept;
			// 物音を聞いてから、立ち止まって音の方を向いている秒数。
			void SetHearingReactSeconds(float seconds) noexcept;

			// 視認係数のしきい値。捜索に入る値（これを超えると捜索）、発見の値（非戦闘でこれ以上なら発見）、
			// 追跡に移る値（戦闘態勢でこれを下回ると追跡）、戦闘扱いを解く値（追跡でこれを下回ると捜索へ戻る）。
			void SetThresholds(float search, float discover, float pursuit, float combatEnd) noexcept;
			float GetSearchThreshold() const noexcept { return m_searchThreshold; }
			float GetDiscoverThreshold() const noexcept { return m_discoverThreshold; }
			float GetPursuitThreshold() const noexcept { return m_pursuitThreshold; }
			float GetCombatEndThreshold() const noexcept { return m_combatEndThreshold; }
			// 捜索に入った時（物音・眠った仲間に気づいた時も）に、視認係数をここまで引き上げる。
			void SetSearchVisibility(float level) noexcept;
			float GetSearchVisibility() const noexcept { return m_searchVisibility; }
			// 発見してから戦闘態勢になるまで、立ち止まって反応している秒数。
			void SetDiscoverReactSeconds(float seconds) noexcept;
			float GetDiscoverReactSeconds() const noexcept { return m_discoverReactSeconds; }
			// 戦闘態勢で見失ってから、視認係数が100のまま下がらない秒数。
			void SetCombatHoldSeconds(float seconds) noexcept;
			float GetCombatHoldSeconds() const noexcept { return m_combatHoldSeconds; }

			// 麻酔銃が当たった時に呼ぶ。seconds秒眠り、起きるとshooterPositionの方を向いて警戒になる。
			// 眠っている間に当たったら、眠りの残りをsecondsへ戻す（眠りの回数は増やさない）。
			void Sleep(float seconds, const Engine::Vector3& shooterPosition) noexcept;
			bool IsSleeping() const noexcept { return m_state == State::Sleep; }
			float GetSleepRemaining() const noexcept { return m_sleepTimer; }
			// これまでに眠った回数。眠っている仲間に気づいたかを、眠り1回ごとに覚えるために使う。
			std::uint32_t GetSleepCount() const noexcept { return m_sleepCount; }
			// 眠りをすぐに解き、見る状態へ戻して巡回を続ける（警戒にはしない）。自己検証で条件をそろえる時に使う。
			void ResetSleep() noexcept;
			// 状態を巡回へ戻し、戦闘扱い・捜索の途中の記録を消す（位置と巡回の進み具合はそのまま）。自己検証で条件をそろえる時に使う。
			void ResetState() noexcept;
			// 起きた時の視認係数（0～100）。
			void SetWakeVisibility(float level) noexcept;
			// 眠って倒れる時に鳴らす音（渡された時とInitで読む。無ければ鳴らさない）と、その大きさ（0～1）。
			// 眠り1回につき、倒れるモーションに合わせて鳴らす（SetCollapseSoundTiming。眠っている間に撃ち直されても鳴らし直さない）。
			// AddComponentはInitを先に呼ぶので、Initの後に渡されても読めるよう、渡された時にも読む。
			void SetCollapseSound(std::filesystem::path path, float volume);
			// 倒れる音を鳴らす時刻（眠ってからの秒数）。倒れるモーション（膝から崩れて、うつ伏せに倒れる）の、
			// 膝が床に着く時刻と、体が床に着く時刻。モーションを替えたら、測り直して渡す。
			// kneeVolumeRateは、膝の音の大きさ（体の音に対する割合 0～1。0なら膝では鳴らさない）。
			// 渡さなければ、眠った後の最初のUpdateで、体の音を1回だけ鳴らす。
			void SetCollapseSoundTiming(float kneeSeconds, float bodySeconds, float kneeVolumeRate) noexcept;
			float GetCollapseKneeSeconds() const noexcept { return m_collapseKneeSeconds; }
			float GetCollapseBodySeconds() const noexcept { return m_collapseBodySeconds; }
			// 倒れる音を読めているか（自己検証で、鳴らせる状態かを確かめる）。
			bool HasCollapseSound() const noexcept { return m_collapseSound != nullptr; }
			// 倒れる音を鳴らそうとした回数（膝と体を別に数える。消音中・音が無い時も数える）。自己検証用。
			std::uint32_t GetCollapseSoundPlayCount() const noexcept { return m_collapseSoundPlayCount; }
			// 眠りから覚めて、起き上がるまでの秒数。その間は動かず、向きも変えない（倒れた姿勢から立ち上がる見た目に合わせる）。
			// 目は覚めているので、見えていれば視認係数は上がる。
			void SetWakeUpSeconds(float seconds) noexcept;
			float GetWakeUpSeconds() const noexcept { return m_wakeUpSeconds; }
			// 起き上がっている途中か。
			bool IsGettingUp() const noexcept { return m_wakeUpTimer > 0.0f; }
			// 仲間の鬼。眠っているのに気づく相手で、経路の上で間をあける相手でもある（知らせは声で届くので、直接は渡さない）。
			// Sceneが所有し、このComponentより長く生存させる。
			void AddAlly(EnemyController* ally);
			// 声（CalloutManager）で名乗る番号。置いた順に1から振る。自分の声を聞かないためと、譲る順を決めるために使う。
			void SetCalloutId(std::uint32_t id) noexcept { m_calloutId = id; }
			std::uint32_t GetCalloutId() const noexcept { return m_calloutId; }
			// 声の届く半径（水平）。自分の目で見て戦闘態勢になった時の発見の叫びと、見ている間の居場所の叫びが、この内側の仲間に届く。
			void SetAlertRadius(float radius) noexcept;
			float GetAlertRadius() const noexcept { return m_tactics.AlertRadius; }
			// 声が届くまでの秒数（聞いて、何が起きたか分かるまでの間）と、見ている間に居場所を叫ぶ間隔。
			void SetCalloutDelay(float seconds) noexcept;
			float GetCalloutDelay() const noexcept { return m_tactics.CalloutDelay; }
			void SetSpottedCalloutInterval(float seconds) noexcept;
			float GetSpottedCalloutInterval() const noexcept { return m_tactics.SpottedCalloutInterval; }
			// 推定の広がり：仲間の声で知った位置の最初の半径・知ってから主人公が動いたと見る速さ・広がりの上限。
			void SetUncertaintyParameters(float calloutRadius, float assumedSpeed, float maxRadius) noexcept;
			// 「連携」の調整値の束。
			const EnemyTacticsTuning& GetTacticsTuning() const noexcept { return m_tactics; }
			// 今の「たぶんこの辺り」の半径（知らなければ0）。ギズモと自己検証で使う。
			float GetUncertaintyRadius() const noexcept;
			// 物陰で撃ち合う段階。
			enum class CoverPhase : std::uint8_t {
				Moving,		// 物陰へ向かう
				Hiding,		// 隠れる（低い物陰ではしゃがむ）
				Exposing,	// 身を出して撃つ
			};
			// 見えている主人公と、物陰から撃ち合うか（自己検証で、止まって撃つ前提の項目では使わない）。
			void SetCoverEnabled(bool enabled) noexcept;
			// 物陰で撃ち合っているか、その段階と隠れる所。
			bool IsInCoverFight() const noexcept { return m_cover.IsActive; }
			CoverPhase GetCoverPhase() const noexcept { return m_cover.Phase; }
			const Engine::Vector3& GetCoverPosition() const noexcept { return m_cover.Choice.Position; }
			// 段階の名前（物陰で撃ち合っている間だけ。インスペクター用）。
			std::string GetCoverText() const;
			// 姿勢。しゃがむと目の高さ（EnemyVision）と体の当たり判定の高さを低くし、立つと元へ戻す。
			// 物陰で撃ち合う間に使う。眠る・状態をやり直す時は立つ。
			void SetCrouched(bool crouched) noexcept;
			bool IsCrouched() const noexcept { return m_isCrouched; }
			// 出口を押さえる・回り込むを使うか（自己検証で、使わない時と比べる）。
			void SetTacticsEnabled(bool useHoldExit, bool useFlank) noexcept;
			// 見失った後に、仲間と探す所を分けるか（自己検証で、使わない時と比べる）。
			void SetSplitSearchEnabled(bool enabled) noexcept { m_tactics.UseSplitSearch = enabled; }
			// 戦闘態勢で見えていない間の役と行き先（宣言している物）。宣言していなければHasTacticIntentがfalse。
			bool HasTacticIntent() const noexcept { return m_intent.HasValue; }
			EnemyTactics::Role GetTacticRole() const noexcept { return m_intent.IntentRole; }
			const Engine::Vector3& GetTacticDestination() const noexcept { return m_intent.Destination; }
			// 出口に着いて、部屋の方を向いて構えて待っているか。
			bool IsTacticHolding() const noexcept;
			// 役の名前と、決めてからの秒数（戦闘態勢で宣言している間だけ。インスペクター用）。
			std::string GetTacticText() const;
			// 声を経ずに、すぐ戦闘態勢を知らせる（自己検証で条件をそろえる時に使う）。反応なしで戦闘態勢になり、knownPositionへ走る。
			// 眠っている間・止められている間・自分の発見の反応中は変わらない。知らされた側は叫ばない。
			void ReceiveAlert(const Engine::Vector3& knownPosition) noexcept;
			// 最後に知った主人公の位置。HasKnownPositionがfalseの間は使わない。
			bool HasKnownPosition() const noexcept { return m_memory.HasValue; }
			const Engine::Vector3& GetKnownPosition() const noexcept { return m_memory.Center; }
			// 主人公について知っている事（中心・知った時刻・出どころ）。
			const EnemyMemory& GetMemory() const noexcept { return m_memory; }
			// 足元の位置。Transformがなければ原点。
			Engine::Vector3 GetPosition() const noexcept;
			// 巡回で地点に着いた回数と、壁に阻まれて次の地点へ移った回数。巡回路がステージと合っているかの検査に使う。
			std::uint32_t GetPatrolArrivedCount() const noexcept { return m_patrolArrivedCount; }
			std::uint32_t GetPatrolBlockedCount() const noexcept { return m_patrolBlockedCount; }

			// 戦闘態勢・追跡の間に、今どの行動をしているか（ビヘイビアツリーの走っている枝の名前。「戦闘 > 戦闘態勢 > …」）。
			// それ以外の状態では空。インスペクター・ギズモに出す。
			std::string GetActivityText() const;

			// 今の経路の残り（曲がる角と行き先。行き先に着く・向かい終えると空）。自己検証・ギズモ用。
			const std::vector<Engine::Vector3>& GetPath() const noexcept { return m_mover.GetPath(); }
			std::size_t GetPathIndex() const noexcept { return m_mover.GetPathIndex(); }
			// これまでに経路を引いた回数（自己検証用）。
			std::uint32_t GetPathPlanCount() const noexcept { return m_mover.GetPathPlanCount(); }

			// 向かっている目標・今の経路と、捜索で見て回る地点を、エディタのギズモとして床の上に描く。
			void OnDrawGizmos() override;

			// 巡回路を差し替え、最初の地点に立って次の地点を向いた状態から巡回をやり直す（読み込み時と、最初の配置で巡回路を変えた時）。
			void SetWaypoints(std::vector<Engine::Vector3> waypoints);
			// 巡回路だけを差し替える。今いる位置と状態はそのまま（プレイの途中で止めて、エディタで巡回路を変えた時）。
			void ReplaceRoute(std::vector<Engine::Vector3> waypoints);
			const std::vector<Engine::Vector3>& GetWaypoints() const noexcept { return m_waypoints; }

			// 速さ・待ち時間・捜索の値・視認係数のしきい値と緩急を鬼の調整値として、巡回路を1体ごとの置き方として出す。
			const char* GetTypeName() const noexcept override { return "EnemyController"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			using MoveResult = EnemyMover::MoveResult;

			void ResolveComponents() noexcept;
			// 倒れる音を、渡されたパスから読み直す（無ければ持たない）。
			void LoadCollapseSound();
			// 眠ってからの秒数を進め、膝が着く時刻・体が着く時刻を過ぎたフレームに、倒れる音を鳴らす。
			void UpdateCollapseSound(float deltaTime);
			void UpdateState() noexcept;
			void UpdatePatrol(float deltaTime) noexcept;
			void UpdateSearch(float deltaTime) noexcept;
			void UpdateDiscovered(float deltaTime) noexcept;
			// 戦闘態勢・追跡の中身（EnemyControllerCombat.cpp）。状態は変えず、ビヘイビアツリーで「どう動くか」を決める。
			void UpdateCombat(float deltaTime) noexcept;
			void UpdatePursuit(float deltaTime) noexcept;
			void BuildCombatTree();
			bool IsCombatState() const;
			bool IsPursuitState() const;
			bool IsTargetVisible() const;
			bool IsNotArrived() const;
			// 見えている：射程の内側なら止まって構え、外なら走って近づく。
			Engine::AI::NodeStatus ActEngage(float deltaTime);
			// 最後に知った所へ走る（戦闘態勢は一定の間隔で経路を引き直す）。着いたら見回し・見て回る準備をしてSuccess。
			Engine::AI::NodeStatus ActRunToKnownInCombat(float deltaTime);
			Engine::AI::NodeStatus ActRunToKnownInPursuit(float deltaTime);
			// 着いた所で見回す（戦闘態勢はその場で、追跡は周りの地点を歩いて回る）。
			Engine::AI::NodeStatus ActLookAroundHere(float deltaTime);
			Engine::AI::NodeStatus ActSearchAround(float deltaTime);
			// 立ち位置（EnemyControllerTactics.cpp）。見えていない間に役と行き先を決め直し、宣言する。
			void UpdateTactics(float deltaTime) noexcept;
			void DecideTactics(float now, bool isForced) noexcept;
			void AdoptDecision(const EnemyTactics::Decision& decision, float now) noexcept;
			void EmitIntent() noexcept;
			void StoreAllyIntent(const EnemyTactics::AllyIntent& intent) noexcept;
			// 先に決めた仲間が、同じ出口・同じ向きを受け持っていて、自分が譲るべきか。
			bool IsYieldingIntent() const noexcept;
			void ClearTactics() noexcept;
			bool IsHoldingExitRole() const;
			bool IsFlankingRole() const;
			// 出口へ走り、着いたら部屋の方を向いて構えて待つ。行けなければ役をやめてFailure。
			Engine::AI::NodeStatus ActHoldExit(float deltaTime);
			// 回り込む点へ走り、着いたら役を「追う」に替えてFailure（次の枝で推定の中心へ入る）。
			Engine::AI::NodeStatus ActFlank(float deltaTime);
			void DrawTacticsGizmos() const;
			// 物陰で撃ち合う（EnemyControllerCover.cpp）。見えている間に物陰を選び、隠れては身を出して撃つ。
			void UpdateCover(float deltaTime) noexcept;
			bool ChooseCover(float now, int excluded) noexcept;
			void LeaveCover() noexcept;
			EnemyCover::Settings MakeCoverSettings() const noexcept;
			void EnterCoverHide() noexcept;
			void EnterCoverExpose() noexcept;
			bool IsCoverFighting() const;
			Engine::AI::NodeStatus ActCoverFight(float deltaTime);
			void DrawCoverGizmos() const;
			// 聞いた宣言を忘れ、宣言を念押しする（戦闘態勢・追跡の間、毎フレーム）。
			void UpdateIntentUpkeep(float deltaTime) noexcept;
			// 見失った後、仲間と分けて探す地点を選び、歩いて行って見回す。選べる地点が無ければFailure（周りを見て回る）。
			bool IsSplitSearchEnabled() const;
			Engine::AI::NodeStatus ActSplitSearch(float deltaTime);
			// 着いた所で見回し、visitPointsなら捜索の地点も歩いて回る（地点が尽きたら、その場で見回し続ける）。
			void UpdateLookAround(float deltaTime, bool visitPoints) noexcept;
			// 見回しの途中の時刻から、頭を向ける先と、そこへ寄せる秒数を決める（片側→止まる→反対側→止まる→正面）。
			void UpdateLookSweep() noexcept;
			// 頭の向きを、このフレームの向ける先へ寄せ、視界へ渡す。
			void UpdateHead(float deltaTime) noexcept;
			// 頭をすぐ正面へ戻す（止めた時・眠った時・状態をやり直した時）。
			void ResetHead() noexcept;
			// 巡回路の最初の地点から、見回しの形を鬼ごとにずらす決まった値を作る。
			void UpdateLookSeed() noexcept;
			// 今の状態に合わせた、視認係数の上がる倍率と下がる速さをEnemyVisionへ渡す。
			void ApplyVisibilityRates() noexcept;
			// 見えていれば、最後に知った位置を主人公の今の位置にする。見えていたらtrue。
			bool SyncKnownPositionFromSight() noexcept;
			// このフレームに届いた仲間の声を聞く。発見の叫びなら（巡回・警戒・捜索の間）戦闘態勢になる。
			// 戦闘態勢・追跡の間は、自分の知っている事より新しい位置なら覚える。新しい位置を知ったらtrue。
			bool HearCallouts() noexcept;
			// 戦闘態勢で主人公が見えている間、決めた間隔で居場所を叫ぶ。
			void UpdateSpottedCallout(float deltaTime) noexcept;
			// 知っている位置を、声にして叫ぶ。
			void EmitCallout(std::uint8_t kind) noexcept;
			// 主人公の位置を、今の時刻と出どころ付きで覚える。
			void Remember(const Engine::Vector3& position, EnemyMemory::Source source) noexcept;
			// 眠った仲間か物音に気づいたら、調べる位置と出どころを返す（眠った仲間を先に見る）。
			bool NoticeSleepingAllyOrNoise(Engine::Vector3& outPosition, EnemyMemory::Source& outSource);
			// 届いている物音があれば、その発生位置を返す。
			bool HearNoise(Engine::Vector3& outPosition) const;
			// まだ気づいていない眠った仲間が見えたら、そのそばの調べに行く位置を返す。
			bool NoticeSleepingAlly(Engine::Vector3& outPosition);
			void WakeUp() noexcept;

			void EnterPatrol(bool fromNearestWaypoint) noexcept;
			void EnterCaution(bool returnToNearestWaypoint) noexcept;
			// targetを捜索しに行く。reactなら、歩き出す前に立ち止まって行き先の方を向く（物音・眠った仲間）。
			void EnterSearch(const Engine::Vector3& target, bool react, EnemyMemory::Source source) noexcept;
			// 捜索の途中で行き先を変える。立ち止まり直しはしない。
			void RetargetSearch(const Engine::Vector3& target, EnemyMemory::Source source) noexcept;
			void EnterDiscovered() noexcept;
			// alertAlliesなら、発見の叫びを上げる（自分の目で見て戦闘態勢になった時）。
			void EnterCombat(bool alertAllies) noexcept;
			void EnterPursuit() noexcept;
			// 追跡から、戦闘扱いを解いた捜索へ移る。見て回っている途中なら、そのまま続ける。
			void EnterSearchAfterCombat() noexcept;
			// 着いた所から前・左・右へレイを飛ばし、壁の手前までの範囲で見て回る地点を決めて、見回しを始める。
			void BeginLookAround() noexcept;
			void StartLook() noexcept;

			float GetYaw() const noexcept;

			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			EnemyVision* m_vision = nullptr;						// 同じGameObjectが所有する。
			Engine::Component::CapsuleCollider* m_body = nullptr;	// 同じGameObjectが所有する。しゃがむと高さを変える。
			// 姿勢。しゃがんでいるか、しゃがむ前の目と体の高さ（立つ時に戻す）、しゃがんだ時の目と体の高さ。
			bool m_isCrouched = false;
			float m_standEyeHeight = 0.0f;
			float m_standBodyHeight = 0.0f;
			float m_crouchEyeHeight = 50.0f;
			float m_crouchBodyHeight = 55.0f;
			std::vector<Engine::Vector3> m_waypoints;
			std::size_t m_targetIndex = 1;	// 次に向かう巡回地点。
			bool m_hasStarted = false;		// 1回でも動いたか（Updateで進んだか）。動き出した後は、巡回路を変えても最初の地点へ飛ばさない。
			float m_waitTimer = 0.0f;		// 0より大きい間は巡回地点で立ち止まっている。
			std::uint32_t m_patrolArrivedCount = 0;
			std::uint32_t m_patrolBlockedCount = 0;
			float m_baseHeight = 0.0f;		// 足元の高さ。押し合いで上下へずれないよう毎フレーム戻す。

			float m_patrolSpeed = 65.0f;
			float m_chaseSpeed = 120.0f;
			float m_waitSeconds = 1.0f;
			float m_chaseStopDistance = 35.0f;
			float m_holdDistance = 380.0f;
			// 射程の内側で止まっているか（止まった後は、少し離れられただけでは歩き出さない）と、このフレームに構えているか・撃ってよいか。
			bool m_isHolding = false;
			bool m_isAiming = false;
			bool m_isReadyToFire = false;
			float m_searchRadius = 150.0f;
			float m_searchLookSeconds = 2.6f;
			float m_hearingReactSeconds = 0.5f;
			float m_wakeVisibility = 20.0f;
			float m_wakeUpSeconds = 1.0f;
			float m_wakeUpTimer = 0.0f;	// 起き上がり終えるまでの残り秒数

			// 視認係数のしきい値（企画書「警備兵の状態と視認係数」）。
			float m_searchThreshold = 25.0f;
			float m_discoverThreshold = 70.0f;
			float m_pursuitThreshold = 80.0f;
			float m_combatEndThreshold = 50.0f;
			float m_searchVisibility = 40.0f;
			float m_discoverReactSeconds = 0.7f;
			float m_combatHoldSeconds = 3.0f;
			// 企画書「警備兵の連携」。声・推定の広がりの調整値の束。
			EnemyTacticsTuning m_tactics;
			// 次に居場所を叫ぶまでの残り秒数（戦闘態勢の間に数える）と、声で名乗る番号。
			float m_spottedCalloutTimer = 0.0f;
			std::uint32_t m_calloutId = 0;
			// 立ち位置。聞いた仲間の宣言（番号ごとに最新の1つと、聞いた時刻）、今の自分の宣言と決めた中身、
			// 次に決め直すまでと次に念押しするまでの秒数、行き先に着いたか、決めた時の推定の中心。
			struct HeardIntent {
				EnemyTactics::AllyIntent Intent;
				float HeardTime = 0.0f;
			};
			std::vector<HeardIntent> m_heardIntents;
			EnemyTactics::CurrentIntent m_intent;
			EnemyTactics::Decision m_decision;
			float m_decideTimer = 0.0f;
			float m_intentRepeatTimer = 0.0f;
			bool m_tacticArrived = false;
			Engine::Vector3 m_decisionCenter = Engine::Vector3::Zero;
			// 回り込む点に着いて、推定の中心へ入り始めたか。その時の推定の中心と、入る向き。
			// 推定が大きく動く・主人公が見えるまでは、同じ推定に対して回り込みへ戻らない（点と中心の間を行き来しない）。
			bool m_hasFlanked = false;
			Engine::Vector3 m_flankedCenter = Engine::Vector3::Zero;
			Engine::Vector3 m_flankedEntry = Engine::Vector3::Zero;
			// 見失った後に、もう見た所（追跡を始めた時に空にする）。
			std::vector<Engine::Vector3> m_searchedPoints;
			// 物陰で撃ち合う。選んだ物陰・段階・段階の秒数・見えないまま身を出している秒数・身を出した時の撃った回数、
			// 物陰を次に選ぶ（見直す）までの秒数と、隠れた回数（隠れる秒数の揺れに使う）。
			struct CoverFight {
				bool IsActive = false;
				EnemyCover::Choice Choice;
				CoverPhase Phase = CoverPhase::Moving;
				float PhaseTimer = 0.0f;
				float BlindTimer = 0.0f;
				std::uint32_t ShotsAtExpose = 0;
			};
			CoverFight m_cover;
			float m_coverTimer = 0.0f;
			std::uint32_t m_coverCount = 0;
			// 状態ごとの緩急（企画書「視認係数の上がり方と下がり方（初版の値）」）。上がる倍率と、見えていない間に1秒で下がる量。
			float m_cautionRiseMultiplier = 1.0f;
			float m_searchRiseMultiplier = 1.0f;
			float m_afterCombatRiseMultiplier = 1.5f;
			float m_cautionDecay = 12.5f;
			float m_searchDecay = 3.0f;
			float m_combatDecay = 5.0f;
			float m_pursuitDecay = 3.0f;
			float m_afterCombatDecay = 2.5f;

			// 眠りの状態。起きた時に向く位置と、眠った回数。
			float m_sleepTimer = 0.0f;
			std::uint32_t m_sleepCount = 0;
			// 倒れる音と、その大きさ。音を鳴らし始めた眠りの回数（m_sleepCountがこれより大きければ、新しい眠り）。
			std::filesystem::path m_collapseSoundPath;
			std::shared_ptr<Engine::Resource::SoundResource> m_collapseSound;
			float m_collapseVolume = 1.0f;
			std::uint32_t m_collapseSoundCount = 0;
			// 倒れる音を鳴らす時刻（眠ってからの秒数）と、膝の音の大きさの割合。
			float m_collapseKneeSeconds = 0.0f;
			float m_collapseBodySeconds = 0.0f;
			float m_collapseKneeVolumeRate = 0.0f;
			// 倒れる音の進み具合：次に鳴らす音（膝 → 体 → 鳴らし終えた）と、眠ってからの秒数。
			enum class CollapseStage { Knee, Body, Done };
			CollapseStage m_collapseStage = CollapseStage::Done;
			float m_collapseElapsed = 0.0f;
			std::uint32_t m_collapseSoundPlayCount = 0;
			Engine::Vector3 m_wakeLookPosition = Engine::Vector3::Zero;
			// 仲間の鬼（非所有）と、それぞれの何回目の眠りに気づいたか（m_alliesと同じ並び）。
			std::vector<EnemyController*> m_allies;
			std::vector<std::uint32_t> m_noticedSleepCounts;

			// 主人公について知っている事。中心は最後に知った位置（見えた位置・音の地点・眠った仲間のそば）で、
			// 警戒で向く先と、捜索・戦闘態勢・追跡の行き先。
			EnemyMemory m_memory;
			bool m_hasArrived = false;			// 行き先（最後に知った位置）に着いたか、阻まれて向かい終えたか。
			bool m_isAfterCombat = false;		// 一度戦闘になった後、まだ巡回へ戻り切っていないか。
			bool m_returnToNearest = false;		// 巡回へ戻る時、中断した地点でなく、いちばん近い地点から続けるか。
			float m_reactTimer = 0.0f;			// 捜索で歩き出す前に立ち止まっている残り秒数と、発見で反応している秒数。
			float m_lostTimer = 0.0f;			// 戦闘態勢で見失ってからの秒数。
			int m_searchRetargets = 0;
			SearchReport m_lastSearchReport;

			// 見て回る地点。行き先に着いた時に、壁の手前までの範囲で決める。
			std::vector<Engine::Vector3> m_searchPoints;
			std::size_t m_searchIndex = 0;
			float m_lookTimer = 0.0f;
			bool m_isLooking = false;
			// 1回の見回しの形（StartLookで決める）。最初に向く側（+1か-1）、片側・反対側へ向く角度、それぞれで止まって見る秒数。
			float m_lookFirstSide = 1.0f;
			float m_lookAngleA = 0.0f;
			float m_lookAngleB = 0.0f;
			float m_lookHoldA = 0.0f;
			float m_lookHoldB = 0.0f;
			// これまでに始めた見回しの回数と、鬼ごとにずらす値。乱数を使わず、この2つから見回しの形を決める（自己検証が毎回同じに動く）。
			std::uint32_t m_lookCount = 0;
			float m_lookSeed = 0.0f;

			// 頭の向き（体からのずれ）と、その変わる速さ。毎フレーム、向ける先（m_lookTarget）へばねで寄せる。
			// 向ける先は、何もしなければ正面（0）。見回し・向き替えが、そのフレームの向ける先と寄せる秒数を書く。
			float m_lookYaw = 0.0f;
			float m_lookVelocity = 0.0f;
			float m_lookTarget = 0.0f;
			float m_lookSmoothSeconds = 0.2f;

			// 体を動かす部品（経路・歩き方・向き替え・仲間との間隔）。
			EnemyMover m_mover;
			// 戦闘態勢・追跡の中身のビヘイビアツリー（Initで組み立てる）。
			Engine::AI::Tree<EnemyController> m_combatTree;

			State m_state = State::Patrol;
			bool m_isHalted = false;
		};
	} // namespace Component
} // namespace Game
