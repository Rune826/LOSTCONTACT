#pragma once

#include <cstdint>

#include "../../../Engine/Component/Component.h"

namespace Game {
	namespace Component {
		class StageFlow;

		// ステージの決着後、画面を暗くして中央に結果（捕まった時は「つかまった」、クリアした時は「クリア」）を出す製品表示。
		// 暗転し終わると「Rキーでリトライ」を添える。同じGameObjectのStageFlowを読むだけで、結果は変えない。
		// 同じGameObjectへStageFlowを先に追加しておく。
		class StageResultOverlay final : public Engine::Component::Component {
		public:
			// fadeDurationは暗転と文字が表示しきるまでの秒数。
			explicit StageResultOverlay(float fadeDuration) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 大見出しに出す文字を全部つないだ物（「つかまった」「クリア」）。大見出しのFontは字を絞っているので、
			// Game::InitがDebugUI::Initへ渡して、この字を持たせる。見出しを足したら、ここへ入るようにする。
			static const char* GetTitleText() noexcept;
			// 案内に出す文字（「Rキーでリトライ」）。
			static const char* GetInstructionText() noexcept;

			// 暗転が終わり、リトライの案内を出しているか。RetryControllerの受付条件にも使う。
			bool IsFadeComplete() const noexcept { return m_isVisible && m_opacity >= 1.0f; }
			// 倒れた時に、結果を出し始めるまで待つ秒数（倒れる動きと、赤く暗くなる画面を先に見せる）。
			float GetDownDelaySeconds() const noexcept { return m_downDelaySeconds; }

			// 結果の表示が出るまでの秒数を、ステージ進行の調整値として出す。
			const char* GetTypeName() const noexcept override { return "StageResultOverlay"; }
			void Reflect(Engine::Editor::PropertyVisitor& visitor) override;

		private:
			void DrawOverlay();

			StageFlow* m_stageFlow = nullptr;	// 同じGameObjectが所有する。
			float m_fadeDuration = 0.5f;
			float m_downDelaySeconds = 2.6f;
			// 倒れてから、結果を出し始めるのを待った秒数。
			float m_delayElapsed = 0.0f;
			float m_elapsedTime = 0.0f;
			float m_opacity = 0.0f;
			bool m_isVisible = false;
			std::uint64_t m_overlayFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
