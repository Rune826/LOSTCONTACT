#pragma once

#include <cstdint>

#include "../../../Engine/Component/Component.h"

namespace Game {
	namespace Component {
		class StageFlow;

		// ステージの決着後、画面を暗くして中央に結果（倒れた時は「GAME OVER」、クリアした時は「クリア」）を出すゲームUI。
		// 「GAME OVER」は血の垂れるホラー調の字体で、叩きつけるように縮んで止まり、後ろに血が飛び散り、字から血が垂れていく。
		// 暗転し終わって少し間を置いてから「PRESS R TO RETRY」を、ゆっくり明滅させて添える。同じGameObjectのStageFlowを読むだけで、結果は変えない。
		// 同じGameObjectへStageFlowを先に追加しておく。
		class StageResultOverlay final : public Engine::Component::Component {
		public:
			// fadeDurationは暗転と文字が表示しきるまでの秒数。
			explicit StageResultOverlay(float fadeDuration) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 大見出しに出す文字を全部つないだ物（「GAME OVER」「クリア」）。大見出しのFontは字を絞っているので、
			// Game::InitがImGuiSystem::Initへ渡して、この字を持たせる。見出しを足したら、ここへ入るようにする。
			static const char* GetTitleText() noexcept;
			// 倒れた時の見出し（「GAME OVER」）。ホラー調の字体は、この字だけを作る。
			static const char* GetDownTitleText() noexcept;
			// 案内に出す文字（「PRESS R TO RETRY」）。
			static const char* GetInstructionText() noexcept;

			// 暗転が終わったか。
			bool IsFadeComplete() const noexcept { return m_isVisible && m_opacity >= 1.0f; }
			// 暗転が終わって間を置き、リトライの案内を出しているか。RetryControllerの受付条件にも使う。
			bool IsInstructionShown() const noexcept { return IsFadeComplete() && m_afterFadeSeconds >= m_instructionDelaySeconds; }
			// 暗転が終わってから、案内を出すまでの秒数。
			float GetInstructionDelaySeconds() const noexcept { return m_instructionDelaySeconds; }
			// 倒れた時に、結果を出し始めるまで待つ秒数（倒れる動きと、赤く暗くなる画面を先に見せる）。
			float GetDownDelaySeconds() const noexcept { return m_downDelaySeconds; }

			// 結果の表示が出るまでの秒数を、ステージ進行の調整値として出す。
			const char* GetTypeName() const noexcept override { return "StageResultOverlay"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			void DrawOverlay();
			// 倒れた時の見出しを、画面（左上・大きさ）の中央へ描き、リトライの案内を置く高さを返す。
			float DrawDownTitle(float viewportX, float viewportY, float viewportWidth, float viewportHeight) const;

			StageFlow* m_stageFlow = nullptr;	// 同じGameObjectが所有する。
			float m_fadeDuration = 0.5f;
			float m_downDelaySeconds = 2.6f;
			// 暗転が終わってから、リトライの案内を出すまで待つ秒数（見出しと垂れる血を先に見せる）。
			float m_instructionDelaySeconds = 1.5f;
			// 暗転が終わってからの秒数。
			float m_afterFadeSeconds = 0.0f;
			// 倒れてから、結果を出し始めるのを待った秒数。
			float m_delayElapsed = 0.0f;
			float m_elapsedTime = 0.0f;
			// 結果を出し始めてからの秒数（見出しの血が垂れていく動きに使う）。
			float m_shownSeconds = 0.0f;
			float m_opacity = 0.0f;
			bool m_isVisible = false;
			std::uint64_t m_uiFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
