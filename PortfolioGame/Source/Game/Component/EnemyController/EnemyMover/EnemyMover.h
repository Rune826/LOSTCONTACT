//! @file EnemyMover.h
//! @brief Enemyの体を動かす部品EnemyMover（経路・歩き方・向き替え・仲間との間隔）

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

		//! Enemyの体を動かす部品（EnemyControllerが持つ。Componentではない）。
		//! @detail どこへ・どの速さで向かうか、どの向きを向くかを受けて、経路を引き（NavigationManager）、
		//! 経路の少し先の点へ向かってTransformへ直接書いて進む。向きを変える時は加速・減速し、
		//! 頭は体より先に行き先の方を向く（頭の向ける先は、持ち主の値へ書く）。近くの仲間から離れ、体が触れる手前で止まる。
		//!
		//! 「何をするか」（状態・行き先の決め方）は持ち主が決め、ここは「決めた所へ体を運ぶ」だけを受け持つ。
		class EnemyMover {
		public:
			//! MoveTowardsの結果。
			enum class MoveResult {
				Moving,		//!< 目標へ進んでいる途中、または向き直っている。
				Arrived,	//!< 目標に着いた。
				Blocked,	//!< 経路が無い（行けない所）か、しばらく経路の残りが縮んでいない。阻まれたとみなす。
			};

			//! 歩かずに、その場で体（Transform）の向きを変えている様子。
			//! @detail 角度はラジアンで、+Xの側へ回ると正（頭の向きと同じ）。
			//! 見た目（CharacterFigure）が、足を踏み替えて回るモーションの再生位置を、体が回った角度に合わせるのに使う。
			struct InPlaceTurn {
				//! その場で回っている途中か（回り終えたフレームまで）。歩き出した・止まった・回らなかったフレームはfalse。
				bool IsTurning = false;
				//! この向き替えで合計どれだけ回るか（回った角度 ＋ 行き先までの残り）。符号が回る向き。
				float TotalAngle = 0.0f;
				float TurnedAngle = 0.0f;	//!< 回り始めてから、ここまでに回った角度（TotalAngleと同じ符号）
			};

			//! 調整値（Enemyの種類ごとの値。保存のキーと検証は持ち主のReflect・Setterが受け持つ）。
			struct Tuning {
				float TurnSpeed = DirectX::XMConvertToRadians(270.0f);	//!< 向きを変える速さの上限（ラジアン/秒）
				//! 止まった所から上限の速さまで加速する秒数（止まる手前の減速も同じ）。0なら等速。
				float TurnSmoothSeconds = 0.25f;
				float PathLookAhead = 30.0f;		//!< 経路を先へたどって向かう点までの距離（角を丸く回る）
				float MoveAcceleration = 240.0f;	//!< 速さを変える加速度の上限（units/s²。0なら一瞬で変わる）
				float ArriveSlowDistance = 40.0f;	//!< 行き先の手前で減速を始める距離（0なら減速しない）
				float SeparationRadius = 40.0f;		//!< 仲間から離れる半径
				float SeparationStrength = 60.0f;	//!< 仲間から離れる速さの上限（units/s。0なら離れない）
			};

			//  動かす体と、持ち主の値を受け取る。
			//! @param [in] transform         持ち主の体。持ち主のGameObjectが所有する
			//! @param [in] allies            仲間の並び（持ち主が持つ。間隔を空ける相手）
			//! @param [in] headTarget        頭を向ける先（持ち主の値。向きを変える時に書く）
			//! @param [in] headSmoothSeconds 頭を寄せる秒数（持ち主の値。向きを変える時に書く）
			void Bind(
				Engine::Component::Transform* transform,
				const std::vector<EnemyController*>* allies,
				float* headTarget,
				float* headSmoothSeconds) noexcept;

			//  Updateの始めに呼び、このフレームに回した角度・動いたかを数え直す。
			void BeginFrame() noexcept;
			//  Updateの終わりに呼び、止まっていたフレームの速さを0に戻して、その場の向き替えの様子を進める。
			void EndFrame() noexcept;
			//  回る速さ・歩く速さ・その場の向き替えを止める。
			void Stop() noexcept;
			//! 歩く速さだけを0にする（巡回路を差し替えて、止まった所から歩き出す時）。
			void StopWalking() noexcept { m_moveSpeed = 0.0f; }

			//  targetへ、経路を引いてその上を水平に進む。
			//! @param [in] target             行き先
			//! @param [in] speed              進む速さの上限
			//! @param [in] arriveDistance     targetまでの水平距離がこれ以内なら着いた
			//! @param [in] requireFacing      trueなら、向き直ってから歩き出す（歩いている途中の曲がり角では、大きく曲がる時だけ止まって向き直る）
			//! @param [in] checkProgress      trueなら、しばらく経路の残りが縮まない時もBlockedを返す
			//! @param [in] repathPeriodically trueなら、行き先が動かなくても一定の間隔で経路を引き直す
			//! @param [in] deltaTime          前のフレームからの秒数
			//! @return 進んでいる途中・着いた・阻まれた
			MoveResult MoveTowards(
				const Engine::Vector3& target,
				float speed,
				float arriveDistance,
				bool requireFacing,
				bool checkProgress,
				bool repathPeriodically,
				float deltaTime);
			//  水平方向directionへ、加速・減速しながら向きを変える（行き過ぎない）。
			//! @param [in] direction 向く方向（Yは無視する）
			//! @param [in] deltaTime 前のフレームからの秒数
			//! @retval true  歩き出してよい所まで向いている（directionがほぼ0の時も）
			//! @retval false まだ向き直っている途中
			bool TurnTowards(const Engine::Vector3& direction, float deltaTime) noexcept;
			//  すぐその向きにする（回る速さ・その場の向き替えも止める）。
			//! @param [in] direction 向く方向（Yは無視する）。ほぼ0なら何もしない
			void FaceImmediately(const Engine::Vector3& direction) noexcept;
			//  阻まれたかの判定（経路の残りの最短）を数え直す。
			void ResetProgress() noexcept;
			//  今の経路を捨てる（次のMoveTowardsで引き直す）。
			void ClearPath() noexcept;

			//! 向かっている目標を設定する（ギズモの表示用）。
			//! @detail 歩かずに向くだけの時も、持ち主が書く。
			//! @param [in] target 向かっている目標
			void SetMoveTarget(const Engine::Vector3& target) noexcept { m_moveTarget = target; }
			//! 向かっている目標を返す（ギズモの表示用）。
			//! @return 向かっている目標
			const Engine::Vector3& GetMoveTarget() const noexcept { return m_moveTarget; }

			//  体の向き（ヨー）を返す。
			//! @return ヨー（ラジアン。+Zを0、+Xの側へ正）。Transformが無ければ0
			float GetYaw() const noexcept;
			//! 今の歩く速さを返す。
			//! @return 今の歩く速さ（加減速の途中の値。止まっていれば0）
			float GetMoveSpeed() const noexcept { return m_moveSpeed; }
			//! その場の向き替えの様子を返す。
			//! @return その場の向き替えの様子
			const InPlaceTurn& GetInPlaceTurn() const noexcept { return m_inPlaceTurn; }
			//! 今の経路の残りを返す。
			//! @return 曲がる角と行き先の並び（最後の点は、たどる時に今の行き先へ置き換える）
			const std::vector<Engine::Vector3>& GetPath() const noexcept { return m_path; }
			//! 経路の、次に向かう点の番号を返す。
			//! @return 次に向かう点の番号
			std::size_t GetPathIndex() const noexcept { return m_pathIndex; }
			//! これまでに経路を引いた回数を返す（自己検証用）。
			//! @return 経路を引いた回数
			std::uint32_t GetPathPlanCount() const noexcept { return m_pathPlanCount; }

			//! 調整値を返す（書き換えられる）。
			//! @return 調整値
			Tuning& GetTuning() noexcept { return m_tuning; }
			//! 調整値を返す。
			//! @return 調整値
			const Tuning& GetTuning() const noexcept { return m_tuning; }

			//  今の経路・このフレームに向かった点・仲間から離れる半径・向かっている目標を、ギズモとして床の上に描く。
			void DrawGizmos() const;

		private:
			//  targetまでの経路を引く。
			//! @param [in] target 行き先
			//! @retval true  引けた（メッシュが無い時は、まっすぐ向かう1本の経路にして引けた扱い）
			//! @retval false 引けなかった
			bool PlanPath(const Engine::Vector3& target);
			//  経路の曲がり角を、曲がる外側へ少しずらす。
			//! @param [in] start 経路の始点
			void WidenPathCorners(const Engine::Vector3& start);
			//  向かう点（経路を先を見る距離だけたどった点）を返す。
			//! @param [in]  position    今の位置
			//! @param [in]  target      今の行き先（経路の最後の点の代わり）
			//! @param [out] outIsCorner 次の曲がり角そのものを返した時にtrue
			//! @return 向かう点
			Engine::Vector3 ComputeSteeringPoint(const Engine::Vector3& position, const Engine::Vector3& target, bool& outIsCorner) const;
			//  positionからnextへの一歩のうち、体が触れる距離より近くなる仲間へ近づく向きの成分を消した、次の位置を返す。
			//! @param [in] position 今の位置
			//! @param [in] next     進もうとしている位置
			//! @return 仲間へ近づく向きの成分を消した、次の位置（高さはnextのまま）
			Engine::Vector3 KeepAllyGap(const Engine::Vector3& position, const Engine::Vector3& next) const noexcept;
			//  近くの仲間から離れる向きの速さを返す。
			//! @param [in] position 今の位置
			//! @return 離れる向きの速さ（units/s）。離れない時は0
			Engine::Vector3 ComputeSeparation(const Engine::Vector3& position) const noexcept;
			//  positionから、今の経路の残りをたどった長さを返す。
			//! @param [in] position 今の位置
			//! @param [in] target   今の行き先（経路の最後の点の代わり）
			//! @return 水平の長さ。経路が無ければ、targetまでの水平距離
			float GetRemainingPathLength(const Engine::Vector3& position, const Engine::Vector3& target) const noexcept;
			//  このフレームに、歩かずに体を回したかから、その場の向き替えの様子を進める。
			void UpdateInPlaceTurn() noexcept;

			Engine::Component::Transform* m_transform = nullptr;		//!< 持ち主の体。持ち主のGameObjectが所有する。
			const std::vector<EnemyController*>* m_allies = nullptr;	//!< 持ち主が持つ仲間の並び。
			float* m_headTarget = nullptr;								//!< 持ち主の、頭を向ける先。
			float* m_headSmoothSeconds = nullptr;						//!< 持ち主の、頭を寄せる秒数。
			Tuning m_tuning;											//!< 調整値

			//! 体が回っている速さ（ラジアン/秒。+Xの側へ回ると正）。
			float m_turnVelocity = 0.0f;
			//! このフレームに向きを変えたか（変えなかったフレームは止まっているので、回る速さを0に戻す）。
			bool m_hasTurnedThisFrame = false;
			float m_turnStepThisFrame = 0.0f;		//!< このフレームに体を回した角度（TurnTowardsが書く）
			float m_turnRemainingThisFrame = 0.0f;	//!< このフレームに回した後の、行き先までの残り（TurnTowardsが書く）
			bool m_hasMovedThisFrame = false;		//!< このフレームに位置を動かしたか（MoveTowardsが書く）
			InPlaceTurn m_inPlaceTurn;				//!< その場の向き替えの様子

			//--------------------------------------------------------------
			//! @name 阻まれたかの判定
			//! @detail 経路の残りの長さの最短が縮まらない時間を数える。
			//--------------------------------------------------------------
			//!@{

			float m_bestDistance = 0.0f;	//!< これまでの経路の残りの長さの最短
			float m_stuckTimer = 0.0f;		//!< 最短が縮まらない秒数
			bool m_hasBestDistance = false;	//!< m_bestDistanceが使えるか

			//!@}

			//! 経路（曲がる角と行き先の並び。最後の点は、たどる時に今の行き先へ置き換える）。
			std::vector<Engine::Vector3> m_path;
			std::size_t m_pathIndex = 0;							//!< 経路の、次に向かう点の番号
			Engine::Vector3 m_pathGoal = Engine::Vector3::Zero;	//!< 経路を引いた時の行き先
			//! 経路を引いた時の自分の位置（1つ目の曲がり角へ入る向きを知るのに使う）。
			Engine::Vector3 m_pathStart = Engine::Vector3::Zero;
			//! 今の行き先へ経路を引いたか（引けなかった時もtrue。行き先が動くまで引き直さない）。
			bool m_hasPathPlan = false;
			bool m_isPathFound = false;		//!< 引けたか
			bool m_isWalkingPath = false;	//!< 今の経路の上を歩き出したか（歩き出す前だけ、向き直るのを待つ）
			float m_repathTimer = 0.0f;		//!< 一定の間隔で引き直す時の、次に経路を引き直すまでの秒数
			Engine::Vector3 m_steerPoint = Engine::Vector3::Zero;	//!< このフレームに向かった点（ギズモの表示用）
			float m_moveSpeed = 0.0f;								//!< 今の歩く速さ（加減速の途中の値）
			std::uint32_t m_pathPlanCount = 0;						//!< これまでに経路を引いた回数
			Engine::Vector3 m_moveTarget = Engine::Vector3::Zero;	//!< 向かっている目標（ギズモの表示用）
		};
	} // namespace Component
} // namespace Game
