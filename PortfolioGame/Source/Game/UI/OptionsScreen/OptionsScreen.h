#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "BrightnessCalibration.h"
#include "KeyRepeat.h"
#include "../MenuCanvas/MenuCanvas.h"
#include "../../../Engine/Application/DisplayMode.h"

namespace Engine {
	namespace Resource {
		class TextureResource;
	}
}

namespace Game {
	namespace UI {
		// 設定画面（企画書「設定画面（OPTIONS）」「設定画面の項目」）。タイトル画面と一時停止の OPTIONS から開く。
		// 上に GRAPHICS・DISPLAY・CONTROLS・AUDIO のタブ、下に行（左に項目名、右に値）、一番下に選んだ項目の説明とキーの案内を出す。
		// 値は変えるとすぐ反映し（描画設定は GraphicsSettings、それ以外は UserSettings）、閉じる時に保存する。
		// 画面モードと解像度を変えた時は「このままにしますか」と聞き、答えないと元へ戻す。DISPLAY の「明るさ」は明るさの調整画面を開く。
		// 持ち主（TitleScreen・PauseMenu）は、開いている間は自分の入力を止めて Update を呼び、自分の絵の上に Draw で重ねる。
		// 座標は1280x720の絵の座標（MenuCanvas）。
		class OptionsScreen {
		public:
			OptionsScreen() noexcept;
			~OptionsScreen();

			// 画像を読む（タブの名前・見出し・吹き付けの帯）。読めなかった画像は描かない。
			void Load();
			void Unload() noexcept;

			// 設定画面を開く（GRAPHICS の 1 行目を選ぶ）。
			void Open();
			// 初めての起動の、明るさの調整画面だけを開く（決めるか ESC で、設定画面を通らずに閉じる）。
			void OpenFirstRunBrightness();
			bool IsOpen() const noexcept { return m_isOpen; }

			// 開いている間、毎フレーム呼ぶ。入力を読み、選び直しの動きを進める。ESC で閉じる（その時に保存する）。
			void Update(float deltaTime);
			// 開いている間、持ち主の絵の上に重ねる。opacity は全体の不透明度。
			void Draw(ImDrawList& drawList, const CanvasLayout& layout, ImVec2 viewportMin, ImVec2 viewportMax, float opacity) const;

			// 設定（Settings/Game.json と Settings/Graphics.json）を保存する。自己検証・計測の時は保存しない（→ UserSettings::IsPersistent）。
			static void SaveSettings();

		private:
			enum class Tab {
				Graphics,
				Display,
				Controls,
				Audio,
				Count
			};
			// 行の項目。並べ方は OptionsScreen.cpp の TabRows。
			enum class Setting {
				Quality,
				Texture,
				Shadow,
				AntiAliasing,
				AmbientOcclusion,
				Bloom,
				Anisotropy,
				DisplayMode,
				Resolution,
				VSync,
				FrameRateCap,
				Brightness,
				FieldOfView,
				MouseSensitivity,
				InvertMouseY,
				MasterVolume,
				EffectsVolume,
				Count
			};
			// 行の種類：左右で選ぶ（‹ 高 ›）・入り切り（オン・オフ）・量（スライダー）・別の画面を開く。
			enum class RowKind {
				Choice,
				Toggle,
				Slider,
				Open,
			};
			struct SliderRange {
				float Minimum = 0.0f;
				float Maximum = 1.0f;
				float Step = 0.05f;
			};
			// 画面モード・解像度を変えた後の「このままにしますか」。答えないと、残りの秒数が尽きた時に元へ戻す。
			struct DisplayConfirm {
				bool IsActive = false;
				float RemainingSeconds = 0.0f;
				bool KeepSelected = false;		// 「このままにする」を選んでいるか（初めは「元に戻す」）
				Engine::DisplayMode PreviousMode = Engine::DisplayMode::Borderless;
				std::uint32_t PreviousWidth = 0;
				std::uint32_t PreviousHeight = 0;
			};
			// 画像。Assets/Texture/Title/<名前>.png（名前は OptionsScreen.cpp の ImageFiles）。
			enum class Image {
				Heading,
				TabGraphics,
				TabDisplay,
				TabControls,
				TabAudio,
				SprayBand,
				Count
			};

