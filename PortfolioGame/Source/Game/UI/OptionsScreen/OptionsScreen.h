//! @file OptionsScreen.h
//! @brief 設定画面（企画書「設定画面（OPTIONS）」「設定画面の項目」）のOptionsScreen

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
		//! 設定画面（企画書「設定画面（OPTIONS）」「設定画面の項目」）。タイトル画面と一時停止の OPTIONS から開く。
		//! @detail 上に GRAPHICS・DISPLAY・CONTROLS・AUDIO のタブ、下に行（左に項目名、右に値）、一番下に選んだ項目の説明とキーの案内を出す。
		//!
		//! 値は変えただけでは反映せず、設定画面の中の値（PendingValues）だけを変える。
		//! F キーか「適用」で、まとめて反映し（描画設定は GraphicsSettings、それ以外は UserSettings）、保存する。
		//! 適用していない行には、項目名の左に印を付ける。
		//! 適用していない変更を残して戻る時は、適用するか捨てるかを聞く。
		//! 適用で画面モードか解像度が変わった時は「このままにしますか」と聞き、答えないと元へ戻す。
		//! DISPLAY の「明るさ」は明るさの調整画面を開く（決めた明るさは、その場で反映して保存する）。
		//!
		//! 持ち主（TitleScreen・PauseMenu）は、開いている間は自分の入力を止めて Update を呼び、自分の絵の上に Draw で重ねる。
		//! 閉じた後も薄れきるまで（IsVisible）は Update と Draw を呼び、自分のメニューは GetVisibility で入れ替わるように薄くする。
		//! 座標は1280x720の絵の座標（MenuCanvas）。
		class OptionsScreen {
		public:
			//  閉じた状態で作る。
			OptionsScreen() noexcept;
			//  画像を手放す。
			~OptionsScreen();

			//  画像を読む（タブの名前・見出し・吹き付けの帯）。
			void Load();
			//  画像を手放し、閉じた状態にする。
			void Unload() noexcept;

			//  設定画面を開く（GRAPHICS の 1 行目を選ぶ）。
			void Open();
			//  初めての起動の、明るさの調整画面だけを開く。
			void OpenFirstRunBrightness();
			//! 設定画面を開いているかを返す。
			//! @retval true  開いている
			//! @retval false 閉じている（薄れている途中も含む）
			bool IsOpen() const noexcept { return m_isOpen; }
			//! 開いているか、閉じてから薄れきるまでの間かを返す（企画書「画面の切り替わり」）。
			//! @detail 持ち主は、この間 Update と Draw を呼ぶ。明るさの調整画面が見えている間も含む。
			//! @retval true  開いているか、薄れている途中
			//! @retval false 見えていない
			bool IsVisible() const noexcept { return m_isOpen || m_visibility > 0.0f || m_brightness.IsVisible(); }
			//  設定画面が出ている度合いを返す。
			//! @return 出ている度合い（0〜1。なめらかに曲げた値）。持ち主は、自分のメニューを（1 − これ）で薄くする
			float GetVisibility() const noexcept;

			//  入力を読み、選び直しの動きを進める（出ている間、毎フレーム呼ぶ）。
			//! @param [in] deltaTime 前のフレームからの秒数
			void Update(float deltaTime);
			//  持ち主の絵の上に重ねて描く（出ている間）。
			//! @param [in,out] drawList    絵を足す描画の一覧
			//! @param [in]     layout      絵の座標を画面へ移す置き方
			//! @param [in]     viewportMin 後ろを暗くする範囲の左上（画面の画素）
			//! @param [in]     viewportMax 後ろを暗くする範囲の右下（画面の画素）
			//! @param [in]     opacity     全体の不透明度
			void Draw(ImDrawList& drawList, const CanvasLayout& layout, ImVec2 viewportMin, ImVec2 viewportMax, float opacity) const;

			//  設定（Settings/Game.json と Settings/Graphics.json）を保存する。
			static void SaveSettings();

			//  設定画面と明るさの調整画面に出す字を、全部つなげた物を返す。
			//! @return 出す字（UTF-8。同じ字が何度あってもよい）。メニューの太字（GameUI::GetMenuFont）は、この字だけを作る
			static const char* GetAllText();

		private:
			//! 上に並べるタブ。
			enum class Tab {
				Graphics,	//!< GRAPHICS（描画の品質）
				Display,	//!< DISPLAY（画面モード・解像度・フレームレート・明るさ・視野角）
				Controls,	//!< CONTROLS（マウス）
				Audio,		//!< AUDIO（音量）
				Count		//!< タブの数
			};
			//! 行の項目。
			//! @detail 並べ方は OptionsScreen.cpp の GetRows。
			enum class Setting {
				Quality,			//!< 全体の品質
				Texture,			//!< テクスチャの品質
				Shadow,				//!< 影の品質
				AntiAliasing,		//!< アンチエイリアス
				AmbientOcclusion,	//!< アンビエントオクルージョン
				Bloom,				//!< ブルーム
				Anisotropy,			//!< 異方性フィルタリング
				DisplayMode,		//!< 画面モード
				Resolution,			//!< 解像度（ウィンドウの大きさ）
				VSync,				//!< 垂直同期
				FrameRateCap,		//!< フレームレートの上限
				Brightness,			//!< 明るさ（調整画面を開く）
				FieldOfView,		//!< 視野角
				MouseSensitivity,	//!< マウス感度
				InvertMouseY,		//!< 上下反転
				MasterVolume,		//!< 全体の音量
				AmbienceVolume,		//!< 環境音の音量
				EffectsVolume,		//!< 効果音の音量
				Count				//!< 項目の数
			};
			//! 行の種類。
			enum class RowKind {
				Choice,	//!< 左右で選ぶ（‹ 高 ›）
				Toggle,	//!< 入り切り（オン・オフ）
				Slider,	//!< 量（スライダー）
				Open,	//!< 別の画面を開く
			};
			//! スライダーの範囲と刻み。
			struct SliderRange {
				float Minimum = 0.0f;	//!< 最小
				float Maximum = 1.0f;	//!< 最大
				float Step = 0.05f;		//!< 1回の左右・ホイールで変える量（値はこの刻みに合わせる）
			};
			//! 設定画面の中で変えている値（適用するまでは、ゲームへ反映しない）。
			struct PendingValues {
				Engine::GraphicsSettingsData Graphics;	//!< 描画設定
				Engine::DisplayMode Mode = Engine::DisplayMode::Borderless;	//!< 画面モード
				std::uint32_t WindowWidth = 0;	//!< ウィンドウの幅（0で自動）
				std::uint32_t WindowHeight = 0;	//!< ウィンドウの高さ（0で自動）
				bool VSyncEnabled = true;	//!< 垂直同期
				int FrameRateCap = 0;		//!< フレームレートの上限（0で無制限）
				UserSettingsData User;		//!< 描画設定以外の設定（明るさ・視野角・マウス・音量）

				//! 全部の値が同じかを比べる。
				//! @retval true  全部同じ
				//! @retval false どれかが違う
				bool operator==(const PendingValues&) const = default;
			};
			//! 適用で画面モード・解像度が変わった後の「このままにしますか」。
			//! @detail 答えないと、残りの秒数が尽きた時に元へ戻す。
			struct DisplayConfirm {
				bool IsActive = false;			//!< 聞いている間か
				float RemainingSeconds = 0.0f;	//!< 元へ戻すまでの残り秒数
				bool KeepSelected = false;		//!< 「このままにする」を選んでいるか（初めは「元に戻す」）
				Engine::DisplayMode PreviousMode = Engine::DisplayMode::Borderless;	//!< 変える前の画面モード
				std::uint32_t PreviousWidth = 0;	//!< 変える前のウィンドウの幅
				std::uint32_t PreviousHeight = 0;	//!< 変える前のウィンドウの高さ
			};
			//! 適用していない変更を残して戻る時の「変更を適用しますか？」。
			struct LeaveConfirm {
				bool IsActive = false;			//!< 聞いている間か
				bool ApplySelected = true;		//!< 「適用する」を選んでいるか（初めは適用する）
			};
			//! 出している確認の小窓（答えた後も、薄れきるまで同じ中身を描く）。
			enum class Dialog {
				None,		//!< 出していない
				Display,	//!< 「この表示のままにしますか？」
				Leave,		//!< 「変更を適用しますか？」
			};
			//! 画像。
			//! @detail `Assets/Texture/Title/<名前>.png`（名前は OptionsScreen.cpp の ImageFiles）。
			enum class Image {
				Heading,		//!< 見出し「OPTIONS」
				TabGraphics,	//!< タブ「GRAPHICS」の字
				TabDisplay,		//!< タブ「DISPLAY」の字
				TabControls,	//!< タブ「CONTROLS」の字
				TabAudio,		//!< タブ「AUDIO」の字
				SprayBand,		//!< 吹き付けの帯
				Count			//!< 画像の数
			};

			//  行の種類を返す。
			//! @param [in] setting 行の項目
			//! @return 行の種類
			static RowKind KindOf(Setting setting) noexcept;
			//  行の項目名を返す。
			//! @param [in] setting 行の項目
			//! @return 項目名（UTF-8）
			static const char* LabelOf(Setting setting) noexcept;
			//  行の項目の説明を返す。
			//! @param [in] setting 行の項目
			//! @return 説明（UTF-8）
			static const char* DescriptionOf(Setting setting) noexcept;
			//  スライダーの範囲と刻みを返す。
			//! @param [in] setting 行の項目
			//! @return 範囲と刻み
			static SliderRange RangeOf(Setting setting) noexcept;
			//  選択肢の字を並べて返す。
			//! @param [in] setting 行の項目
			//! @param [in] values  設定画面の中の値（解像度の選択肢を決めるのに使う）
			//! @return 選択肢の字（UTF-8）。左右で選ぶ行と入り切りの行の外は空
			static std::vector<std::string> ChoicesOf(Setting setting, const PendingValues& values);
			//  values の値が、選択肢の何番目かを返す。
			//! @param [in] setting 行の項目
			//! @param [in] values  調べる値
			//! @return 選択肢の番号。どれでもない時は -1（表示は TextOf）
			static int ChoiceOf(Setting setting, const PendingValues& values);
			//  行の右に出す値の字を返す。
			//! @param [in] setting 行の項目
			//! @param [in] values  出す値
			//! @return 値の字（UTF-8）
			static std::string TextOf(Setting setting, const PendingValues& values);
			//  スライダーで見せる値を返す。
			//! @param [in] setting 行の項目
			//! @param [in] values  読む値
			//! @return スライダーの値（マウス感度は倍率ではなく段）。スライダーの行でなければ0
			static float SliderValueOf(Setting setting, const PendingValues& values);
			//  スライダーの値を、右に出す字にする。
			//! @param [in] setting 行の項目
			//! @param [in] value   スライダーの値
			//! @return 値の字（UTF-8）
			static std::string FormatSliderValue(Setting setting, float value);
			//  行を変えられるかを返す。
			//! @param [in] setting 行の項目
			//! @param [in] values  設定画面の中の値
			//! @retval true  変えられる
			//! @retval false 変えられない（解像度はウィンドウの時だけ、フレームレートの上限は垂直同期がオフの時だけ変えられる）
			static bool IsEnabledFor(Setting setting, const PendingValues& values);
			//  今ゲームに反映している値を読む。
			//! @return 今ゲームに反映している値
			static PendingValues ReadApplied();

			//  適用していない変更があるかを返す。
			//! @retval true  適用していない変更がある（行ごとには IsChanged）
			//! @retval false 無い
			bool HasChanges() const;
			//  行の値を変えて、まだ適用していないかを返す。
			//! @param [in] setting 行の項目
			//! @retval true  変えて、まだ適用していない
			//! @retval false 反映している値と同じに見える
			bool IsChanged(Setting setting) const;
			//! 行を、今の設定画面の中の値で変えられるかを返す。
			//! @param [in] setting 行の項目
			//! @retval true  変えられる
			//! @retval false 変えられない
			bool IsEnabled(Setting setting) const { return IsEnabledFor(setting, m_pending); }

			//  今のタブの行の並びを返す。
			//! @return 行の項目の並び（上から順）
			const std::vector<Setting>& GetRows() const;
			//  選んでいる行の項目を返す。
			//! @return 選んでいる行の項目
			Setting GetSelectedSetting() const;
			//  タブを選び、1行目を選び直す。
			//! @param [in] tab タブの番号。範囲の外は反対の端から回る
			void SelectTab(int tab);
			//  行を選ぶ。
			//! @param [in] row     行の番号。範囲の外は端へ収める
			//! @param [in] instant trueなら、選び直しの動きを飛ばして、すぐその見た目にする
			void SelectRow(int row, bool instant);

			//  選択肢の番号で、設定画面の中の値を変える。
			//! @param [in] setting 行の項目
			//! @param [in] index   選択肢の番号
			void SetChoice(Setting setting, int index);
			//  スライダーの値で、設定画面の中の値を変える。
			//! @param [in] setting 行の項目
			//! @param [in] value   スライダーの値（刻みに合わせ、範囲に収める）
			void SetSliderValue(Setting setting, float value);
			//  左右の操作で値を変える。
			//! @param [in] setting   行の項目
			//! @param [in] direction 向き（-1 か 1）
			void Step(Setting setting, int direction);
			//  Enter・クリックで決めた時の動きをする（入り切りは切り替え、別の画面を開く行は開く）。
			//! @param [in] setting 行の項目
			void Activate(Setting setting);
			//  今のタブの値を、初めの値へ戻す（反映は適用の時）。
			void ResetTab();
			//  変えた値をまとめて反映し、保存する。
			void Apply();
			//  ESC で戻る。適用していない変更があれば、先に聞く。
			void RequestClose();
			//  設定画面を閉じる。
			void Close();
			//  「変更を適用しますか？」の答えで、適用するか捨てるかして閉じる。
			//! @param [in] apply trueなら適用する。falseなら捨てる
			void FinishLeaveConfirm(bool apply);

			//  画面モード・解像度を変える前の値を覚えて、確認を出す。
			void BeginDisplayChange();
			//  「このままにしますか」の答えで、そのままにするか元へ戻し、保存する。
			//! @param [in] keep trueならそのままにする。falseなら元へ戻す
			void FinishDisplayConfirm(bool keep);

			//  設定画面の入力を読む（確認の小窓を出していない時）。
			//! @param [in] deltaTime 前のフレームからの秒数（押し続けの間合いに使う）
			void HandleInput(float deltaTime);
			//  「このままにしますか」の入力を読む。
			void HandleConfirmInput();
			//  「変更を適用しますか？」の入力を読む。
			void HandleLeaveInput();
			//  決定の音を鳴らす（同じフレームには1回だけ）。
			void PlayConfirmSound();
			//  ESCで戻る時に、選択の音を鳴らす。
			void PlayBackSound();
			//  値を切り替えた時の音を鳴らす。
			void PlayChangeSound();
			//  確認の小窓の 2 つのボタンのうち、指している方を探す。
			//! @param [in] point 調べる位置（絵の座標）
			//! @return 左 0・右 1。どちらでもなければ -1
			static int HitTestConfirmButton(ImVec2 point);

			//  マウスの位置（窓の中の画素）を、絵の座標へ移す。
			//! @return マウスの位置（絵の座標）
			static ImVec2 MouseCanvasPosition();
			//  位置にあるタブを探す。
			//! @param [in] point 調べる位置（絵の座標）
			//! @return タブの番号。無ければ -1
			int HitTestTab(ImVec2 point) const;
			//  位置にある行を探す。
			//! @param [in] point 調べる位置（絵の座標）
			//! @return 行の番号。無ければ -1
			int HitTestRow(ImVec2 point) const;
			//  位置が「適用」の上かを調べる。
			//! @param [in] point 調べる位置（絵の座標）
			//! @retval true  「適用」の上
			//! @retval false 外
			static bool HitTestApply(ImVec2 point);
			//  行の中心の高さ（絵の座標）を返す。
			//! @param [in] row 行の番号
			//! @return 中心の高さ
			float GetRowCenterY(int row) const noexcept;
			//  タブの字の左端（絵の座標）を返す。
			//! @param [in] tab タブの番号
			//! @return 字の左端
			float GetTabLeft(int tab) const;
			//  タブの字の幅（絵の座標）を返す。
			//! @param [in] tab タブの番号
			//! @return 字の幅
			float GetTabWidth(int tab) const;

			//  タブと、タブを替えるキーと、その下の線を描く。
			//! @param [in,out] drawList 絵を足す描画の一覧
			//! @param [in]     layout   絵の座標を画面へ移す置き方
			//! @param [in]     opacity  不透明度
			void DrawTabs(ImDrawList& drawList, const CanvasLayout& layout, float opacity) const;
			//  行を1つ描く。
			//! @param [in,out] drawList 絵を足す描画の一覧
			//! @param [in]     layout   絵の座標を画面へ移す置き方
			//! @param [in]     row      行の番号
			//! @param [in]     opacity  不透明度
			void DrawRow(ImDrawList& drawList, const CanvasLayout& layout, int row, float opacity) const;
			//  下の線・選んだ項目の説明・キーの案内・「適用」を描く。
			//! @param [in,out] drawList           絵を足す描画の一覧
			//! @param [in]     layout             絵の座標を画面へ移す置き方
			//! @param [in]     opacity            不透明度
			//! @param [in]     descriptionOpacity 選んだ項目の説明の不透明度（タブを替えた時に、行と一緒に入れ替わる）
			void DrawFooter(ImDrawList& drawList, const CanvasLayout& layout, float opacity, float descriptionOpacity) const;
			//  確認の小窓（見出し・その下の字・左右のボタン）を描く。
			//! @param [in,out] drawList     絵を足す描画の一覧
			//! @param [in]     layout       絵の座標を画面へ移す置き方
			//! @param [in]     viewportMin  後ろを暗くする範囲の左上（画面の画素）
			//! @param [in]     viewportMax  後ろを暗くする範囲の右下（画面の画素）
			//! @param [in]     opacity      不透明度
			//! @param [in]     title        見出し
			//! @param [in]     detail       見出しの下の字
			//! @param [in]     leftText     左のボタンの字
			//! @param [in]     rightText    右のボタンの字
			//! @param [in]     leftSelected 左を選んでいるか
			void DrawConfirm(ImDrawList& drawList, const CanvasLayout& layout, ImVec2 viewportMin, ImVec2 viewportMax, float opacity,
				const char* title, const char* detail, const char* leftText, const char* rightText, bool leftSelected) const;
			//  吹き付けの帯を描く。
			//! @param [in,out] drawList   絵を足す描画の一覧
			//! @param [in]     layout     絵の座標を画面へ移す置き方
			//! @param [in]     left       帯の左端（絵の座標）
			//! @param [in]     right      帯の右端（絵の座標）
			//! @param [in]     centerY    帯の中心の高さ（絵の座標）
			//! @param [in]     halfHeight 帯の高さの半分（絵の座標）
			//! @param [in]     amount     伸び具合（0〜1。選んだ見た目への近さ）
			//! @param [in]     opacity    不透明度
			//! @param [in]     pulse      trueなら、かすかに明滅させる
			void DrawBand(ImDrawList& drawList, const CanvasLayout& layout, float left, float right, float centerY, float halfHeight,
				float amount, float opacity, bool pulse) const;

			//! 見出し・タブの字・吹き付けの帯の画像（Imageの順）。
			std::array<std::shared_ptr<Engine::Resource::TextureResource>, static_cast<std::size_t>(Image::Count)> m_images;
			BrightnessCalibration m_brightness;	//!< 明るさの調整画面
			bool m_isOpen = false;				//!< 設定画面を開いているか
			//! 明るさの調整画面を閉じたら、設定画面も閉じる（初めての起動の時）。
			bool m_closeWithBrightness = false;
			//! 明るさの調整画面だけを出す（初めての起動。設定画面の中身は、薄れていく間も描かない）。
			//! @detail 次に Open するまで保つ。
			bool m_brightnessOnly = false;
			int m_tab = 0;	//!< 選んでいるタブの番号
			int m_row = 0;	//!< 選んでいる行の番号
			//! タブごとの、選んだ見た目への近さ（0〜1。なめらかに動かす）。
			std::array<float, static_cast<std::size_t>(Tab::Count)> m_tabHighlight{};
			//! 行ごとの、選んだ見た目への近さ（0〜1。なめらかに動かす）。
			std::vector<float> m_rowHighlight;
			//! スライダーをドラッグしている行（していなければ -1）。
			int m_draggingRow = -1;
			KeyRepeat m_repeat;			//!< 左右キーを押し続けた時の間合い
			DisplayConfirm m_confirm;	//!< 「このままにしますか」の状態
			LeaveConfirm m_leave;		//!< 「変更を適用しますか？」の状態
			//! 「変更を適用しますか？」で適用した後、表示の確認に答えたら閉じる。
			bool m_closeAfterConfirm = false;
			//! このフレームに決定・戻る・切り替えの音を鳴らしたか（鳴らしたフレームは、選び直しの音を重ねない）。
			bool m_menuSoundPlayed = false;
			//! 設定画面の中で変えている値（開いた時に、今の値を写す）。
			PendingValues m_pending;
			//! 明滅に使う秒数。
			float m_seconds = 0.0f;
			//! 設定画面が出ている度合い（0〜1。開くと増え、閉じると減る）。
			float m_visibility = 0.0f;
			//! タブを替えてからの、行と説明の出方（0〜1）。
			float m_tabFade = 1.0f;
			//! 確認の小窓が出ている度合い（0〜1）。
			float m_dialogVisibility = 0.0f;
			//! 描く確認の小窓の中身（答えた後も、薄れきるまで保つ）。
			Dialog m_dialog = Dialog::None;
			bool m_dialogLeftSelected = false;	//!< 描く小窓で、左のボタンを選んでいるか（答えた後も保つ）
			int m_dialogSeconds = 0;			//!< 描く「このままにしますか」の、元へ戻すまでの秒数（切り上げ）
		};
	} // namespace UI
} // namespace Game
