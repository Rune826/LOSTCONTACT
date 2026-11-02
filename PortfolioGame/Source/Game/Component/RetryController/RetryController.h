#pragma once

#include "../../../Engine/Component/Component.h"

namespace Game {
	namespace Component {
		class StageFlow;
		class StageResultOverlay;

		// ステージの決着後、リトライの案内が出てからRキーを押されたらGameSceneを作り直す。
		// 案内が出た時にRを押し続けていた場合は、一度離すまで受け付けない。
		// 同じGameObjectへStageFlowとStageResultOverlayを先に追加しておく。
		class RetryController final : public Engine::Component::Component {
		public:
			RetryController() noexcept = default;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

		private:
			bool CanRetry() const noexcept;

			StageFlow* m_stageFlow = nullptr;				// 同じGameObjectが所有する。
			StageResultOverlay* m_resultOverlay = nullptr;	// 同じGameObjectが所有する。
			bool m_isInputArmed = false;	// 案内が出た後にRが離れていることを確認済みか。
			bool m_retryRequested = false;	// Sceneの作り直しを予約済みか。二重に予約しない。
		};
	} // namespace Component
} // namespace Game