			static RowKind KindOf(Setting setting) noexcept;
			static const char* LabelOf(Setting setting) noexcept;
			static const char* DescriptionOf(Setting setting) noexcept;
			static SliderRange RangeOf(Setting setting) noexcept;
			static std::vector<std::string> ChoicesOf(Setting setting);
			// 今の値が、選択肢の何番目か（どれでもない時は -1。表示は CurrentText）。
			static int CurrentChoice(Setting setting);
			static std::string CurrentText(Setting setting);
			static float GetSliderValue(Setting setting);
			static std::string FormatSliderValue(Setting setting, float value);
			// 今は変えられない行（解像度はウィンドウの時だけ、フレームレートの上限は垂直同期がオフの時だけ）。
			static bool IsEnabled(Setting setting);

			const std::vector<Setting>& GetRows() const;
			Setting GetSelectedSetting() const;
			void SelectTab(int tab);
			void SelectRow(int row, bool instant);

			void SetChoice(Setting setting, int index);
			void SetSliderValue(Setting setting, float value);
			// 左右の操作（direction は -1 か 1）。
			void Step(Setting setting, int direction);
			// Enter・クリックで決めた時（入り切りは切り替え、別の画面を開く行は開く）。
			void Activate(Setting setting);
			void ResetTab();
			void Close();

			// 画面モード・解像度を変える前の値を覚えて、確認を出す。
			void BeginDisplayChange();
			void FinishDisplayConfirm(bool keep);

			void HandleInput(float deltaTime);
			void HandleConfirmInput();

			// 窓の中の画素を、絵の座標へ。
			static ImVec2 MouseCanvasPosition();
			int HitTestTab(ImVec2 point) const;
			int HitTestRow(ImVec2 point) const;
			float GetRowCenterY(int row) const noexcept;
			float GetTabLeft(int tab) const;
			float GetTabWidth(int tab) const;

			void DrawTabs(ImDrawList& drawList, const CanvasLayout& layout, float opacity) const;
			void DrawRow(ImDrawList& drawList, const CanvasLayout& layout, int row, float opacity) const;
			void DrawFooter(ImDrawList& drawList, const CanvasLayout& layout, float opacity) const;
			void DrawConfirm(ImDrawList& drawList, const CanvasLayout& layout, ImVec2 viewportMin, ImVec2 viewportMax, float opacity) const;
			void DrawBand(ImDrawList& drawList, const CanvasLayout& layout, float left, float right, float centerY, float halfHeight,
				float amount, float opacity, bool pulse) const;

			std::array<std::shared_ptr<Engine::Resource::TextureResource>, static_cast<std::size_t>(Image::Count)> m_images;
			BrightnessCalibration m_brightness;
			bool m_isOpen = false;
			// 明るさの調整画面を閉じたら、設定画面も閉じる（初めての起動の時）。
			bool m_closeWithBrightness = false;
			int m_tab = 0;
			int m_row = 0;
			// タブと行ごとの、選んだ見た目への近さ（0〜1。なめらかに動かす）。
			std::array<float, static_cast<std::size_t>(Tab::Count)> m_tabHighlight{};
			std::vector<float> m_rowHighlight;
			// スライダーをドラッグしている行（していなければ -1）。
			int m_draggingRow = -1;
			KeyRepeat m_repeat;
			DisplayConfirm m_confirm;
			// 明滅に使う秒数と、開いてからの秒数（ふわっと出る動き）。
			float m_seconds = 0.0f;
			float m_openSeconds = 0.0f;
		};
	} // namespace UI
} // namespace Game
