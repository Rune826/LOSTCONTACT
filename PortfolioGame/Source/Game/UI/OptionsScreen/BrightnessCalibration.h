//! @file BrightnessCalibration.h
//! @brief 明るさの調整画面（企画書「明るさの調整」）のBrightnessCalibration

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
		//! 明るさの調整画面（企画書「明るさの調整」）。
		//! @detail 黒い画面に、暗さの違うマークを3つ並べ、「真ん中がうっすら見え、右が見えない」明るさに合わせてもらう。
		//! 初めての起動ではタイトル画面の前に出し、設定画面の DISPLAY の「明るさ」からも開く（OptionsScreen が持つ）。
		//!
		//! 明るさはゲームの画面（後処理のガンマ）にだけ掛かり、ImGui で描くこの画面には掛からない。
		//! そのため、マークの色はシェーダーと同じ式（トーンマップの後の値へ 1 ÷ 明るさ 乗して sRGB へ直す）で CPU が計算して描く。
		class BrightnessCalibration {
		public:
			//! どこから開いたか。
			enum class Mode {
				FirstRun,		//!< 初めての起動（ESC でも、初めの値のまま済ませる）
				FromOptions,	//!< 設定画面から（ESC で、開いた時の値へ戻す）
			};

			//  画面を開く。
			//! @param [in] mode どこから開いたか
			void Open(Mode mode);
			//! 開いているかを返す。
			//! @retval true  開いている
			//! @retval false 閉じている（薄れている途中も含む）
			bool IsOpen() const noexcept { return m_isOpen; }
			//! 開いているか、閉じてから薄れきるまでの間かを返す。
			//! @detail この間は Update と Draw を呼ぶ。
			//! @retval true  開いているか、薄れている途中
			//! @retval false 見えていない
			bool IsVisible() const noexcept { return m_isOpen || m_visibility > 0.0f; }
			//  出ている度合いを返す。
			//! @return 出ている度合い（0〜1。なめらかに曲げた値）
			float GetVisibility() const noexcept;

			//  入力を読んで明るさを変え、出る・薄れる度合いを進める（出ている間、毎フレーム呼ぶ）。
			//! @param [in] deltaTime 前のフレームからの秒数
			void Update(float deltaTime);
			//  画面を描く。
			//! @param [in,out] drawList    絵を足す描画の一覧
			//! @param [in]     layout      絵の座標を画面へ移す置き方
			//! @param [in]     viewportMin 黒く塗る範囲の左上（画面の画素）
			//! @param [in]     viewportMax 黒く塗る範囲の右下（画面の画素）
			//! @param [in]     opacity     全体の不透明度（これに出ている度合いが掛かる）
			void Draw(ImDrawList& drawList, const CanvasLayout& layout, ImVec2 viewportMin, ImVec2 viewportMax, float opacity) const;

			//! 吹き付けの帯の画像を受け取る。
			//! @param [in] band 帯の画像（「決定」の後ろに敷く。白。色はここで掛ける）
			void SetBandImage(std::shared_ptr<Engine::Resource::TextureResource> band) { m_band = std::move(band); }

			//! マークの、明るさを掛ける前の値（トーンマップの後の、0〜1のリニアの値）。左・真ん中・右の順。
			static constexpr float MarkLevels[3] = { 0.012f, 0.004f, 0.0012f };
			//  明るさ brightness の時に、トーンマップの後の値 level が画面で何色になるかを求める。
			//! @param [in] level      トーンマップの後の値（0〜1のリニアの値）
			//! @param [in] brightness 明るさ（ガンマ）
			//! @return 画面での値（0〜1の sRGB の値）
			static float ToDisplayValue(float level, float brightness) noexcept;
			//  この画面に出す字を、全部つなげた物を返す。
			//! @return この画面に出す字（UTF-8）。メニューの太字に作る字へ入れる（OptionsScreen::GetAllText）
			static const char* GetAllText();

		private:
			//  画面を閉じる。
			//! @param [in] accept trueなら決めた（今の明るさを使う）。falseならESCで戻った
			void Finish(bool accept);
			//  明るさを変える（保存はしない）。
			//! @param [in] brightness 明るさ（ガンマ）
			void SetBrightness(float brightness);
			//  スライダーの左端（絵の座標）を返す。
			//! @return スライダーの左端
			static float SliderLeft() noexcept;
			//  スライダーの右端（絵の座標）を返す。
			//! @return スライダーの右端
			static float SliderRight() noexcept;

			std::shared_ptr<Engine::Resource::TextureResource> m_band;	//!< 「決定」の後ろに敷く、吹き付けの帯の画像
			Mode m_mode = Mode::FromOptions;	//!< どこから開いたか
			bool m_isOpen = false;				//!< 開いているか
			float m_originalBrightness = 1.0f;	//!< 開いた時の明るさ（ESCで戻す値）
			bool m_isDragging = false;			//!< スライダーをマウスで動かしている間か
			KeyRepeat m_repeat;					//!< 左右キーを押し続けた時の間合い
			float m_seconds = 0.0f;				//!< 「決定」の帯の明滅に使う秒数
			//! 出ている度合い（0〜1。開くと増え、閉じると減る）。
			float m_visibility = 0.0f;
		};
	} // namespace UI
} // namespace Game
