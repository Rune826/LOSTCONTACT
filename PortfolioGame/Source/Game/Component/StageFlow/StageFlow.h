#pragma once

#include <vector>

#include "../../../Engine/Component/Component.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class EnemyController;
		class PlayerController;
		class PlayerHiding;

		// ステージの勝敗を一度だけ確定する。追跡中の鬼が主人公へ捕獲距離まで近づいたら「捕まった」にし、
		// 主人公の操作とすべての鬼を止める。押し戻し後の位置で判定するためLateUpdateで動く。
		// 主人公と鬼は別GameObjectの非所有参照。Sceneはこのコンポーネントを主人公・鬼より先に破棄する。
		class StageFlow final : public Engine::Component::Component {
		public:
			enum class Result {
				Playing,	// まだ決着していない。
				Caught,		// 鬼に捕まった（ゲームオーバー）。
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
			// 捕獲を判定し、捕まった時に止める鬼を登録する。
			void AddEnemy(EnemyController* enemy);
			// 追跡中の鬼と主人公の水平距離がこれ以下なら捕まる。
			void SetCaptureDistance(float distance) noexcept;
			float GetCaptureDistance() const noexcept { return m_captureDistance; }

			Result GetResult() const noexcept { return m_result; }
			bool IsFinished() const noexcept { return m_result != Result::Playing; }

		private:
			bool IsCaughtBy(const EnemyController& enemy) const noexcept;
			void FinishAsCaught() noexcept;

			Engine::Component::Transform* m_player = nullptr;	// 主人公のTransform。所有権は持たない。
			PlayerController* m_playerController = nullptr;		// 主人公の操作。所有権は持たない。
			PlayerHiding* m_playerHiding = nullptr;				// 主人公の隠れ場所の出入り。所有権は持たない。
			std::vector<EnemyController*> m_enemies;			// 鬼。所有権は持たない。
			float m_captureDistance = 40.0f;
			Result m_result = Result::Playing;
		};
	} // namespace Component
} // namespace Game
