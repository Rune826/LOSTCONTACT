//! @file StageFlow.h
//! @brief ステージの勝敗（クリア・倒れた）を一度だけ確定するStageFlowコンポーネント

#pragma once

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
		class EnemyController;
		class PlayerController;
		class PlayerHealth;
		class PlayerHiding;

		//! ステージの勝敗を一度だけ確定する。
		//! @detail Playerの体が目標地点に触れたら「クリア」、Playerの体力が尽きたら「倒れた」にし、
		//! Playerの操作とすべてのEnemyを止める（Enemyに触れられただけでは決着しない）。
		//! 同じフレームに両方が起きたらクリアを優先する。押し戻し後の位置で判定するためLateUpdateで動く。
		//!
		//! PlayerとEnemyは別GameObjectの非所有参照。SceneはこのコンポーネントをPlayer・Enemyより先に破棄する。
		class StageFlow final : public Engine::Component::Component {
		public:
			//! ステージの決着。
			enum class Result {
				Playing,	//!< まだ決着していない。
				Down,		//!< 体力が尽きて倒れた（ゲームオーバー）。
				Cleared,	//!< 目標地点に着いた（クリア）。
			};

			//  Playerの足元のTransformと、決着した時に止める操作を受け取って作る。
			//! @param [in] player           Playerの足元のTransform。無いと、Initでこのコンポーネントを止める
			//! @param [in] playerController 決着した時に止める操作。無いと、Initでこのコンポーネントを止める
			StageFlow(
				Engine::Component::Transform* player,
				PlayerController* playerController) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			//! Playerが隠れているかを読むPlayerHidingを設定する。
			//! @detail 隠れている間は目標地点に触れられない。決着したら出入りを止める。
			//! @param [in] hiding PlayerのPlayerHiding。所有権は持たない
			void SetPlayerHiding(PlayerHiding* hiding) noexcept { m_playerHiding = hiding; }
			//! Playerの体力を設定する。
			//! @detail 尽きたら「倒れた」で決着させ、倒れた事を体力へ伝える（以後は減りも戻りもしない）。
			//! クリアした後は、体力を最大へ戻して無敵にする（結果の画面に赤みを残さない）。
			//! @param [in] health PlayerのPlayerHealth。所有権は持たない
			void SetPlayerHealth(PlayerHealth* health) noexcept { m_playerHealth = health; }
			//  決着した時に止めるEnemyを登録する。
			//! @param [in] enemy 止めるEnemy。nullptrなら何もしない。所有権は持たない
			void AddEnemy(EnemyController* enemy);
			//  目標地点を設定する。
			//! @param [in] center       目標地点の中心。ここを中心に一辺halfSize×2の正方形（水平）
			//! @param [in] halfSize     正方形の一辺の半分。0以下か有限でなければ何もしない
			//! @param [in] playerRadius Playerの体の半径。この体が正方形に触れたらクリア。負か有限でなければ何もしない
			void SetGoal(const Engine::Vector3& center, float halfSize, float playerRadius) noexcept;
			//! 目標地点が設定されているかを返す。
			//! @retval true  設定されている
			//! @retval false 設定されていない（クリアにならない）
			bool HasGoal() const noexcept { return m_hasGoal; }

			//! 今の決着を返す。
			//! @return 今の決着。まだならPlaying
			Result GetResult() const noexcept { return m_result; }
			//! 決着したかを返す。
			//! @retval true  クリアか倒れたで決着した
			//! @retval false まだ決着していない
			bool IsFinished() const noexcept { return m_result != Result::Playing; }

			//  決着を取り消して遊べる状態へ戻す。
			void ResetResult() noexcept;

			//! 型名「StageFlow」を返す。
			//! @return "StageFlow"
			const char* GetTypeName() const noexcept override { return "StageFlow"; }

		private:
			//  Enemyの視界を止める・戻す。
			//! @param [in,out] enemy  視界を止める・戻すEnemy（同じGameObjectのEnemyVisionを探す）
			//! @param [in]     paused trueで止め、falseで戻す
			static void SetVisionPaused(EnemyController& enemy, bool paused) noexcept;
			//  Playerの体が目標地点に触れているかを返す。
			//! @retval true  触れている
			//! @retval false 触れていない・目標地点が無い・隠れている
			bool IsTouchingGoal() const noexcept;
			//  結果を確定し、Playerの操作・隠れ場所の出入り・すべてのEnemyを止める。
			//! @param [in] result 確定する結果（DownかCleared）
			void Finish(Result result) noexcept;

			Engine::Component::Transform* m_player = nullptr;	//!< PlayerのTransform。所有権は持たない。
			PlayerController* m_playerController = nullptr;		//!< Playerの操作。所有権は持たない。
			PlayerHiding* m_playerHiding = nullptr;				//!< Playerの隠れ場所の出入り。所有権は持たない。
			PlayerHealth* m_playerHealth = nullptr;				//!< Playerの体力。所有権は持たない。
			std::vector<EnemyController*> m_enemies;			//!< Enemy。所有権は持たない。
			Engine::Vector3 m_goalCenter = Engine::Vector3::Zero;	//!< 目標地点の中心
			float m_goalHalfSize = 0.0f;						//!< 目標地点の正方形の一辺の半分
			float m_playerRadius = 0.0f;						//!< Playerの体の半径
			bool m_hasGoal = false;								//!< 目標地点が設定されているか
			Result m_result = Result::Playing;					//!< 今の決着
		};
	} // namespace Component
} // namespace Game
