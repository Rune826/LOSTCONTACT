#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Transform;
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
			struct InPlaceTurn {
				bool IsTurning = false;		// その場で回っている途中か（回り終えたフレームまで）。歩き出した・止まった・回らなかったフレームはfalse
				float TotalAngle = 0.0f;	// この向き替えで合計どれだけ回るか（回った角度 ＋ 行き先までの残り）。符号が回る向き
				float TurnedAngle = 0.0f;	// 回り始めてから、ここまでに回った角度（TotalAngleと同じ符号）
			};
			const InPlaceTurn& GetInPlaceTurn() const noexcept { return m_inPlaceTurn; }

			// 巡回・捜索で歩く速さと、戦闘態勢・追跡で走る速さ（units/s）。
			void SetPatrolSpeed(float speed) noexcept;
			float GetPatrolSpeed() const noexcept { return m_patrolSpeed; }
			void SetChaseSpeed(float speed) noexcept;
			float GetChaseSpeed() const noexcept { return m_chaseSpeed; }
			// 向きを変える速さの上限（ラジアン/秒）と、巡回の各地点で立ち止まる秒数。
			void SetTurnSpeed(float radiansPerSecond) noexcept;
			float GetTurnSpeed() const noexcept { return m_turnSpeed; }
			// 向きを変える時に、止まった所から上限の速さまで加速する秒数（止まる手前の減速も同じ緩さ）。0なら等速で回る。
			void SetTurnSmoothSeconds(float seconds) noexcept;
			void SetWaitSeconds(float seconds) noexcept;
			// 歩き方（ステアリング）。経路を先へたどって向かう点までの距離、速さを変える加速度の上限（units/s²。0なら一瞬で変わる）、
			// 行き先の手前で減速を始める距離（0なら減速しない）、仲間から離れる半径と、離れる速さの上限（units/s。0なら離れない）。
			void SetPathLookAhead(float distance) noexcept;
			float GetPathLookAhead() const noexcept { return m_pathLookAhead; }
			void SetMoveAcceleration(float acceleration) noexcept;
			float GetMoveAcceleration() const noexcept { return m_moveAcceleration; }
			void SetArriveSlowDistance(float distance) noexcept;
			float GetArriveSlowDistance() const noexcept { return m_arriveSlowDistance; }
			void SetSeparation(float radius, float strength) noexcept;
			float GetSeparationRadius() const noexcept { return m_separationRadius; }
			float GetSeparationStrength() const noexcept { return m_separationStrength; }
			// 今の歩く速さ（加減速の途中の値。止まっていれば0）。
			float GetMoveSpeed() const noexcept { return m_moveSpeed; }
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
			// 眠りから覚めて、起き上がるまでの秒数。その間は動かず、向きも変えない（倒れた姿勢から立ち上がる見た目に合わせる）。
			// 目は覚めているので、見えていれば視認係数は上がる。
			void SetWakeUpSeconds(float seconds) noexcept;
			float GetWakeUpSeconds() const noexcept { return m_wakeUpSeconds; }
			// 起き上がっている途中か。
			bool IsGettingUp() const noexcept { return m_wakeUpTimer > 0.0f; }
			// 仲間の鬼。眠っているのに気づく相手で、戦闘態勢を伝え、見えている位置を共有する相手でもある。
			// Sceneが所有し、このComponentより長く生存させる。
			void AddAlly(EnemyController* ally);
			// 自分の目で見て戦闘態勢になった時に、この水平距離以内の起きている仲間へ伝える。
			void SetAlertRadius(float radius) noexcept;
			float GetAlertRadius() const noexcept { return m_alertRadius; }
			// 仲間から戦闘態勢を伝えられた時に呼ばれる。反応なしで戦闘態勢になり、knownPositionへ走る。
			// 眠っている間・止められている間・自分の発見の反応中は変わらない。伝えられた側からは、さらに伝えない。
			void ReceiveAlert(const Engine::Vector3& knownPosition) noexcept;
			// 戦闘態勢・追跡の間に、自分の目で主人公が見えているか。仲間が位置を共有するために読む。
			bool IsSharingSight() const noexcept;
			// 最後に知った主人公の位置。HasKnownPositionがfalseの間は使わない。
			bool HasKnownPosition() const noexcept { return m_hasKnownPosition; }
			const Engine::Vector3& GetKnownPosition() const noexcept { return m_knownPosition; }
			// 足元の位置。Transformがなければ原点。
			Engine::Vector3 GetPosition() const noexcept;
			// 巡回で地点に着いた回数と、壁に阻まれて次の地点へ移った回数。巡回路がステージと合っているかの検査に使う。
			std::uint32_t GetPatrolArrivedCount() const noexcept { return m_patrolArrivedCount; }
			std::uint32_t GetPatrolBlockedCount() const noexcept { return m_patrolBlockedCount; }

			// 今の経路の残り（曲がる角と行き先。行き先に着く・向かい終えると空）。自己検証・ギズモ用。
			const std::vector<Engine::Vector3>& GetPath() const noexcept { return m_path; }
			std::size_t GetPathIndex() const noexcept { return m_pathIndex; }
			// これまでに経路を引いた回数（自己検証用）。
			std::uint32_t GetPathPlanCount() const noexcept { return m_pathPlanCount; }

			// 向かっている目標・今の経路と、捜索で見て回る地点を、エディタのギズモとして床の上に描く。
			void OnDrawGizmos() override;

			// 巡回路を差し替え、最初の地点に立って次の地点を向いた状態から巡回をやり直す（読み込み時と、最初の配置で巡回路を変えた時）。
			void SetWaypoints(std::vector<Engine::Vector3> waypoints);
			// 巡回路だけを差し替える。今いる位置と状態はそのまま（プレイの途中で止めて、エディタで巡回路を変えた時）。
			void ReplaceRoute(std::vector<Engine::Vector3> waypoints);
			const std::vector<Engine::Vector3>& GetWaypoints() const noexcept { return m_waypoints; }

			// 速さ・待ち時間・捜索の値・視認係数のしきい値と緩急を鬼の調整値として、巡回路を1体ごとの置き方として出す。
			const char* GetTypeName() const noexcept override { return "EnemyController"; }
			void Reflect(Engine::Editor::PropertyVisitor& visitor) override;

		private:
			enum class MoveResult {
				Moving,		// 目標へ進んでいる途中、または向き直っている。
				Arrived,	// 目標に着いた。
				Blocked,	// 経路が無い（行けない所）か、しばらく経路の残りが縮んでいない。阻まれたとみなす。
			};

			void ResolveComponents() noexcept;
			void UpdateState() noexcept;
			void UpdatePatrol(float deltaTime) noexcept;
			void UpdateSearch(float deltaTime) noexcept;
			void UpdateDiscovered(float deltaTime) noexcept;
			void UpdateCombat(float deltaTime) noexcept;
			void UpdatePursuit(float deltaTime) noexcept;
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
			// 届いている物音があれば、その発生位置を返す。
			bool HearNoise(Engine::Vector3& outPosition) const;
			// まだ気づいていない眠った仲間が見えたら、そのそばの調べに行く位置を返す。
			bool NoticeSleepingAlly(Engine::Vector3& outPosition);
			void WakeUp() noexcept;

			void EnterPatrol(bool fromNearestWaypoint) noexcept;
			void EnterCaution(bool returnToNearestWaypoint) noexcept;
			// targetを捜索しに行く。reactなら、歩き出す前に立ち止まって行き先の方を向く（物音・眠った仲間）。
			void EnterSearch(const Engine::Vector3& target, bool react) noexcept;
			// 捜索の途中で行き先を変える。立ち止まり直しはしない。
			void RetargetSearch(const Engine::Vector3& target) noexcept;
			void EnterDiscovered() noexcept;
			// alertAlliesなら、周りの仲間へ伝える（自分の目で見て戦闘態勢になった時）。
			void EnterCombat(bool alertAllies) noexcept;
			// 見えている仲間（戦闘扱い）がいれば、その仲間が見ている位置を返す。
			bool FindAllySighting(Engine::Vector3& outPosition) const noexcept;
			void EnterPursuit() noexcept;
			// 追跡から、戦闘扱いを解いた捜索へ移る。見て回っている途中なら、そのまま続ける。
			void EnterSearchAfterCombat() noexcept;
			// 着いた所から前・左・右へレイを飛ばし、壁の手前までの範囲で見て回る地点を決めて、見回しを始める。
			void BeginLookAround() noexcept;
			void StartLook() noexcept;

			// targetへ、経路を引いてその上を水平に進む。targetまでの水平距離がarriveDistance以内なら着いた。
			// requireFacingなら、向き直ってから歩き出す（歩いている途中の曲がり角では、大きく曲がる時だけ止まって向き直る）。
			// 経路が引けなければ、その場でBlockedを返す。checkProgressなら、しばらく経路の残りが縮まない時もBlockedを返す。
			// 経路は、行き先が大きく動いた時と、戦闘態勢の間の一定間隔で引き直す。着いた・阻まれた時は捨てる。
			MoveResult MoveTowards(
				const Engine::Vector3& target,
				float speed,
				float arriveDistance,
				bool requireFacing,
				bool checkProgress,
				float deltaTime);
			// 阻まれたかの判定（経路の残りの最短）を数え直す。
			void ResetProgress() noexcept;
			// 今の経路を捨てる（次のMoveTowardsで引き直す）。状態が変わった時・行き先へ向かい終えた時に呼ぶ。
			void ClearPath() noexcept;
			// targetまでの経路を引く。メッシュが無ければ、まっすぐ向かう1本の経路にする。引けたらtrue。
			bool PlanPath(const Engine::Vector3& target);
			// 経路の曲がり角を、曲がる外側へ少しずらす（角を丸く回る余地を作る。ずらした所と前後の区間が通れる時だけ）。startは経路の始点。
			void WidenPathCorners(const Engine::Vector3& start);
			// 向かう点（経路を先を見る距離だけたどった点）。そこまでまっすぐ通れなければ次の曲がり角そのものを返し、outIsCornerをtrueにする。
			Engine::Vector3 ComputeSteeringPoint(const Engine::Vector3& position, const Engine::Vector3& target, bool& outIsCorner) const;
			// positionからnextへの一歩のうち、体が触れる距離より近くなる仲間へ近づく向きの成分を消した、次の位置。
			Engine::Vector3 KeepAllyGap(const Engine::Vector3& position, const Engine::Vector3& next) const noexcept;
			// 近くの仲間から離れる向きの速さ（units/s）。
			Engine::Vector3 ComputeSeparation(const Engine::Vector3& position) const noexcept;
			// positionから、今の経路の残り（最後の点はtarget）をたどった長さ。
			float GetRemainingPathLength(const Engine::Vector3& position, const Engine::Vector3& target) const noexcept;
			// 水平方向directionへ、加速・減速しながら向きを変える（行き過ぎない）。頭は先に行き先の方を向く。
			// 歩き出してよい所まで向いていればtrue。
			bool TurnTowards(const Engine::Vector3& direction, float deltaTime) noexcept;
			void FaceDirectionImmediately(const Engine::Vector3& direction) noexcept;
			float GetYaw() const noexcept;
			// このフレームに、歩かずに体を回したかから、その場の向き替えの様子（m_inPlaceTurn）を進める。Updateの終わりに呼ぶ。
			void UpdateInPlaceTurn() noexcept;

			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			EnemyVision* m_vision = nullptr;						// 同じGameObjectが所有する。
			std::vector<Engine::Vector3> m_waypoints;
			std::size_t m_targetIndex = 1;	// 次に向かう巡回地点。
			bool m_hasStarted = false;		// 1回でも動いたか（Updateで進んだか）。動き出した後は、巡回路を変えても最初の地点へ飛ばさない。
			float m_waitTimer = 0.0f;		// 0より大きい間は巡回地点で立ち止まっている。
			std::uint32_t m_patrolArrivedCount = 0;
			std::uint32_t m_patrolBlockedCount = 0;
			float m_baseHeight = 0.0f;		// 足元の高さ。押し合いで上下へずれないよう毎フレーム戻す。

			float m_patrolSpeed = 65.0f;
			float m_chaseSpeed = 120.0f;
			float m_turnSpeed = DirectX::XMConvertToRadians(270.0f);
			float m_turnSmoothSeconds = 0.25f;
			// 体が回っている速さ（ラジアン/秒。+Xの側へ回ると正）と、このフレームに向きを変えたか（変えなかったフレームは止まっているので0に戻す）。
			float m_turnVelocity = 0.0f;
			bool m_hasTurnedThisFrame = false;
			// このフレームに体を回した角度と、行き先までの残り（TurnTowardsが書く）。このフレームに位置を動かしたか（MoveTowardsが書く）。
			float m_turnStepThisFrame = 0.0f;
			float m_turnRemainingThisFrame = 0.0f;
			bool m_hasMovedThisFrame = false;
			InPlaceTurn m_inPlaceTurn;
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
			// 企画書「警備兵の連携」。
			float m_alertRadius = 600.0f;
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
			Engine::Vector3 m_wakeLookPosition = Engine::Vector3::Zero;
			// 仲間の鬼（非所有）と、それぞれの何回目の眠りに気づいたか（m_alliesと同じ並び）。
			std::vector<EnemyController*> m_allies;
			std::vector<std::uint32_t> m_noticedSleepCounts;

			// 最後に知った主人公の位置（見えた位置・音の地点・眠った仲間のそば）。警戒で向く先と、捜索・戦闘態勢・追跡の行き先。
			Engine::Vector3 m_knownPosition = Engine::Vector3::Zero;
			bool m_hasKnownPosition = false;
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

			// 阻まれたかの判定。経路の残りの長さの最短が縮まらない時間を数える。
			float m_bestDistance = 0.0f;
			float m_stuckTimer = 0.0f;
			bool m_hasBestDistance = false;

			// 経路（曲がる角と行き先の並び。最後の点は、たどる時に今の行き先へ置き換える）と、次に向かう点の番号。
			std::vector<Engine::Vector3> m_path;
			std::size_t m_pathIndex = 0;
			Engine::Vector3 m_pathGoal = Engine::Vector3::Zero;	// 経路を引いた時の行き先
			Engine::Vector3 m_pathStart = Engine::Vector3::Zero;	// 経路を引いた時の自分の位置（1つ目の曲がり角へ入る向きを知るのに使う）
			bool m_hasPathPlan = false;		// 今の行き先へ経路を引いたか（引けなかった時もtrue。行き先が動くまで引き直さない）
			bool m_isPathFound = false;		// 引けたか
			bool m_isWalkingPath = false;	// 今の経路の上を歩き出したか（歩き出す前だけ、向き直るのを待つ）
			float m_repathTimer = 0.0f;		// 戦闘態勢で、次に経路を引き直すまでの秒数
			Engine::Vector3 m_steerPoint = Engine::Vector3::Zero;	// このフレームに向かった点（ギズモの表示用）
			// 歩き方（ステアリング）の調整値と、今の歩く速さ。
			float m_pathLookAhead = 30.0f;
			float m_moveAcceleration = 240.0f;
			float m_arriveSlowDistance = 40.0f;
			float m_separationRadius = 40.0f;
			float m_separationStrength = 60.0f;
			float m_moveSpeed = 0.0f;
			std::uint32_t m_pathPlanCount = 0;
			Engine::Vector3 m_moveTarget = Engine::Vector3::Zero;	// ギズモの表示用。

			State m_state = State::Patrol;
			bool m_isHalted = false;
		};
	} // namespace Component
} // namespace Game
