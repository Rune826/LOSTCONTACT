#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "../../UI/MenuCanvas/MenuCanvas.h"
#include "../../UI/MenuList/MenuList.h"
#include "../../../Engine/Component/Component.h"

namespace Engine {
	namespace Resource {
		class TextureResource;
	}
}

namespace Game {
	namespace Component {
		class StageFlow;

		// ステージの決着後の扱い（企画書「体力とリトライ」「クリア条件」）。同じGameObjectのStageFlowを読むだけで、結果は変えない。
		// 倒れた時：倒れる動きと赤く暗くなる画面を先に見せてから、画面を暗くし、壁の塗装と同じステンシルの「GAME OVER」を
		// 赤い塗料で叩きつける（大きい所から縮んで止まり、後ろへ塗料が飛び散る）。間を置いてから、RETRY・TITLE のメニューを
		// ふわっと出す（一時停止と同じ作り。周辺減光と粒状感も同じ）。倒れた瞬間に見回しを止め、メニューが出たらカーソルを出す。
		// クリアした時：何も描かず、少し間を置いてから、暗転してクリアのSceneへ切り替える。
		// 同じGameObjectへStageFlowを先に追加しておく。
		class StageResultOverlay final : public Engine::Component::Component {
		public:
			// fadeDurationは、倒れた時に画面が暗くなり、見出しが叩きつけられて止まるまでの秒数。
			explicit StageResultOverlay(float fadeDuration) noexcept;
			~StageResultOverlay() override;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 倒れた時の暗転が終わったか。
			bool IsFadeComplete() const noexcept { return m_isVisible && m_opacity >= 1.0f; }
			// 暗転が終わって間を置き、メニューを出し始めたか。
			bool IsMenuShown() const noexcept { return IsFadeComplete() && m_afterFadeSeconds >= m_menuDelaySeconds; }
			// 暗転が終わってから、メニューを出すまでの秒数。
			float GetMenuDelaySeconds() const noexcept { return m_menuDelaySeconds; }
			// 倒れた時に、結果を出し始めるまで待つ秒数（倒れる動きと、赤く暗くなる画面を先に見せる）。
			float GetDownDelaySeconds() const noexcept { return m_downDelaySeconds; }
			// クリアしてから、クリアのSceneへ切り替え始めるまでの秒数。
			float GetClearDelaySeconds() const noexcept { return m_clearDelaySeconds; }
			// クリアのSceneへの切り替えを頼んだか（切り替えを止めている間も、頼む時が来れば立つ）。
			bool IsClearSceneRequested() const noexcept { return m_isClearSceneRequested; }
			// Sceneの切り替えを頼まないようにする（自己検証の途中で、ゲームのSceneを壊さないため）。
			void SetSceneChangeSuppressed(bool suppressed) noexcept { m_isSceneChangeSuppressed = suppressed; }
			// 画像を全部読めたか。
			bool AreImagesLoaded() const noexcept;

			// 結果の表示が出るまでの秒数を、ステージ進行の調整値として出す。
			const char* GetTypeName() const noexcept override { return "StageResultOverlay"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			enum class Item {
				Retry,
				Title,
				Count
			};
			// 画像。Assets/Texture/Title/<名前>.png（名前はStageResultOverlay.cppのImageFiles）。
			enum class Image {
				Retry,
				Title,
				SprayBand,
				Heading,			// 「GAME OVER」（白いステンシル。色はここで掛ける）
				Vignette,			// 周辺減光（タイトル画面と同じ）
				Noise,				// 粒状感（タイトル画面と同じ。並べて敷く）
				Count
			};

			void ResetProgress() noexcept;
			void UpdateDown(float deltaTime);
			void UpdateCleared(float deltaTime);
			void Decide(Item item);
			void DrawOverlay();
			// 見出し「GAME OVER」と、後ろへ飛び散った塗料を描く。
			void DrawHeading(ImDrawList& drawList, const UI::CanvasLayout& layout) const;

			StageFlow* m_stageFlow = nullptr;	// 同じGameObjectが所有する。
			std::array<std::shared_ptr<Engine::Resource::TextureResource>, static_cast<std::size_t>(Image::Count)> m_images;
			UI::MenuList m_menu;
			float m_fadeDuration = 0.5f;
			float m_downDelaySeconds = 2.6f;
			// 暗転が終わってから、メニューを出すまで待つ秒数（見出しを先に見せる）。
			float m_menuDelaySeconds = 1.5f;
			// クリアしてから、クリアのSceneへ切り替え始めるまで待つ秒数。
			float m_clearDelaySeconds = 0.8f;
			// 暗転が終わってからの秒数。
			float m_afterFadeSeconds = 0.0f;
			// 倒れてから、結果を出し始めるのを待った秒数。
			float m_delayElapsed = 0.0f;
			float m_elapsedTime = 0.0f;
			// 結果を出し始めてからの秒数（塗料が飛び散る動きに使う）。
			float m_shownSeconds = 0.0f;
			float m_opacity = 0.0f;
			// クリアしてからの秒数。
			float m_clearElapsed = 0.0f;
			bool m_isVisible = false;
			// メニューを出し始めた時に、カーソルを出したか。
			bool m_hasReleasedMouse = false;
			// 倒れた瞬間に、カメラの見回しを止めたか（決着前へ戻った時に、見回しを戻すため）。
			bool m_hasStoppedLook = false;
			// RETRY・TITLEを決めた後は、もう受け付けない（暗転してからSceneが切り替わる）。
			bool m_isDecided = false;
			bool m_isClearSceneRequested = false;
			bool m_isSceneChangeSuppressed = false;
			// 粒状感をずらす乱数の種（毎フレーム変える）。
			unsigned int m_grainSeed = 1u;
			std::uint64_t m_uiFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
