#pragma once

#include <memory>
#include <utility>

#include "KeyRepeat.h"
#include "../MenuCanvas/MenuCanvas.h"

namespace Engine {
	namespace Resource {
		class TextureResource;
	}
}

namespace Game {
	namespace UI {
		// 明るさの調整画面（企画書「明るさの調整」）。黒い画面に、暗さの違うマークを3つ並べ、
		// 「真ん中がうっすら見え、右が見えない」明るさに合わせてもらう。
		// 初めての起動ではタイトル画面の前に出し、設定画面の DISPLAY の「明るさ」からも開く（OptionsScreen が持つ）。
		// 明るさはゲームの画面（後処理のガンマ）にだけ掛かり、ImGui で描くこの画面には掛からないので、
		// マークの色はシェーダーと同じ式（トーンマップの後の値へ 1 ÷ 明るさ 乗して sRGB へ直す）で CPU が計算して描く。
		class BrightnessCalibration {
		public:
			enum class Mode {
				FirstRun,		// 初めての起動（ESC でも、初めの値のまま済ませる）
				FromOptions,	// 設定画面から（ESC で、開いた時の値へ戻す）
			};

			// 開く。今の明るさ（UserSettings）を覚えておく。初めての起動は、ふわっと出さずに出しきる（後ろの絵を見せない）。
			void Open(Mode mode);
			bool IsOpen() const noexcept { return m_isOpen; }
			// 開いているか、閉じてから薄れきるまでの間か。この間は Update と Draw を呼ぶ。
			bool IsVisible() const noexcept { return m_isOpen || m_visibility > 0.0f; }
			// 出ている度合い（0〜1。なめらかに曲げた値）。
			float GetVisibility() const noexcept;

			// 出ている間、毎フレーム呼ぶ。左右キー・スライダーで変え、Enter・クリックで決める（その場で反映して保存する）。ESC で変えずに戻る。
			// 閉じた後は、薄れていくだけ。
			void Update(float deltaTime);
			void Draw(ImDrawList& drawList, const CanvasLayout& layout, ImVec2 viewportMin, ImVec2 viewportMax, float opacity) const;

			// 吹き付けの帯の画像（「決定」の後ろに敷く。白。色はここで掛ける）。
			void SetBandImage(std::shared_ptr<Engine::Resource::TextureResource> band) { m_band = std::move(band); }

			// マークの、明るさを掛ける前の値（トーンマップの後の、0〜1のリニアの値）。左・真ん中・右の順。
			static constexpr float MarkLevels[3] = { 0.012f, 0.004f, 0.0012f };
			// 明るさ brightness の時に、トーンマップの後の値 level が画面で何色になるか（0〜1の sRGB の値）。
			static float ToDisplayValue(float level, float brightness) noexcept;
			// この画面に出す字を、全部つなげた物（UTF-8）。メニューの太字に作る字へ入れる（OptionsScreen::GetAllText）。
			static const char* GetAllText();

		private:
			void Finish(bool accept);
			void SetBrightness(float brightness);
			// スライダーの範囲（絵の座標）。
			static float SliderLeft() noexcept;
			static float SliderRight() noexcept;

			std::shared_ptr<Engine::Resource::TextureResource> m_band;
			Mode m_mode = Mode::FromOptions;
			bool m_isOpen = false;
			float m_originalBrightness = 1.0f;
			bool m_isDragging = false;
			KeyRepeat m_repeat;
			float m_seconds = 0.0f;
			// 出ている度合い（0〜1。開くと増え、閉じると減る）。
			float m_visibility = 0.0f;
		};
	} // namespace UI
} // namespace Game
