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

		// 鬼の巡回・追跡・捜索を受け持つ。同じGameObjectのEnemyVisionが持つ視認係数（0～100）から状態を決める。
		// 通常は巡回路を歩き、気づきかけたら立ち止まって確かめ、満タンで追跡する。
		// 巡回・捜索中に物音（NoiseManager）が届くと、立ち止まって音の方を向いてから音の地点を調べに行く。
		// 見失ったら最後に見た位置まで追い、それでも見えなければ周りを捜索してから巡回へ戻る。
		// 麻酔銃が当たると、その場で眠って何も見ず・聞かず、起きると撃たれた位置の方を向いて不審から再開する。
		// 巡回・捜索中に眠っている仲間の鬼が見えると、そのそばまで調べに行く（眠り1回につき1度）。
		// 移動はTransformへ直接書き、壁との押し戻しはColliderManagerに任せる（経路探索はしない）。
		class EnemyController final : public Engine::Component::Component {
		public:
			enum class State {
				Patrol,		// 巡回路を歩いている。
				Suspicious,	// 気づきかけ。立ち止まって確かめている。
				Chase,		// 発見して追っている。見失っても最後に見た位置までは追う。
				Search,		// 見失った位置の周りを探している。
				Investigate,	// 物音を聞いて、音の地点を調べに行っている。眠った仲間のそばを調べに行く時もこの状態。
				Sleep,		// 麻酔銃で眠っている。動かず、見ず、聞かない。
			};

			// waypointsは巡回する地点（足元の高さ）。先頭の地点から2番目の地点へ向かって歩き始める。
			// 同じGameObjectへEnemyVisionを先に追加しておく。
			explicit EnemyController(std::vector<Engine::Vector3> waypoints) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void Uninit() override;

			State GetState() const noexcept { return m_state; }

			// 直前に「調べる」を終えた時の記録（自己検証・調査用）。着いたのか阻まれたのかと、その時の行き先・位置。
			struct InvestigateReport {
				bool HasValue = false;
				bool Arrived = false;			// false なら阻まれた（一定時間、目標へ近づけなかった）
				Engine::Vector3 Target = Engine::Vector3::Zero;		// 終えた時の行き先（音の地点）
				Engine::Vector3 EndPosition = Engine::Vector3::Zero;	// 終えた時の自分の位置
				int Retargets = 0;				// 調べている間に別の物音で行き先を変えた回数
			};
			const InvestigateReport& GetLastInvestigateReport() const noexcept { return m_lastInvestigateReport; }

			// trueの間は移動も向き直りも状態の変化もしない。捕獲後に全ての鬼を止めるために使う。
			void SetHalted(bool halted) noexcept { m_isHalted = halted; }
			bool IsHalted() const noexcept { return m_isHalted; }

			// 巡回・捜索で歩く速さと、追跡の速さ（units/s）。
			void SetPatrolSpeed(float speed) noexcept;
			float GetPatrolSpeed() const noexcept { return m_patrolSpeed; }
			void SetChaseSpeed(float speed) noexcept;
			float GetChaseSpeed() const noexcept { return m_chaseSpeed; }
			// 向きを変える速さ（ラジアン/秒）と、巡回の各地点で立ち止まる秒数。
			void SetTurnSpeed(float radiansPerSecond) noexcept;
			void SetWaitSeconds(float seconds) noexcept;
			// 主人公が見えている追跡中に、これ以上は近づかない水平距離。
			void SetChaseStopDistance(float distance) noexcept;
			float GetChaseStopDistance() const noexcept { return m_chaseStopDistance; }
			// 捜索で見て回る範囲、各地点で見回す秒数、捜索をあきらめるまでの秒数。
			void SetSearchParameters(float radius, float lookSeconds, float durationSeconds) noexcept;
			// 物音を聞いてから、立ち止まって音の方を向いている秒数。
			void SetHearingReactSeconds(float seconds) noexcept;

			// 麻酔銃が当たった時に呼ぶ。seconds秒眠り、起きるとshooterPositionの方を向いて不審になる。
			// 眠っている間に当たったら、眠りの残りをsecondsへ戻す（眠りの回数は増やさない）。
			void Sleep(float seconds, const Engine::Vector3& shooterPosition) noexcept;
			bool IsSleeping() const noexcept { return m_state == State::Sleep; }
			float GetSleepRemaining() const noexcept { return m_sleepTimer; }
			// これまでに眠った回数。眠っている仲間に気づいたかを、眠り1回ごとに覚えるために使う。
			std::uint32_t GetSleepCount() const noexcept { return m_sleepCount; }
			// 眠りをすぐに解き、見る状態へ戻して巡回を続ける（不審にはしない）。自己検証で条件をそろえる時に使う。
			void ResetSleep() noexcept;
			// 起きた時の視認係数（0～100）。
			void SetWakeVisibility(float level) noexcept;
			// 眠っているのに気づける仲間の鬼。Sceneが所有し、このComponentより長く生存させる。
			void AddAlly(const EnemyController* ally);
			// 足元の位置。Transformがなければ原点。
			Engine::Vector3 GetPosition() const noexcept;
			// 巡回で地点に着いた回数と、壁に阻まれて次の地点へ移った回数。巡回路がステージと合っているかの検査に使う。
			std::uint32_t GetPatrolArrivedCount() const noexcept { return m_patrolArrivedCount; }
			std::uint32_t GetPatrolBlockedCount() const noexcept { return m_patrolBlockedCount; }

			// 向かっている目標と捜索で見て回る地点を、エディタのギズモとして床の上に描く。
			void OnDrawGizmos() override;

			// 巡回路を差し替え、最初の地点に立って次の地点を向いた状態から巡回をやり直す（読み込み時と、最初の配置で巡回路を変えた時）。
			void SetWaypoints(std::vector<Engine::Vector3> waypoints);
			// 巡回路だけを差し替える。今いる位置と状態はそのまま（プレイの途中で止めて、エディタで巡回路を変えた時）。
			void ReplaceRoute(std::vector<Engine::Vector3> waypoints);
			const std::vector<Engine::Vector3>& GetWaypoints() const noexcept { return m_waypoints; }

			// 速さ・待ち時間・捜索の値を鬼の調整値として、巡回路を1体ごとの置き方として出す。
			const char* GetTypeName() const noexcept override { return "EnemyController"; }
			void Reflect(Engine::Editor::PropertyVisitor& visitor) override;

		private:
			enum class MoveResult {
				Moving,		// 目標へ進んでいる途中、または向き直っている。
				Arrived,	// 目標に着いた。
				Blocked,	// しばらく近づけていない。壁に阻まれたとみなす。
			};

			void ResolveComponents() noexcept;
			void UpdateState() noexcept;
			void UpdatePatrol(float deltaTime) noexcept;
			void UpdateChase(float deltaTime) noexcept;
			void UpdateSearch(float deltaTime) noexcept;
			void UpdateInvestigate(float deltaTime) noexcept;
			// 届いている物音があれば、その発生位置を返す。
			bool HearNoise(Engine::Vector3& outPosition) const;
			// まだ気づいていない眠った仲間が見えたら、そのそばの調べに行く位置を返す。
			bool NoticeSleepingAlly(Engine::Vector3& outPosition);
			void WakeUp() noexcept;

			void EnterPatrol(bool fromNearestWaypoint) noexcept;
			void EnterChase() noexcept;
			void EnterSearch() noexcept;
			void EnterInvestigate(const Engine::Vector3& noisePosition) noexcept;
			void StartLook() noexcept;

			// targetへ水平に進む。requireFacingなら向き直ってから歩き出す。
			// checkProgressなら、しばらく近づけないときBlockedを返す。
			MoveResult MoveTowards(
				const Engine::Vector3& target,
				float speed,
				float arriveDistance,
				bool requireFacing,
				bool checkProgress,
				float deltaTime) noexcept;
			void ResetProgress() noexcept;
			// 水平方向directionへ、1フレームの上限内で向きを変える。向き終わっていればtrue。
			bool TurnTowards(const Engine::Vector3& direction, float deltaTime) noexcept;
			void FaceDirectionImmediately(const Engine::Vector3& direction) noexcept;
			float GetYaw() const noexcept;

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
			float m_waitSeconds = 1.0f;
			float m_chaseStopDistance = 35.0f;
			float m_searchRadius = 150.0f;
			float m_searchLookSeconds = 1.0f;
			float m_searchDuration = 10.0f;
			float m_hearingReactSeconds = 0.5f;
			float m_wakeVisibility = 50.0f;

			// 眠りの状態。起きた時に向く位置と、眠った回数。
			float m_sleepTimer = 0.0f;
			std::uint32_t m_sleepCount = 0;
			Engine::Vector3 m_wakeLookPosition = Engine::Vector3::Zero;
			// 仲間の鬼（非所有）と、それぞれの何回目の眠りに気づいたか（m_alliesと同じ並び）。
			std::vector<const EnemyController*> m_allies;
			std::vector<std::uint32_t> m_noticedSleepCounts;

			// 物音を調べる状態。音の地点と、聞いてから立ち止まっている時間。
			Engine::Vector3 m_investigateTarget = Engine::Vector3::Zero;
			float m_reactTimer = 0.0f;
			int m_investigateRetargets = 0;
			InvestigateReport m_lastInvestigateReport;

			// 捜索の状態。見て回る地点は捜索を始めた時に、壁の手前までの範囲で決める。
			std::vector<Engine::Vector3> m_searchPoints;
			std::size_t m_searchIndex = 0;
			float m_searchTimer = 0.0f;
			float m_lookTimer = 0.0f;
			float m_lookBaseYaw = 0.0f;
			bool m_isLooking = false;

			// 壁に阻まれたかの判定。目標までの最短距離が縮まらない時間を数える。
			float m_bestDistance = 0.0f;
			float m_stuckTimer = 0.0f;
			bool m_hasBestDistance = false;
			Engine::Vector3 m_moveTarget = Engine::Vector3::Zero;	// ギズモの表示用。

			State m_state = State::Patrol;
			bool m_isHalted = false;
		};
	} // namespace Component
} // namespace Game
