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

		// ステージの勝敗を一度だけ確定する。主人公の体が目標地点に触れたら「クリア」、
		// 戦闘態勢の鬼が主人公へ捕獲距離まで近づいたら「捕まった」にし、主人公の操作とすべての鬼を止める。
		// 同じフレームに両方が起きたらクリアを優先する。押し戻し後の位置で判定するためLateUpdateで動く。
		// 主人公と鬼は別GameObjectの非所有参照。Sceneはこのコンポーネントを主人公・鬼より先に破棄する。
		class StageFlow final : public Engine::Component::Component {
		public:
			enum class Result {
				Playing,	// まだ決着していない。
				Caught,		// 鬼に捕まった（ゲームオーバー）。
				Down,		// 体力が尽きて倒れた（ゲームオーバー）。
				Cleared,	// 目標地点に着いた（クリア）。
			};

			// playerは主人公の足元のTransform、playerControllerは捕まった時に止める操作。
			StageFlow(
				Engine::Component::Transform* player,
				PlayerController* playerController) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 主人公が隠れているかを読むPlayerHiding。見られずに隠れている間は捕まえない。捕まったら出入りを止める。
			void SetPlayerHiding(PlayerHiding* hiding) noexcept { m_playerHiding = hiding; }
			// 主人公の体力。尽きたら「倒れた」で決着させ、倒れた事を体力へ伝える（以後は減りも戻りもしない）。
			// クリアした後は、体力を最大へ戻して無敵にする（結果の画面に赤みを残さない）。
			void SetPlayerHealth(PlayerHealth* health) noexcept { m_playerHealth = health; }
			// 捕獲を判定し、捕まった時に止める鬼を登録する。
			void AddEnemy(EnemyController* enemy);
			// 目標地点。centerを中心に一辺halfSize×2の正方形（水平）で、主人公の体（半径playerRadius）が触れたらクリア。
			void SetGoal(const Engine::Vector3& center, float halfSize, float playerRadius) noexcept;
			bool HasGoal() const noexcept { return m_hasGoal; }
			// 戦闘態勢の鬼と主人公の水平距離がこれ以下なら捕まる。
			void SetCaptureDistance(float distance) noexcept;
			float GetCaptureDistance() const noexcept { return m_captureDistance; }

			Result GetResult() const noexcept { return m_result; }
			bool IsFinished() const noexcept { return m_result != Result::Playing; }

			// 決着を取り消して遊べる状態へ戻す（主人公の操作と隠れ場所の出入りを戻す。鬼の停止は戻さない）。
			// 1回の自己検証の中で、クリアと捕獲の両方を確かめるために使う。
			void ResetResult() noexcept;

			// 捕まる距離を、ステージ進行の調整値として出す。
			const char* GetTypeName() const noexcept override { return "StageFlow"; }
			void Reflect(Engine::Editor::PropertyVisitor& visitor) override;

		private:
			// 鬼の視界を止める・戻す（決着の後ろでゲージが動かないように）。
			static void SetVisionPaused(EnemyController& enemy, bool paused) noexcept;
			bool IsCaughtBy(const EnemyController& enemy) const noexcept;
			bool IsTouchingGoal() const noexcept;
			// 結果を確定し、主人公の操作・隠れ場所の出入り・すべての鬼を止める。
			void Finish(Result result) noexcept;

			Engine::Component::Transform* m_player = nullptr;	// 主人公のTransform。所有権は持たない。
			PlayerController* m_playerController = nullptr;		// 主人公の操作。所有権は持たない。
			PlayerHiding* m_playerHiding = nullptr;				// 主人公の隠れ場所の出入り。所有権は持たない。
			PlayerHealth* m_playerHealth = nullptr;				// 主人公の体力。所有権は持たない。
			std::vector<EnemyController*> m_enemies;			// 鬼。所有権は持たない。
			float m_captureDistance = 40.0f;
			Engine::Vector3 m_goalCenter = Engine::Vector3::Zero;
			float m_goalHalfSize = 0.0f;
			float m_playerRadius = 0.0f;
			bool m_hasGoal = false;
			Result m_result = Result::Playing;
		};
	} // namespace Component
} // namespace Game
