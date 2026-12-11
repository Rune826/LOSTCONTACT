#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "BrightnessCalibration.h"
#include "KeyRepeat.h"
#include "../MenuCanvas/MenuCanvas.h"
#include "../../Core/UserSettings/UserSettings.h"
#include "../../../Engine/Application/DisplayMode.h"
#include "../../../Engine/Renderer/GraphicsSettings/GraphicsSettings.h"

namespace Engine {
	namespace Resource {
		class TextureResource;
	}
}

namespace Game {
	namespace UI {
		// 設定画面（企画書「設定画面（OPTIONS）」「設定画面の項目」）。タイトル画面と一時停止の OPTIONS から開く。
		// 上に GRAPHICS・DISPLAY・CONTROLS・AUDIO のタブ、下に行（左に項目名、右に値）、一番下に選んだ項目の説明とキーの案内を出す。
		// 値は変えただけでは反映せず、設定画面の中の値（PendingValues）だけを変える。F キーか「適用」で、まとめて反映し
		// （描画設定は GraphicsSettings、それ以外は UserSettings）、保存する。適用していない行には、項目名の左に印を付ける。
		// 適用していない変更を残して戻る時は、適用するか捨てるかを聞く。適用で画面モードか解像度が変わった時は
		// 「このままにしますか」と聞き、答えないと元へ戻す。DISPLAY の「明るさ」は明るさの調整画面を開く（決めた明るさは、その場で反映して保存する）。
		// 持ち主（TitleScreen・PauseMenu）は、開いている間は自分の入力を止めて Update を呼び、自分の絵の上に Draw で重ねる。
		// 閉じた後も薄れきるまで（IsVisible）は Update と Draw を呼び、自分のメニューは GetVisibility で入れ替わるように薄くする。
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
			// 開いているか、閉じてから薄れきるまでの間か（企画書「画面の切り替わり」）。持ち主は、この間 Update と Draw を呼ぶ。
			bool IsVisible() const noexcept { return m_isOpen || m_visibility > 0.0f || m_brightness.IsVisible(); }
			// 設定画面が出ている度合い（0〜1。なめらかに曲げた値）。持ち主は、自分のメニューを（1 − これ）で薄くする。
			float GetVisibility() const noexcept;

			// 出ている間、毎フレーム呼ぶ。入力を読み、選び直しの動きを進める。ESC で閉じる（適用していない変更があれば、先に聞く）。
			// 閉じた後は、薄れていくだけ（入力は読まない）。
			void Update(float deltaTime);
			// 出ている間、持ち主の絵の上に重ねる。opacity は全体の不透明度。
			void Draw(ImDrawList& drawList, const CanvasLayout& layout, ImVec2 viewportMin, ImVec2 viewportMax, float opacity) const;

			// 設定（Settings/Game.json と Settings/Graphics.json）を保存する。自己検証・計測の時は保存しない（→ UserSettings::IsPersistent）。
			static void SaveSettings();

			// 設定画面と明るさの調整画面に出す字を、全部つなげた物（UTF-8。同じ字が何度あってもよい）。
			// メニューの太字（GameUI::GetMenuFont）は、この字だけを作る。Game が ImGuiSystem::Init へ渡す。
			static const char* GetAllText();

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
				AmbienceVolume,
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
			// 設定画面の中で変えている値（適用するまでは、ゲームへ反映しない）。
			struct PendingValues {
				Engine::GraphicsSettingsData Graphics;
				Engine::DisplayMode Mode = Engine::DisplayMode::Borderless;
				std::uint32_t WindowWidth = 0;
				std::uint32_t WindowHeight = 0;
				bool VSyncEnabled = true;
				int FrameRateCap = 0;
				UserSettingsData User;

				bool operator==(const PendingValues&) const = default;
			};
			// 適用で画面モード・解像度が変わった後の「このままにしますか」。答えないと、残りの秒数が尽きた時に元へ戻す。
			struct DisplayConfirm {
				bool IsActive = false;
				float RemainingSeconds = 0.0f;
				bool KeepSelected = false;		// 「このままにする」を選んでいるか（初めは「元に戻す」）
				Engine::DisplayMode PreviousMode = Engine::DisplayMode::Borderless;
				std::uint32_t PreviousWidth = 0;
				std::uint32_t PreviousHeight = 0;
			};
			// 適用していない変更を残して戻る時の「変更を適用しますか？」。
			struct LeaveConfirm {
				bool IsActive = false;
				bool ApplySelected = true;		// 「適用する」を選んでいるか（初めは適用する）
			};
			// 出している確認の小窓（答えた後も、薄れきるまで同じ中身を描く）。
			enum class Dialog {
				None,
				Display,
				Leave,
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
			static std::vector<std::string> ChoicesOf(Setting setting, const PendingValues& values);
			// values の値が、選択肢の何番目か（どれでもない時は -1。表示は TextOf）。
			static int ChoiceOf(Setting setting, const PendingValues& values);
			static std::string TextOf(Setting setting, const PendingValues& values);
			static float SliderValueOf(Setting setting, const PendingValues& values);
			static std::string FormatSliderValue(Setting setting, float value);
			// 変えられない行（解像度はウィンドウの時だけ、フレームレートの上限は垂直同期がオフの時だけ）。
			static bool IsEnabledFor(Setting setting, const PendingValues& values);
			// 今ゲームに反映している値。
			static PendingValues ReadApplied();

