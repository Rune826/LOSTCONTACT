#pragma once

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class PlayerHealth;

		// 結果の画面の確認用（`--resultpreview=down|clear`。Debugビルドだけ置く）。
		// ゲームのSceneが始まって少し後に、決着を起こす（down：体力を0にして倒れさせる／clear：主人公を目標地点へ動かす）。
		// 倒れた時の見出し・メニューの出方と、クリア画面への切り替えを、歩いて行かずに目で確かめるための物。
		// 起こすのは起動してから1回だけ（RETRYでSceneを作り直した後は、普通に遊べる）。
		class ResultPreview final : public Engine::Component::Component {
		public:
			enum class Mode {
				Down,	// 倒れる
				Clear,	// 目標地点に触れる
			};

			// 起動引数に --resultpreview= があり、まだ決着を起こしていないか。値が down・clear 以外なら false。
			static bool IsRequested() noexcept;
			// 起動引数で頼まれた起こし方。IsRequested() が true の時だけ使う。
			static Mode GetRequestedMode() noexcept;

			// health・playerは主人公の物（所有しない）。goalPositionは目標地点の中心（clearの時に、主人公をこの真上へ置く）。
			ResultPreview(Mode mode, PlayerHealth* health, Engine::Component::Transform* player,
				const Engine::Vector3& goalPosition) noexcept;

			void Update(float deltaTime) override;

		private:
			Mode m_mode;
			PlayerHealth* m_health;
			Engine::Component::Transform* m_player;
			Engine::Vector3 m_goalPosition;
			float m_elapsedSeconds = 0.0f;
			bool m_isTriggered = false;
		};
	} // namespace Component
} // namespace Game
