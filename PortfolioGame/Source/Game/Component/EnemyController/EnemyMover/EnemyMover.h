#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "../../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class EnemyController;

		// 警備兵の体を動かす部品（EnemyControllerが持つ。Componentではない）。どこへ・どの速さで向かうか、どの向きを向くかを受けて、
		// 経路を引き（NavigationManager）、経路の少し先の点へ向かってTransformへ直接書いて進む。向きを変える時は加速・減速し、
		// 頭は体より先に行き先の方を向く（頭の向ける先は、持ち主の値へ書く）。近くの仲間から離れ、体が触れる手前で止まる。
		// 「何をするか」（状態・行き先の決め方）は持ち主が決め、ここは「決めた所へ体を運ぶ」だけを受け持つ。
		class EnemyMover {
		public:
			enum class MoveResult {
				Moving,		// 目標へ進んでいる途中、または向き直っている。
				Arrived,	// 目標に着いた。
				Blocked,	// 経路が無い（行けない所）か、しばらく経路の残りが縮んでいない。阻まれたとみなす。
			};

			// 歩かずに、その場で体（Transform）の向きを変えている様子。角度はラジアンで、+Xの側へ回ると正（頭の向きと同じ）。
			// 見た目（CharacterFigure）が、足を踏み替えて回るモーションの再生位置を、体が回った角度に合わせるのに使う。
			struct InPlaceTurn {
				bool IsTurning = false;		// その場で回っている途中か（回り終えたフレームまで）。歩き出した・止まった・回らなかったフレームはfalse
				float TotalAngle = 0.0f;	// この向き替えで合計どれだけ回るか（回った角度 ＋ 行き先までの残り）。符号が回る向き
				float TurnedAngle = 0.0f;	// 回り始めてから、ここまでに回った角度（TotalAngleと同じ符号）
			};

			// 調整値（警備兵の種類ごとの値。保存のキーと検証は持ち主のReflect・Setterが受け持つ）。
			struct Tuning {
				float TurnSpeed = DirectX::XMConvertToRadians(270.0f);	// 向きを変える速さの上限（ラジアン/秒）
				float TurnSmoothSeconds = 0.25f;	// 止まった所から上限の速さまで加速する秒数（止まる手前の減速も同じ）。0なら等速
				float PathLookAhead = 30.0f;		// 経路を先へたどって向かう点までの距離（角を丸く回る）
				float MoveAcceleration = 240.0f;	// 速さを変える加速度の上限（units/s²。0なら一瞬で変わる）
				float ArriveSlowDistance = 40.0f;	// 行き先の手前で減速を始める距離（0なら減速しない）
				float SeparationRadius = 40.0f;		// 仲間から離れる半径
				float SeparationStrength = 60.0f;	// 仲間から離れる速さの上限（units/s。0なら離れない）
			};

			// transformは持ち主の体。alliesは仲間の並び（持ち主が持つ。間隔を空ける相手）。
			// headTarget・headSmoothSecondsは、頭を向ける先と寄せる秒数（持ち主の値。向きを変える時に書く）。
			void Bind(
				Engine::Component::Transform* transform,
				const std::vector<EnemyController*>* allies,
				float* headTarget,
				float* headSmoothSeconds) noexcept;

			// Updateの始めに呼ぶ（このフレームに回した角度・動いたかを数え直す）。
			void BeginFrame() noexcept;
			// Updateの終わりに呼ぶ。向きを変えなかった・歩かなかったフレームは、回る速さ・歩く速さを0に戻し
			// （次に動き出す時は止まった所から加速する）、その場の向き替えの様子を進める。
			void EndFrame() noexcept;
			// 回る速さ・歩く速さ・その場の向き替えを止める（止めた時・眠った時・状態をやり直した時）。
			void Stop() noexcept;
			// 歩く速さだけを0にする（巡回路を差し替えて、止まった所から歩き出す時）。
			void StopWalking() noexcept { m_moveSpeed = 0.0f; }

			// targetへ、経路を引いてその上を水平に進む。targetまでの水平距離がarriveDistance以内なら着いた。
			// requireFacingなら、向き直ってから歩き出す（歩いている途中の曲がり角では、大きく曲がる時だけ止まって向き直る）。
			// 経路が引けなければ、その場でBlockedを返す。checkProgressなら、しばらく経路の残りが縮まない時もBlockedを返す。
			// 経路は、行き先が大きく動いた時に引き直す。repathPeriodicallyなら、行き先が動かなくても一定の間隔で引き直す
			// （逃げる相手が角を曲がっても、回り込む経路へ乗り換える）。着いた・阻まれた時は捨てる。
			MoveResult MoveTowards(
				const Engine::Vector3& target,
				float speed,
				float arriveDistance,
				bool requireFacing,
				bool checkProgress,
				bool repathPeriodically,
				float deltaTime);
			// 水平方向directionへ、加速・減速しながら向きを変える（行き過ぎない）。頭は先に行き先の方を向く。
			// 歩き出してよい所まで向いていればtrue。
			bool TurnTowards(const Engine::Vector3& direction, float deltaTime) noexcept;
			// すぐその向きにする（回る速さ・その場の向き替えも止める）。
			void FaceImmediately(const Engine::Vector3& direction) noexcept;
			// 阻まれたかの判定（経路の残りの最短）を数え直す。
			void ResetProgress() noexcept;
			// 今の経路を捨てる（次のMoveTowardsで引き直す）。状態が変わった時・行き先へ向かい終えた時に呼ぶ。
			void ClearPath() noexcept;

			// 向かっている目標（ギズモの表示用）。歩かずに向くだけの時も、持ち主が書く。
			void SetMoveTarget(const Engine::Vector3& target) noexcept { m_moveTarget = target; }
			const Engine::Vector3& GetMoveTarget() const noexcept { return m_moveTarget; }

			// 体の向き（ヨー。+Zを0、+Xの側へ正）。
			float GetYaw() const noexcept;
			// 今の歩く速さ（加減速の途中の値。止まっていれば0）。
			float GetMoveSpeed() const noexcept { return m_moveSpeed; }
			const InPlaceTurn& GetInPlaceTurn() const noexcept { return m_inPlaceTurn; }
			// 今の経路の残り（曲がる角と行き先）と、次に向かう点の番号。これまでに経路を引いた回数（自己検証用）。
			const std::vector<Engine::Vector3>& GetPath() const noexcept { return m_path; }
			std::size_t GetPathIndex() const noexcept { return m_pathIndex; }
			std::uint32_t GetPathPlanCount() const noexcept { return m_pathPlanCount; }

			Tuning& GetTuning() noexcept { return m_tuning; }
			const Tuning& GetTuning() const noexcept { return m_tuning; }

			// 今の経路（橙）・このフレームに向かった点・仲間から離れる半径・向かっている目標（白）を、ギズモとして床の上に描く。
			void DrawGizmos() const;

		private:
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
			// このフレームに、歩かずに体を回したかから、その場の向き替えの様子（m_inPlaceTurn）を進める。EndFrameが呼ぶ。
			void UpdateInPlaceTurn() noexcept;

			Engine::Component::Transform* m_transform = nullptr;		// 持ち主のGameObjectが所有する。
			const std::vector<EnemyController*>* m_allies = nullptr;	// 持ち主が持つ仲間の並び。
			float* m_headTarget = nullptr;								// 持ち主の、頭を向ける先。
			float* m_headSmoothSeconds = nullptr;						// 持ち主の、頭を寄せる秒数。
			Tuning m_tuning;

			// 体が回っている速さ（ラジアン/秒。+Xの側へ回ると正）と、このフレームに向きを変えたか（変えなかったフレームは止まっているので0に戻す）。
			float m_turnVelocity = 0.0f;
			bool m_hasTurnedThisFrame = false;
			// このフレームに体を回した角度と、行き先までの残り（TurnTowardsが書く）。このフレームに位置を動かしたか（MoveTowardsが書く）。
			float m_turnStepThisFrame = 0.0f;
			float m_turnRemainingThisFrame = 0.0f;
			bool m_hasMovedThisFrame = false;
			InPlaceTurn m_inPlaceTurn;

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
			float m_repathTimer = 0.0f;		// 一定の間隔で引き直す時の、次に経路を引き直すまでの秒数
			Engine::Vector3 m_steerPoint = Engine::Vector3::Zero;	// このフレームに向かった点（ギズモの表示用）
			float m_moveSpeed = 0.0f;
			std::uint32_t m_pathPlanCount = 0;
			Engine::Vector3 m_moveTarget = Engine::Vector3::Zero;	// ギズモの表示用。
		};
	} // namespace Component
} // namespace Game