			// 適用していない変更があるか。行ごとには IsChanged。
			bool HasChanges() const;
			bool IsChanged(Setting setting) const;
			bool IsEnabled(Setting setting) const { return IsEnabledFor(setting, m_pending); }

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
			// 変えた値をまとめて反映し、保存する（画面モード・解像度が変わった時は、確認に答えてから保存する）。
			void Apply();
			// ESC で戻る時。適用していない変更があれば、先に聞く。
			void RequestClose();
			void Close();
			void FinishLeaveConfirm(bool apply);

			// 画面モード・解像度を変える前の値を覚えて、確認を出す。
			void BeginDisplayChange();
			void FinishDisplayConfirm(bool keep);

			void HandleInput(float deltaTime);
			void HandleConfirmInput();
			void HandleLeaveInput();
			// 決定の音を鳴らす（同じフレームには1回だけ。適用から閉じる時などに重ねない）。
			void PlayConfirmSound();
			// ESCで戻る時に、選択の音を鳴らす（同じフレームに選び直しの音を重ねない）。
			void PlayBackSound();
			// 値を切り替えた時の音を鳴らす（同じフレームに選び直しの音を重ねない）。
			void PlayChangeSound();
			// 確認の小窓の 2 つのボタンのうち、指している方（左 0・右 1。どちらでもなければ -1）。
			static int HitTestConfirmButton(ImVec2 point);

			// 窓の中の画素を、絵の座標へ。
			static ImVec2 MouseCanvasPosition();
			int HitTestTab(ImVec2 point) const;
			int HitTestRow(ImVec2 point) const;
			static bool HitTestApply(ImVec2 point);
			float GetRowCenterY(int row) const noexcept;
			float GetTabLeft(int tab) const;
			float GetTabWidth(int tab) const;

			void DrawTabs(ImDrawList& drawList, const CanvasLayout& layout, float opacity) const;
			void DrawRow(ImDrawList& drawList, const CanvasLayout& layout, int row, float opacity) const;
			// descriptionOpacity は、選んだ項目の説明の不透明度（タブを替えた時に、行と一緒に入れ替わる）。
			void DrawFooter(ImDrawList& drawList, const CanvasLayout& layout, float opacity, float descriptionOpacity) const;
			// 確認の小窓（見出し・その下の字・左右のボタン。leftSelected は左を選んでいるか）。
			void DrawConfirm(ImDrawList& drawList, const CanvasLayout& layout, ImVec2 viewportMin, ImVec2 viewportMax, float opacity,
				const char* title, const char* detail, const char* leftText, const char* rightText, bool leftSelected) const;
			void DrawBand(ImDrawList& drawList, const CanvasLayout& layout, float left, float right, float centerY, float halfHeight,
				float amount, float opacity, bool pulse) const;

			std::array<std::shared_ptr<Engine::Resource::TextureResource>, static_cast<std::size_t>(Image::Count)> m_images;
			BrightnessCalibration m_brightness;
			bool m_isOpen = false;
			// 明るさの調整画面を閉じたら、設定画面も閉じる（初めての起動の時）。
			bool m_closeWithBrightness = false;
			// 明るさの調整画面だけを出す（初めての起動。設定画面の中身は、薄れていく間も描かない）。次に Open するまで保つ。
			bool m_brightnessOnly = false;
			int m_tab = 0;
			int m_row = 0;
			// タブと行ごとの、選んだ見た目への近さ（0〜1。なめらかに動かす）。
			std::array<float, static_cast<std::size_t>(Tab::Count)> m_tabHighlight{};
			std::vector<float> m_rowHighlight;
			// スライダーをドラッグしている行（していなければ -1）。
			int m_draggingRow = -1;
			KeyRepeat m_repeat;
			DisplayConfirm m_confirm;
			LeaveConfirm m_leave;
			// 「変更を適用しますか？」で適用した後、表示の確認に答えたら閉じる。
			bool m_closeAfterConfirm = false;
			// このフレームに決定の音か戻る音を鳴らしたか（鳴らしたフレームは、選び直しの音を重ねない）。
			bool m_menuSoundPlayed = false;
			// 設定画面の中で変えている値（開いた時に、今の値を写す）。
			PendingValues m_pending;
			// 明滅に使う秒数。
			float m_seconds = 0.0f;
			// 設定画面が出ている度合い（0〜1。開くと増え、閉じると減る）。
			float m_visibility = 0.0f;
			// タブを替えてからの、行と説明の出方（0〜1）。
			float m_tabFade = 1.0f;
			// 確認の小窓が出ている度合い（0〜1）と、描く中身（答えた後も、薄れきるまで保つ）。
			float m_dialogVisibility = 0.0f;
			Dialog m_dialog = Dialog::None;
			bool m_dialogLeftSelected = false;
			int m_dialogSeconds = 0;
		};
	} // namespace UI
} // namespace Game
