//! @file OptionsScreen.cpp
//! @brief 設定画面OptionsScreenの実装

#include "OptionsScreen.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <iterator>

#include "../../Core/UserSettings/UserSettings.h"
#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Renderer/GraphicsSettings/GraphicsSettings.h"
#include "../../../Engine/Resource/Texture/TextureResource.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../../Engine/Utility/GameUI/GameUI.h"
#include "../MenuSounds/MenuSounds.h"

namespace Game {
	namespace UI {
		namespace {
			using Engine::GraphicsQuality;
			using Engine::GraphicsSettings;
			using Engine::GraphicsSettingsData;

			constexpr const char* ImageFolder = "Assets/Texture/Title/";	//!< 画像を置いたフォルダー
			//! 画像の名前（拡張子なし。Imageの順）。
			constexpr const char* ImageFiles[] = { "options_heading", "tab_graphics", "tab_display", "tab_controls", "tab_audio", "spray_band" };
			static_assert(std::size(ImageFiles) == 6, "Imageと画像の名前の数を合わせる");

			//--------------------------------------------------------------
			//! @name 置き方：見出しとタブ
			//! @detail 1280x720の絵の座標。
			//! 見出し「OPTIONS」（画像は2倍の大きさで、字の周りに24の余白がある）は、一時停止の「PAUSED」より小さく、左上に置く。
			//! タブの字の画像は3倍の大きさで、左に2の余白がある。
			//--------------------------------------------------------------
			//!@{

			constexpr float HeadingLeft = 70.0f;			//!< 見出しの左端
			constexpr float HeadingCenterY = 70.0f;			//!< 見出しの中心の高さ
			constexpr float HeadingDrawScale = 0.21f;		//!< 画像の1画素を、絵の何画素にするか
			constexpr float TabImageScale = 3.0f;			//!< タブの字の画像の大きさの倍率
			constexpr float TabDrawScale = 0.62f;			//!< 字の画像を、メニューの字の何倍で描くか
			constexpr float TabY = 160.0f;					//!< タブの中心の高さ
			constexpr float TabFirstLeft = 132.0f;			//!< 1つ目のタブの字の左端
			constexpr float TabGap = 60.0f;					//!< タブの字の間
			constexpr float TabBandPaddingX = 18.0f;		//!< タブの帯と当たり判定を、字の左右へはみ出させる量
			constexpr float TabBandHalfHeight = 26.0f;		//!< タブの帯の高さの半分
			constexpr float TabHitHalfHeight = 22.0f;		//!< タブの当たり判定の、中心からの上下の量
			constexpr float TabKeyFontSize = 18.0f;			//!< Q・E の字の大きさ
			constexpr float TabKeyGap = 34.0f;				//!< タブの端から、Q・E の字までの間
			constexpr float TabLineY = 194.0f;				//!< タブの下の線の高さ

			//!@}

			//--------------------------------------------------------------
			//! @name 置き方：行
			//! @detail 1280x720の絵の座標。
			//--------------------------------------------------------------
			//!@{

			constexpr float RowFirstY = 240.0f;				//!< 1行目の中心の高さ
			constexpr float RowSpacing = 50.0f;				//!< 行の中心の間
			constexpr float RowHitHalfHeight = 23.0f;		//!< 行の当たり判定の、中心からの上下の量
			constexpr float RowLeft = 104.0f;				//!< 行の帯・当たり判定・線の左端
			constexpr float RowRight = 1176.0f;				//!< 行の帯・当たり判定・線の右端
			//! 行の帯の高さの半分。
			//! @detail 画像の上下には飛沫のための余白があるので、帯そのものは約6割の高さ。
			constexpr float RowBandHalfHeight = 30.0f;
			constexpr float LabelX = 136.0f;				//!< 項目名と説明の左端
			constexpr float LabelFontSize = 24.0f;			//!< 項目名（と確認の小窓の見出し）の字の大きさ
			constexpr float ValueFontSize = 23.0f;			//!< 値（と「適用」・ボタン）の字の大きさ
			constexpr float ValueCenterX = 940.0f;			//!< 値の中心の横
			constexpr float ValueAreaLeft = 780.0f;			//!< ここより右のクリックで値を変える
			constexpr float ArrowOffset = 126.0f;			//!< 値の中心から、左右の矢印までの間
			constexpr float ArrowHalfSize = 7.0f;			//!< 矢印の大きさの半分
			constexpr float SliderLeft = 820.0f;			//!< スライダーの左端
			constexpr float SliderRight = 1040.0f;			//!< スライダーの右端
			constexpr float SliderValueX = 1098.0f;			//!< スライダーの値の字の中心の横
			constexpr float SliderTrackHeight = 4.0f;		//!< スライダーの線の太さ
			constexpr float SliderKnobRadius = 8.0f;		//!< スライダーのつまみの半径
			constexpr float SliderHitMargin = 14.0f;		//!< スライダーを掴める、左右の端からはみ出させる量

			//!@}

			//--------------------------------------------------------------
			//! @name 置き方：下の説明・キーの案内・「適用」
			//! @detail 1280x720の絵の座標。
			//--------------------------------------------------------------
			//!@{

			constexpr float FooterLineY = 600.0f;			//!< 下の線の高さ
			constexpr float DescriptionTop = 618.0f;		//!< 説明の上端
			constexpr float DescriptionFontSize = 21.0f;	//!< 説明（と確認の小窓の見出しの下の字）の字の大きさ
			constexpr float HintY = 684.0f;					//!< キーの案内の中心の高さ
			constexpr float HintFontSize = 18.0f;			//!< キーの案内の字の大きさ
			constexpr float HintCenterX = 640.0f;			//!< キーの案内の中心の横
			//! キーの案内。
			constexpr const char* HintText = "↑↓ 項目　　←→ 変更　　Q・E タブ　　F 適用　　R 既定に戻す　　Esc 戻る";
			//! 「適用」のボタンの幅の半分。
			//! @detail ボタンは説明の右に置き、右端を行の帯の右端にそろえる。変えた値がある時だけ帯を敷いて押せるように見せる。
			//! キーの案内の行に置くと、案内の一部に見えて気づきにくかったので、下の線のすぐ下へ上げた。
			constexpr float ApplyHalfWidth = 78.0f;
			constexpr float ApplyHalfHeight = 24.0f;					//!< 「適用」の当たり判定の高さの半分（帯の高さもこれを元にする）
			constexpr float ApplyCenterX = RowRight - ApplyHalfWidth;	//!< 「適用」の中心の横
			constexpr float ApplyCenterY = DescriptionTop + DescriptionFontSize * 0.5f; //!< 「適用」の中心の高さ。説明の 1 行目と高さをそろえる。
			//! 変えた値が無い時の「適用」の濃さ（押せない事は分かり、在る事にも気づける）。
			constexpr float ApplyIdleOpacity = 0.5f;
			constexpr const char* ApplyText = "適用";	//!< 「適用」の字
			//! 説明を折り返す右端（「適用」に掛からない所）。
			constexpr float DescriptionRight = ApplyCenterX - ApplyHalfWidth - 32.0f;
			constexpr float ChangedMarkX = 88.0f;			//!< 適用していない行の印（項目名の左、帯の外の小さな丸）の中心の横
			constexpr float ChangedMarkRadius = 4.5f;		//!< 適用していない行の印の半径

			//!@}

			//--------------------------------------------------------------
			//! @name 確認の小窓
			//! @detail 「このままにしますか」「変更を適用しますか」。置き方は1280x720の絵の座標。
			//--------------------------------------------------------------
			//!@{

			constexpr float ConfirmSeconds = 15.0f;		//!< 「このままにしますか」に答えないと元へ戻すまでの秒数
			constexpr const char* DisplayConfirmTitle = "この表示のままにしますか？";	//!< 表示の確認の見出し
			constexpr const char* DisplayConfirmKeep = "このままにする";		//!< 表示の確認の左のボタン
			constexpr const char* DisplayConfirmRevert = "元に戻す";			//!< 表示の確認の右のボタン
			constexpr const char* LeaveConfirmTitle = "変更を適用しますか？";	//!< 戻る時の確認の見出し
			constexpr const char* LeaveConfirmDetail = "Esc で設定へ戻る";		//!< 戻る時の確認の、見出しの下の字
			constexpr const char* LeaveConfirmApply = "適用する";			//!< 戻る時の確認の左のボタン
			constexpr const char* LeaveConfirmDiscard = "捨てる";			//!< 戻る時の確認の右のボタン
			constexpr float ConfirmHalfWidth = 280.0f;		//!< 小窓の幅の半分
			constexpr float ConfirmTop = 270.0f;			//!< 小窓の上端
			constexpr float ConfirmBottom = 460.0f;			//!< 小窓の下端
			constexpr float ConfirmTitleY = 318.0f;			//!< 見出しの中心の高さ
			constexpr float ConfirmCountY = 356.0f;			//!< 見出しの下の字の中心の高さ
			constexpr float ConfirmButtonY = 412.0f;		//!< ボタンの中心の高さ
			constexpr float ConfirmButtonOffset = 130.0f;	//!< 中央から、ボタンの中心までの左右の間
			constexpr float ConfirmButtonHalfWidth = 100.0f;	//!< ボタンの帯と当たり判定の幅の半分
			constexpr float ConfirmButtonHalfHeight = 24.0f;	//!< ボタンの当たり判定の高さの半分

			//!@}

			//--------------------------------------------------------------
			//! @name 動き
			//! @detail 開く・閉じる・小窓・タブの入れ替わりで薄れる秒数は、企画書「画面の切り替わり」。
			//--------------------------------------------------------------
			//!@{

			constexpr float OpenSeconds = 0.2f;			//!< 開く時に出きるまでの秒数
			constexpr float CloseSeconds = 0.22f;		//!< 閉じる時に薄れきるまでの秒数
			constexpr float DialogFadeSeconds = 0.15f;	//!< 確認の小窓が出る・薄れる秒数
			constexpr float TabFadeSeconds = 0.15f;		//!< タブを替えた時に、行と説明が入れ替わる秒数
			constexpr float VeilOpacity = 0.82f;		//!< 後ろの絵を暗くする黒の不透明度
			constexpr float HighlightSpeed = 22.0f;		//!< 選んだ見た目へ近づく速さ（MenuListと同じ決め方）
			constexpr float PulseHertz = 1.2f;			//!< 帯のかすかな明滅の速さ（1秒の回数）
			constexpr float PulseDepth = 0.12f;			//!< 帯の明滅で、一番暗い時に下げる不透明度
			//! 吹き付けの帯の画像の、左右の端のかすれの幅（画像の幅に対する割合）。
			//! @detail spray_band.png は 640x128 で、かすれは端から約 30 画素。
			constexpr float BandCapU = 0.075f;

			//!@}

			//! 吹き付けの帯・矢印・スライダー・印の色（琥珀色）。
			const ImVec4 BandColor(240.0f / 255.0f, 190.0f / 255.0f, 95.0f / 255.0f, 0.95f);
			//! 帯の無い時のタブ・項目名・ボタンの字の色。
			const ImVec4 UnselectedColor(186.0f / 255.0f, 193.0f / 255.0f, 198.0f / 255.0f, 0.92f);
			//! 帯の上の字の色（黒っぽいインクの色）。
			const ImVec4 SelectedColor(22.0f / 255.0f, 19.0f / 255.0f, 12.0f / 255.0f, 1.0f);
			//! 値・説明・小窓の見出しの字の色。
			const ImVec4 ValueColor(214.0f / 255.0f, 218.0f / 255.0f, 214.0f / 255.0f, 1.0f);
			//! スライダーの線の色。
			const ImVec4 TrackColor(90.0f / 255.0f, 96.0f / 255.0f, 100.0f / 255.0f, 1.0f);
			//! キーの案内・Q・E・押せない「適用」・小窓の見出しの下の字の色。
			const ImVec4 SubTextColor(150.0f / 255.0f, 158.0f / 255.0f, 164.0f / 255.0f, 1.0f);
			//! 区切りの線と小窓の枠の色。
			const ImVec4 LineColor(120.0f / 255.0f, 126.0f / 255.0f, 130.0f / 255.0f, 0.5f);
			//! 確認の小窓の地の色。
			const ImVec4 PanelColor(10.0f / 255.0f, 12.0f / 255.0f, 14.0f / 255.0f, 0.92f);
			//! 変えられない行と、端の選択肢の先の矢印に掛ける不透明度。
			constexpr float DisabledOpacity = 0.35f;

			//! 視野角の初めの値（R で戻す値）。
			constexpr float DefaultFieldOfView = 60.0f;

			//! マウス感度の段の最小。
			//! @detail マウス感度は、倍率をそのまま見せず、1〜10 の段で見せる（真ん中の 5 が倍率 1）。
			//! 1 段ごとに同じ割合で変わるよう、倍率は段の指数で決める（10 で感度の上限の倍率、1 で約 0.4 倍）。
			constexpr float SensitivityLevelMinimum = 1.0f;
			constexpr float SensitivityLevelMaximum = 10.0f;	//!< マウス感度の段の最大
			constexpr float SensitivityLevelMiddle = 5.0f;		//!< マウス感度の段の真ん中（倍率 1）

			//----------------------------------------------------------------------------
			//! マウス感度の段から、倍率を決める。
			//! @param [in] level マウス感度の段
			//! @return マウス感度の倍率
			//----------------------------------------------------------------------------
			float SensitivityFromLevel(float level) noexcept
			{
				const float exponent = (level - SensitivityLevelMiddle) / (SensitivityLevelMaximum - SensitivityLevelMiddle);
				return std::pow(UserSettings::MaximumMouseSensitivity, exponent);
			}

			//----------------------------------------------------------------------------
			//! マウス感度の倍率を、段にする（整数に丸める）。
			//! @param [in] sensitivity マウス感度の倍率
			//! @return マウス感度の段（1〜10）。倍率が0以下か数でなければ真ん中の段
			//----------------------------------------------------------------------------
			float SensitivityLevelOf(float sensitivity) noexcept
			{
				if (!(sensitivity > 0.0f)) {
					return SensitivityLevelMiddle;
				}
				const float level = SensitivityLevelMiddle +
					(SensitivityLevelMaximum - SensitivityLevelMiddle) * std::log(sensitivity) / std::log(UserSettings::MaximumMouseSensitivity);
				return std::clamp(std::round(level), SensitivityLevelMinimum, SensitivityLevelMaximum);
			}

			//! ウィンドウの大きさ（0×0で自動）。
			struct WindowSize {
				std::uint32_t Width = 0;	//!< 幅
				std::uint32_t Height = 0;	//!< 高さ
			};
			//----------------------------------------------------------------------------
			//! 解像度（ウィンドウの大きさ）の選択肢を並べる。
			//! @detail エディタの描画設定と同じ候補から、窓が乗っている画面に入る物だけ。先頭は「自動」（0×0）。
			//! current（設定画面の中の値）が候補に無ければ、後ろへ足す。
			//! @param [in] current 設定画面の中の大きさ
			//! @return 選択肢の大きさ
			//----------------------------------------------------------------------------
			std::vector<WindowSize> GetWindowSizes(WindowSize current)
			{
				static constexpr WindowSize Candidates[] = {
					{ 1280, 720 }, { 1440, 810 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3200, 1800 }, { 3840, 2160 },
				};
				std::uint32_t maxWidth = 0;
				std::uint32_t maxHeight = 0;
				const bool knowsMax = Engine::Application::GetMaxWindowedClientSize(maxWidth, maxHeight);
				std::vector<WindowSize> sizes;
				sizes.push_back({ 0, 0 });
				for (const WindowSize& candidate : Candidates) {
					if (!knowsMax || (candidate.Width <= maxWidth && candidate.Height <= maxHeight)) {
						sizes.push_back(candidate);
					}
				}
				if (std::none_of(sizes.begin(), sizes.end(), [&current](const WindowSize& size) {
					return size.Width == current.Width && size.Height == current.Height; })) {
					sizes.push_back(current);
				}
				return sizes;
			}

			//! フレームレートの上限の選択肢（0で無制限）。
			constexpr int FrameRateCaps[] = { 30, 60, 120, 144, 0 };
			//! 異方性フィルタリングの選択肢（1でオフ）。
			constexpr std::uint32_t AnisotropyLevels[] = { 1, 2, 4, 8, 16 };
			//! 画面モードの選択肢。
			constexpr Engine::DisplayMode DisplayModes[] = { Engine::DisplayMode::Windowed, Engine::DisplayMode::Borderless, Engine::DisplayMode::Fullscreen };
			//! 全体の品質・影の品質の選択肢（低・標準・高）。
			constexpr GraphicsQuality Qualities[] = { GraphicsQuality::Low, GraphicsQuality::Standard, GraphicsQuality::High };

			//----------------------------------------------------------------------------
			//! 描画の値が、どの段階（Qualities の何番目）と同じかを探す。
			//! @detail GraphicsSettings::Set と同じ決め方。
			//! @param [in] data 描画の値
			//! @return 段階の番号。どれとも違えば -1（カスタム）
			//----------------------------------------------------------------------------
			int FindQuality(const GraphicsSettingsData& data) noexcept
			{
				for (int i = 0; i < static_cast<int>(std::size(Qualities)); ++i) {
					if (data == GraphicsSettings::MakePreset(Qualities[i])) {
						return i;
					}
				}
				return -1;
			}

			//----------------------------------------------------------------------------
			//! 影の値だけを写す。
			//! @detail 影の品質は、影の値を段階（低・標準・高）の値からまとめて入れる。
			//! @param [in,out] target 写す先
			//! @param [in]     source 写す元（段階の値）
			//----------------------------------------------------------------------------
			void CopyShadowValues(GraphicsSettingsData& target, const GraphicsSettingsData& source) noexcept
			{
				target.ShadowMapSize = source.ShadowMapSize;
				target.ShadowFilterTaps = source.ShadowFilterTaps;
				target.ShadowFilterFadeDistance = source.ShadowFilterFadeDistance;
				target.LocalShadowMapSize = source.LocalShadowMapSize;
				target.LocalShadowFilterTaps = source.LocalShadowFilterTaps;
				target.MovingShadowDistance = source.MovingShadowDistance;
				target.MovingShadowOnlyOnScreen = source.MovingShadowOnlyOnScreen;
			}
			//----------------------------------------------------------------------------
			//! 影の値（CopyShadowValuesで写す物）が全部同じかを比べる。
			//! @param [in] a 比べる値
			//! @param [in] b 比べる値
			//! @retval true  影の値が全部同じ
			//! @retval false どれかが違う
			//----------------------------------------------------------------------------
			bool HasSameShadowValues(const GraphicsSettingsData& a, const GraphicsSettingsData& b) noexcept
			{
				return a.ShadowMapSize == b.ShadowMapSize && a.ShadowFilterTaps == b.ShadowFilterTaps &&
					a.ShadowFilterFadeDistance == b.ShadowFilterFadeDistance && a.LocalShadowMapSize == b.LocalShadowMapSize &&
					a.LocalShadowFilterTaps == b.LocalShadowFilterTaps && a.MovingShadowDistance == b.MovingShadowDistance &&
					a.MovingShadowOnlyOnScreen == b.MovingShadowOnlyOnScreen;
			}

			//----------------------------------------------------------------------------
			//! 2つの色の間を直線で補間する。
			//! @param [in] a 色（t が 0 の時）
			//! @param [in] b 色（t が 1 の時）
			//! @param [in] t 割合
			//! @return 補間した色
			//----------------------------------------------------------------------------
			ImVec4 Lerp(const ImVec4& a, const ImVec4& b, float t) noexcept
			{
				return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
			}

			//----------------------------------------------------------------------------
			//! メニューの太字で描いた時の字の大きさを測る。
			//! @param [in] size 字の大きさ（画面の画素）
			//! @param [in] text 字（UTF-8）
			//! @return 字の幅と高さ（画面の画素）。字体が無ければ0
			//----------------------------------------------------------------------------
			ImVec2 TextSize(float size, const char* text)
			{
				ImFont* font = Engine::GameUI::GetMenuFont();
				return font ? font->CalcTextSizeA(size, FLT_MAX, 0.0f, text) : ImVec2(0.0f, 0.0f);
			}

			//----------------------------------------------------------------------------
			//! メニューの太字で描く。
			//! @detail 左上を画面の画素にそろえる（半端な位置に置くと、字の画像が隣の画素へにじんで、ぼやけて見える）。
			//! @param [in,out] drawList  絵を足す描画の一覧
			//! @param [in]     fontSize  字の大きさ（画面の画素）
			//! @param [in]     position  字の左上（画面の画素）
			//! @param [in]     color     字の色
			//! @param [in]     text      字（UTF-8）
			//! @param [in]     wrapWidth 折り返す幅（0 で折り返さない）
			//----------------------------------------------------------------------------
			void AddMenuText(ImDrawList& drawList, float fontSize, ImVec2 position, ImU32 color, const char* text, float wrapWidth = 0.0f)
			{
				drawList.AddText(Engine::GameUI::GetMenuFont(), fontSize, ImVec2(std::round(position.x), std::round(position.y)), color, text,
					nullptr, wrapWidth);
			}

			//----------------------------------------------------------------------------
			//! 文字を置く。
			//! @param [in,out] drawList 絵を足す描画の一覧
			//! @param [in]     layout   絵の座標を画面へ移す置き方
			//! @param [in]     x        横の位置（絵の座標）
			//! @param [in]     y        字の中心の高さ（絵の座標）
			//! @param [in]     size     字の大きさ（絵の座標）
			//! @param [in]     color    字の色
			//! @param [in]     text     字（UTF-8）
			//! @param [in]     align    0 で左端、0.5 で中央を x に合わせる
			//----------------------------------------------------------------------------
			void PutText(ImDrawList& drawList, const CanvasLayout& layout, float x, float y, float size, ImU32 color, const char* text, float align)
			{
				const float fontSize = size * layout.Scale;
				const ImVec2 textSize = TextSize(fontSize, text);
				const ImVec2 position = layout.ToScreen(x, y);
				AddMenuText(drawList, fontSize, ImVec2(position.x - textSize.x * align, position.y - textSize.y * 0.5f), color, text);
			}

			//----------------------------------------------------------------------------
			//! 左右の矢印を描く。
			//! @param [in,out] drawList  絵を足す描画の一覧
			//! @param [in]     layout    絵の座標を画面へ移す置き方
			//! @param [in]     x         矢印の中心の横（絵の座標）
			//! @param [in]     y         矢印の中心の高さ（絵の座標）
			//! @param [in]     direction 向き（右向きなら 1、左向きなら -1）
			//! @param [in]     color     色
			//----------------------------------------------------------------------------
			void DrawArrow(ImDrawList& drawList, const CanvasLayout& layout, float x, float y, int direction, ImU32 color)
			{
				const float tip = static_cast<float>(direction) * ArrowHalfSize;
				drawList.AddTriangleFilled(layout.ToScreen(x + tip, y), layout.ToScreen(x - tip, y - ArrowHalfSize),
					layout.ToScreen(x - tip, y + ArrowHalfSize), color);
			}
		}

		//----------------------------------------------------------------------------
		//! 閉じた状態で作る。
		//----------------------------------------------------------------------------
		OptionsScreen::OptionsScreen() noexcept = default;
		//----------------------------------------------------------------------------
		//! 画像を手放す。
		//----------------------------------------------------------------------------
		OptionsScreen::~OptionsScreen() = default;

		//----------------------------------------------------------------------------
		//! 画像を読む（タブの名前・見出し・吹き付けの帯）。
		//! @detail 読めなかった画像は描かない。吹き付けの帯は、明るさの調整画面にも渡す。
		//! 画面に出す字が字体に入っているかも調べ、無い字があれば警告を出す。
		//----------------------------------------------------------------------------
		void OptionsScreen::Load()
		{
			for (std::size_t i = 0; i < m_images.size(); ++i) {
				m_images[i] = LoadOverlayTexture(std::string(ImageFolder) + ImageFiles[i] + ".png", "設定画面");
			}
			m_brightness.SetBandImage(m_images[static_cast<std::size_t>(Image::SprayBand)]);

			// 画面に出す字が、字体に入っているか（無い字は「?」になる）。メニューの太字は GetAllText の字だけを持つので、
			// 新しい字を出す時は、GetAllText へ入れる。
			if (const ImFont* font = Engine::GameUI::GetMenuFont()) {
				std::string text = GetAllText();
				for (const std::string& choice : ChoicesOf(Setting::Resolution, ReadApplied())) {
					text += choice;
				}
				const int missing = Engine::GameUI::CountMissingGlyphs(font, text.c_str());
				if (missing > 0) {
					Engine::LogWarning("設定画面の字のうち " + std::to_string(missing) + " 字が、字体に入っていません（「?」で出ます）。");
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 設定画面と明るさの調整画面に出す字を、全部つなげた物を返す。
		//! @detail Game が ImGuiSystem::Init へ渡し、メニューの太字はこの字だけを作る。初めて呼んだ時に一度だけつなげる。
		//----------------------------------------------------------------------------
		const char* OptionsScreen::GetAllText()
		{
			static const std::string text = [] {
				std::string all = HintText;
				for (const char* extra : { ApplyText, DisplayConfirmTitle, DisplayConfirmKeep, DisplayConfirmRevert, "秒で元に戻します",
					LeaveConfirmTitle, LeaveConfirmDetail, LeaveConfirmApply, LeaveConfirmDiscard, "カスタム", "調整する", "自動 ×°" }) {
					all += extra;
				}
				const PendingValues defaults{};
				for (int i = 0; i < static_cast<int>(Setting::Count); ++i) {
					const Setting setting = static_cast<Setting>(i);
					all += LabelOf(setting);
					all += DescriptionOf(setting);
					// 解像度の選択肢は画面の大きさで決まる（数字と「×」「自動」だけなので、上で足してある）。
					if (setting != Setting::Resolution) {
						for (const std::string& choice : ChoicesOf(setting, defaults)) {
							all += choice;
						}
					}
				}
				all += BrightnessCalibration::GetAllText();
				return all;
			}();
			return text.c_str();
		}

		//----------------------------------------------------------------------------
		//! 画像を手放し、閉じた状態にする。
		//! @detail 薄れている途中でも、出ている度合いを0にして、すぐ消す。
		//----------------------------------------------------------------------------
		void OptionsScreen::Unload() noexcept
		{
			for (auto& image : m_images) {
				image.reset();
			}
			m_brightness.SetBandImage(nullptr);
			m_isOpen = false;
			m_visibility = 0.0f;
			m_dialogVisibility = 0.0f;
		}

		//----------------------------------------------------------------------------
		//! 設定画面を開く（GRAPHICS の 1 行目を選ぶ）。
		//! @detail 今ゲームに反映している値を、設定画面の中の値へ写す。確認の小窓は閉じた状態から始める。
		//----------------------------------------------------------------------------
		void OptionsScreen::Open()
		{
			// 閉じて薄れている途中で開き直した時は、今の濃さから戻す。
			m_isOpen = true;
			m_closeWithBrightness = false;
			m_brightnessOnly = false;
			m_dialogVisibility = 0.0f;
			m_dialog = Dialog::None;
			m_confirm = DisplayConfirm{};
			m_leave = LeaveConfirm{};
			m_closeAfterConfirm = false;
			m_pending = ReadApplied();
			SelectTab(static_cast<int>(Tab::Graphics));
			m_tabFade = 1.0f;
			for (std::size_t i = 0; i < m_tabHighlight.size(); ++i) {
				m_tabHighlight[i] = static_cast<int>(i) == m_tab ? 1.0f : 0.0f;
			}
		}

		//----------------------------------------------------------------------------
		//! 初めての起動の、明るさの調整画面だけを開く。
		//! @detail 決めるか ESC で、設定画面を通らずに閉じる。設定画面の中身は描かない。
		//----------------------------------------------------------------------------
		void OptionsScreen::OpenFirstRunBrightness()
		{
			Open();
			m_closeWithBrightness = true;
			m_brightnessOnly = true;
			m_visibility = 1.0f;
			m_brightness.Open(BrightnessCalibration::Mode::FirstRun);
		}

		//----------------------------------------------------------------------------
		//! 設定（Settings/Game.json と Settings/Graphics.json）を保存する。
		//! @detail 自己検証・計測の時は保存しない（→ UserSettings::IsPersistent）。
		//----------------------------------------------------------------------------
		void OptionsScreen::SaveSettings()
		{
			if (!UserSettings::Instance().IsPersistent()) {
				return;
			}
			UserSettings::Instance().Save();
			GraphicsSettings::Instance().Save();
		}

		//----------------------------------------------------------------------------
		//! ESC で戻る。適用していない変更があれば、先に聞く。
		//! @detail 聞く時は、スライダーのドラッグと押し続けを止める。
		//----------------------------------------------------------------------------
		void OptionsScreen::RequestClose()
		{
			if (!HasChanges()) {
				Close();
				return;
			}
			m_leave = LeaveConfirm{};
			m_leave.IsActive = true;
			m_draggingRow = -1;
			m_repeat.Reset();
		}

		//----------------------------------------------------------------------------
		//! 設定画面を閉じる。
		//! @detail 閉じた後は、薄れきるまで描く。設定画面の中の値は、そのまま残す。
		//----------------------------------------------------------------------------
		void OptionsScreen::Close()
		{
			m_isOpen = false;
			m_leave = LeaveConfirm{};
			m_closeAfterConfirm = false;
			m_draggingRow = -1;
			m_repeat.Reset();
		}

		//----------------------------------------------------------------------------
		//! 「変更を適用しますか？」の答えで、適用するか捨てるかして閉じる。
		//! @detail 捨てる時は、設定画面の中の値を今ゲームに反映している値へ戻す。
		//----------------------------------------------------------------------------
		void OptionsScreen::FinishLeaveConfirm(bool apply)
		{
			m_leave = LeaveConfirm{};
			if (!apply) {
				m_pending = ReadApplied();
				Close();
				return;
			}
			// 適用で表示の確認が出た時は、答えてから閉じる。
			m_closeAfterConfirm = true;
			Apply();
			if (!m_confirm.IsActive) {
				Close();
			}
		}

		// ---------------------------------------------------------------------------------------------
		// 行の中身
		// ---------------------------------------------------------------------------------------------

		//----------------------------------------------------------------------------
		//! 今のタブの行の並びを返す。
		//! @detail 行の並べ方は、ここのRowsで決める（タブの順）。
		//----------------------------------------------------------------------------
		const std::vector<OptionsScreen::Setting>& OptionsScreen::GetRows() const
		{
			static const std::vector<Setting> Rows[] = {
				{ Setting::Quality, Setting::Texture, Setting::Shadow, Setting::AntiAliasing, Setting::AmbientOcclusion, Setting::Bloom, Setting::Anisotropy },
				{ Setting::DisplayMode, Setting::Resolution, Setting::VSync, Setting::FrameRateCap, Setting::Brightness, Setting::FieldOfView },
				{ Setting::MouseSensitivity, Setting::InvertMouseY },
				{ Setting::MasterVolume, Setting::AmbienceVolume, Setting::EffectsVolume },
			};
			static_assert(std::size(Rows) == static_cast<std::size_t>(Tab::Count), "タブと行の並びの数を合わせる");
			return Rows[std::clamp(m_tab, 0, static_cast<int>(Tab::Count) - 1)];
		}

		//----------------------------------------------------------------------------
		//! 選んでいる行の項目を返す。
		//----------------------------------------------------------------------------
		OptionsScreen::Setting OptionsScreen::GetSelectedSetting() const
		{
			const std::vector<Setting>& rows = GetRows();
			return rows[static_cast<std::size_t>(std::clamp(m_row, 0, static_cast<int>(rows.size()) - 1))];
		}

		//----------------------------------------------------------------------------
		//! 行の種類を返す。
		//! @detail 書いていない項目は、左右で選ぶ行。
		//----------------------------------------------------------------------------
		OptionsScreen::RowKind OptionsScreen::KindOf(Setting setting) noexcept
		{
			switch (setting) {
			case Setting::AmbientOcclusion:
			case Setting::Bloom:
			case Setting::VSync:
			case Setting::InvertMouseY:
				return RowKind::Toggle;
			case Setting::FieldOfView:
			case Setting::MouseSensitivity:
			case Setting::MasterVolume:
			case Setting::AmbienceVolume:
			case Setting::EffectsVolume:
				return RowKind::Slider;
			case Setting::Brightness:
				return RowKind::Open;
			default:
				return RowKind::Choice;
			}
		}

		//----------------------------------------------------------------------------
		//! 行の項目名を返す。
		//! @detail ここの字は、GetAllText がメニューの太字に作る字へ集める。
		//----------------------------------------------------------------------------
		const char* OptionsScreen::LabelOf(Setting setting) noexcept
		{
			switch (setting) {
			case Setting::Quality: return "全体の品質";
			case Setting::Texture: return "テクスチャの品質";
			case Setting::Shadow: return "影の品質";
			case Setting::AntiAliasing: return "アンチエイリアス";
			case Setting::AmbientOcclusion: return "アンビエントオクルージョン";
			case Setting::Bloom: return "ブルーム";
			case Setting::Anisotropy: return "異方性フィルタリング";
			case Setting::DisplayMode: return "画面モード";
			case Setting::Resolution: return "解像度";
			case Setting::VSync: return "垂直同期";
			case Setting::FrameRateCap: return "フレームレートの上限";
			case Setting::Brightness: return "明るさ";
			case Setting::FieldOfView: return "視野角";
			case Setting::MouseSensitivity: return "マウス感度";
			case Setting::InvertMouseY: return "上下反転";
			case Setting::MasterVolume: return "全体の音量";
			case Setting::AmbienceVolume: return "環境音の音量";
			case Setting::EffectsVolume: return "効果音の音量";
			default: return "";
			}
		}

		//----------------------------------------------------------------------------
		//! 行の項目の説明を返す（画面の下に出す）。
		//----------------------------------------------------------------------------
		const char* OptionsScreen::DescriptionOf(Setting setting) noexcept
		{
			switch (setting) {
			case Setting::Quality: return "画質に関わる設定を、まとめて切り替えます。個別の項目を変えると「カスタム」になります。";
			case Setting::Texture: return "物の表面の細かさです。下げると、近くで見た表面がぼやけますが、描画の負荷が少し下がります。";
			case Setting::Shadow: return "影の細かさと、縁のなめらかさです。下げると動作が軽くなりますが、影の縁が粗くなります。";
			case Setting::AntiAliasing: return "物の縁のギザギザを抑えます。FXAA は軽いものの少しぼやけます。MSAA はきれいですが、数値が大きいほど重くなります。";
			case Setting::AmbientOcclusion: return "部屋の隅や物の足元に陰を落とし、立体感を出します。";
			case Setting::Bloom: return "照明や光る物のまわりに、光のにじみを加えます。";
			case Setting::Anisotropy: return "斜めから見た床や壁の模様を、遠くまでくっきり表示します。";
			case Setting::DisplayMode: return "画面の表示方法です。仮想フルスクリーンはほかの画面へすぐ切り替えられ、フルスクリーンは画面を占有します。";
			case Setting::Resolution: return "ウィンドウの大きさです。画面モードが「ウィンドウ」の時に変更できます。";
			case Setting::VSync: return "画面の更新に合わせて表示し、映像のずれ（ティアリング）を防ぎます。";
			case Setting::FrameRateCap: return "1 秒間に表示するフレーム数の上限です。垂直同期がオフの時に変更できます。";
			case Setting::Brightness: return "明るさの調整画面を開きます。お使いの画面に合わせて、暗い場所の見え方を調整できます。";
			case Setting::FieldOfView: return "画面に映る範囲の広さ（縦の視野角）です。構えた時も、同じ割合で狭くなります。";
			case Setting::MouseSensitivity: return "マウスで視点を動かす速さです。";
			case Setting::InvertMouseY: return "オンにすると、マウスを上に動かした時に視点が下を向きます。";
			case Setting::MasterVolume: return "ゲーム全体の音量です。";
			case Setting::AmbienceVolume: return "施設の環境音や BGM の音量です。";
			case Setting::EffectsVolume: return "足音や銃声、メニューの音など、効果音の音量です。";
			default: return "";
			}
		}

		//----------------------------------------------------------------------------
		//! スライダーの範囲と刻みを返す。
		//! @detail 視野角はUserSettingsの範囲、マウス感度は倍率ではなく段の範囲。書いていない項目（音量）は0〜1。
		//----------------------------------------------------------------------------
		OptionsScreen::SliderRange OptionsScreen::RangeOf(Setting setting) noexcept
		{
			switch (setting) {
			case Setting::FieldOfView: return { UserSettings::MinimumFieldOfView, UserSettings::MaximumFieldOfView, 1.0f };
			case Setting::MouseSensitivity: return { SensitivityLevelMinimum, SensitivityLevelMaximum, 1.0f };	// 倍率ではなく段
			default: return { 0.0f, 1.0f, 0.05f };
			}
		}

		//----------------------------------------------------------------------------
		//! 選択肢の字を並べて返す。
		//! @detail 入り切りの行は「オフ」「オン」。解像度は、窓が乗っている画面に入る大きさから作る。
		//----------------------------------------------------------------------------
		std::vector<std::string> OptionsScreen::ChoicesOf(Setting setting, const PendingValues& values)
		{
			switch (KindOf(setting)) {
			case RowKind::Toggle:
				return { "オフ", "オン" };
			case RowKind::Choice:
				break;
			default:
				return {};
			}
			switch (setting) {
			case Setting::Quality: return { "低", "標準", "高" };
			case Setting::Texture: return { "低", "中", "高" };
			case Setting::Shadow: return { "低", "中", "高" };
			case Setting::AntiAliasing: return { "なし", "FXAA", "MSAA 2x", "MSAA 4x", "MSAA 8x" };
			case Setting::Anisotropy: return { "オフ", "2x", "4x", "8x", "16x" };
			case Setting::DisplayMode: return { "ウィンドウ", "仮想フルスクリーン", "フルスクリーン" };
			case Setting::Resolution: {
				std::vector<std::string> labels;
				for (const WindowSize& size : GetWindowSizes({ values.WindowWidth, values.WindowHeight })) {
					char label[32];
					if (size.Width == 0) {
						std::snprintf(label, sizeof(label), "自動");
					}
					else {
						std::snprintf(label, sizeof(label), "%u × %u", size.Width, size.Height);
					}
					labels.emplace_back(label);
				}
				return labels;
			}
			case Setting::FrameRateCap: return { "30", "60", "120", "144", "無制限" };
			default: return {};
			}
		}

		//----------------------------------------------------------------------------
		//! values の値が、選択肢の何番目かを返す。
		//! @detail 全体の品質・影の品質は、段階の値と全部同じ時だけ、その段階の番号になる。
		//----------------------------------------------------------------------------
		int OptionsScreen::ChoiceOf(Setting setting, const PendingValues& values)
		{
			const GraphicsSettingsData& data = values.Graphics;
			switch (setting) {
			case Setting::Quality:
				return FindQuality(data);
			case Setting::Texture:
				return static_cast<int>(data.Texture);
			case Setting::Shadow:
				for (int i = 0; i < static_cast<int>(std::size(Qualities)); ++i) {
					if (HasSameShadowValues(data, GraphicsSettings::MakePreset(Qualities[i]))) {
						return i;
					}
				}
				return -1;
			case Setting::AntiAliasing:
				if (data.AntiAliasing == Engine::AntiAliasingMode::Off) {
					return 0;
				}
				if (data.AntiAliasing == Engine::AntiAliasingMode::Fxaa) {
					return 1;
				}
				return data.MsaaSamples >= 8 ? 4 : data.MsaaSamples >= 4 ? 3 : 2;
			case Setting::AmbientOcclusion:
				return data.AmbientOcclusionEnabled ? 1 : 0;
			case Setting::Bloom:
				return data.BloomEnabled ? 1 : 0;
			case Setting::Anisotropy:
				for (int i = 0; i < static_cast<int>(std::size(AnisotropyLevels)); ++i) {
					if (data.Anisotropy == AnisotropyLevels[i]) {
						return i;
					}
				}
				return -1;
			case Setting::DisplayMode:
				for (int i = 0; i < static_cast<int>(std::size(DisplayModes)); ++i) {
					if (values.Mode == DisplayModes[i]) {
						return i;
					}
				}
				return -1;
			case Setting::Resolution: {
				const std::vector<WindowSize> sizes = GetWindowSizes({ values.WindowWidth, values.WindowHeight });
				for (int i = 0; i < static_cast<int>(sizes.size()); ++i) {
					if (sizes[static_cast<std::size_t>(i)].Width == values.WindowWidth &&
						sizes[static_cast<std::size_t>(i)].Height == values.WindowHeight) {
						return i;
					}
				}
				return -1;
			}
			case Setting::VSync:
				return values.VSyncEnabled ? 1 : 0;
			case Setting::FrameRateCap:
				for (int i = 0; i < static_cast<int>(std::size(FrameRateCaps)); ++i) {
					if (values.FrameRateCap == FrameRateCaps[i]) {
						return i;
					}
				}
				return -1;
			case Setting::InvertMouseY:
				return values.User.InvertMouseY ? 1 : 0;
			default:
				return -1;
			}
		}

		//----------------------------------------------------------------------------
		//! 行の右に出す値の字を返す。
		//! @detail どの選択肢とも違う値は「カスタム」（フレームレートの上限だけは数字）。別の画面を開く行は「調整する」。
		//----------------------------------------------------------------------------
		std::string OptionsScreen::TextOf(Setting setting, const PendingValues& values)
		{
			switch (KindOf(setting)) {
			case RowKind::Slider:
				return FormatSliderValue(setting, SliderValueOf(setting, values));
			case RowKind::Open:
				return "調整する";
			default:
				break;
			}
			const int current = ChoiceOf(setting, values);
			const std::vector<std::string> choices = ChoicesOf(setting, values);
			if (current >= 0 && current < static_cast<int>(choices.size())) {
				return choices[static_cast<std::size_t>(current)];
			}
			// どの選択肢とも違う値（ファイルへ手で書いた値など）。
			if (setting == Setting::FrameRateCap) {
				return std::to_string(values.FrameRateCap);
			}
			return "カスタム";
		}

		//----------------------------------------------------------------------------
		//! スライダーで見せる値を返す。
		//----------------------------------------------------------------------------
		float OptionsScreen::SliderValueOf(Setting setting, const PendingValues& values)
		{
			switch (setting) {
			case Setting::FieldOfView: return values.User.FieldOfView;
			case Setting::MouseSensitivity: return SensitivityLevelOf(values.User.MouseSensitivity);
			case Setting::MasterVolume: return values.User.MasterVolume;
			case Setting::AmbienceVolume: return values.User.AmbienceVolume;
			case Setting::EffectsVolume: return values.User.EffectsVolume;
			default: return 0.0f;
			}
		}

		//----------------------------------------------------------------------------
		//! スライダーの値を、右に出す字にする。
		//! @detail 視野角は「度」を付け、マウス感度は段のまま、音量は百分率の整数にする。
		//----------------------------------------------------------------------------
		std::string OptionsScreen::FormatSliderValue(Setting setting, float value)
		{
			char text[16];
			switch (setting) {
			case Setting::FieldOfView:
				std::snprintf(text, sizeof(text), "%.0f°", value);
				break;
			case Setting::MouseSensitivity:
				std::snprintf(text, sizeof(text), "%.0f", value);
				break;
			default:
				std::snprintf(text, sizeof(text), "%.0f", value * 100.0f);
				break;
			}
			return text;
		}

		//----------------------------------------------------------------------------
		//! 行を変えられるかを返す。
		//! @detail 解像度はウィンドウの時だけ、フレームレートの上限は垂直同期がオフの時だけ変えられる。
		//----------------------------------------------------------------------------
		bool OptionsScreen::IsEnabledFor(Setting setting, const PendingValues& values)
		{
			switch (setting) {
			case Setting::Resolution: return values.Mode == Engine::DisplayMode::Windowed;
			case Setting::FrameRateCap: return !values.VSyncEnabled;
			default: return true;
			}
		}

		//----------------------------------------------------------------------------
		//! 今ゲームに反映している値を読む。
		//! @detail GraphicsSettingsとUserSettingsから集める。
		//----------------------------------------------------------------------------
		OptionsScreen::PendingValues OptionsScreen::ReadApplied()
		{
			const GraphicsSettings& graphics = GraphicsSettings::Instance();
			PendingValues values;
			values.Graphics = graphics.Get();
			values.Mode = graphics.GetDisplayMode();
			values.WindowWidth = graphics.GetWindowWidth();
			values.WindowHeight = graphics.GetWindowHeight();
			values.VSyncEnabled = graphics.IsVSyncEnabled();
			values.FrameRateCap = graphics.GetFrameRateCap();
			values.User = UserSettings::Instance().Get();
			return values;
		}

		//----------------------------------------------------------------------------
		//! 適用していない変更があるかを返す。
		//! @detail 設定画面の中の値と、今ゲームに反映している値を、全部比べる。
		//----------------------------------------------------------------------------
		bool OptionsScreen::HasChanges() const
		{
			return !(m_pending == ReadApplied());
		}

		//----------------------------------------------------------------------------
		//! 行の値を変えて、まだ適用していないかを返す。
		//! @detail 明るさは値、スライダーは見せる値、ほかは出す字で比べる。
		//----------------------------------------------------------------------------
		bool OptionsScreen::IsChanged(Setting setting) const
		{
			const PendingValues applied = ReadApplied();
			switch (KindOf(setting)) {
			case RowKind::Open:
				return m_pending.User.Brightness != applied.User.Brightness;
			case RowKind::Slider:
				return SliderValueOf(setting, m_pending) != SliderValueOf(setting, applied);
			default:
				// 出す字が変わった行（全体の品質がカスタムのまま中身だけ違う時は、変えた下の行に印が付く）。
				return TextOf(setting, m_pending) != TextOf(setting, applied);
			}
		}

		// ---------------------------------------------------------------------------------------------
		// 値を変える
		// ---------------------------------------------------------------------------------------------

		//----------------------------------------------------------------------------
		//! 選択肢の番号で、設定画面の中の値を変える。
		//! @detail 全体の品質は段階の値をまとめて入れ、影の品質は影の値だけを入れる。範囲の外の番号は、何もしないか端へ収める。
		//----------------------------------------------------------------------------
		void OptionsScreen::SetChoice(Setting setting, int index)
		{
			GraphicsSettingsData& data = m_pending.Graphics;
			const std::size_t at = static_cast<std::size_t>((std::max)(index, 0));
			switch (setting) {
			case Setting::Quality:
				if (at < std::size(Qualities)) {
					data = GraphicsSettings::MakePreset(Qualities[at]);
				}
				return;
			case Setting::Texture:
				data.Texture = static_cast<Engine::TextureQuality>(std::clamp(index, 0, 2));
				return;
			case Setting::Shadow:
				if (at < std::size(Qualities)) {
					CopyShadowValues(data, GraphicsSettings::MakePreset(Qualities[at]));
				}
				return;
			case Setting::AntiAliasing:
				if (index <= 0) {
					data.AntiAliasing = Engine::AntiAliasingMode::Off;
				}
				else if (index == 1) {
					data.AntiAliasing = Engine::AntiAliasingMode::Fxaa;
				}
				else {
					data.AntiAliasing = Engine::AntiAliasingMode::Msaa;
					data.MsaaSamples = index >= 4 ? 8u : index == 3 ? 4u : 2u;
				}
				return;
			case Setting::AmbientOcclusion:
				data.AmbientOcclusionEnabled = index == 1;
				return;
			case Setting::Bloom:
				data.BloomEnabled = index == 1;
				return;
			case Setting::Anisotropy:
				if (at < std::size(AnisotropyLevels)) {
					data.Anisotropy = AnisotropyLevels[at];
				}
				return;
			case Setting::DisplayMode:
				if (at < std::size(DisplayModes)) {
					m_pending.Mode = DisplayModes[at];
				}
				return;
			case Setting::Resolution: {
				const std::vector<WindowSize> sizes = GetWindowSizes({ m_pending.WindowWidth, m_pending.WindowHeight });
				if (at < sizes.size()) {
					m_pending.WindowWidth = sizes[at].Width;
					m_pending.WindowHeight = sizes[at].Height;
				}
				return;
			}
			case Setting::VSync:
				m_pending.VSyncEnabled = index == 1;
				return;
			case Setting::FrameRateCap:
				if (at < std::size(FrameRateCaps)) {
					m_pending.FrameRateCap = FrameRateCaps[at];
				}
				return;
			case Setting::InvertMouseY:
				m_pending.User.InvertMouseY = index == 1;
				return;
			default:
				return;
			}
		}

		//----------------------------------------------------------------------------
		//! スライダーの値で、設定画面の中の値を変える。
		//! @detail マウス感度は、段から倍率へ直して入れる。
		//----------------------------------------------------------------------------
		void OptionsScreen::SetSliderValue(Setting setting, float value)
		{
			const SliderRange range = RangeOf(setting);
			// 刻みに合わせる（キーで動かした時に、0.30000001 のような半端を残さない）。
			value = std::round(value / range.Step) * range.Step;
			value = std::clamp(value, range.Minimum, range.Maximum);
			UserSettingsData& user = m_pending.User;
			switch (setting) {
			case Setting::FieldOfView: user.FieldOfView = value; break;
			case Setting::MouseSensitivity: user.MouseSensitivity = SensitivityFromLevel(value); break;
			case Setting::MasterVolume: user.MasterVolume = value; break;
			case Setting::AmbienceVolume: user.AmbienceVolume = value; break;
			case Setting::EffectsVolume: user.EffectsVolume = value; break;
			default: return;
			}
		}

		//----------------------------------------------------------------------------
		//! 左右の操作で値を変える。
		//! @detail 変えられない行と、向きが0の時は何もしない。
		//----------------------------------------------------------------------------
		void OptionsScreen::Step(Setting setting, int direction)
		{
			if (direction == 0 || !IsEnabled(setting)) {
				return;
			}
			// 値が変わった時だけ、切り替えの音を鳴らす（端で止まった時は鳴らさない）。
			switch (KindOf(setting)) {
			case RowKind::Toggle:
				// 入り切りは、左右どちらでも切り替える。
				SetChoice(setting, ChoiceOf(setting, m_pending) == 1 ? 0 : 1);
				PlayChangeSound();
				return;
			case RowKind::Slider: {
				const float previous = SliderValueOf(setting, m_pending);
				SetSliderValue(setting, previous + RangeOf(setting).Step * static_cast<float>(direction));
				if (SliderValueOf(setting, m_pending) != previous) {
					PlayChangeSound();
				}
				return;
			}
			case RowKind::Choice: {
				const int count = static_cast<int>(ChoicesOf(setting, m_pending).size());
				int current = ChoiceOf(setting, m_pending);
				// どの選択肢とも違う時（「カスタム」）は、一番後ろの選択肢の後ろにいるものとして動かす。
				if (current < 0) {
					current = count;
				}
				const int next = current + (direction < 0 ? -1 : 1);
				if (next >= 0 && next < count) {
					const int previous = ChoiceOf(setting, m_pending);
					SetChoice(setting, next);
					if (ChoiceOf(setting, m_pending) != previous) {
						PlayChangeSound();
					}
				}
				return;
			}
			default:
				return;
			}
		}

		//----------------------------------------------------------------------------
		//! Enter・クリックで決めた時の動きをする（入り切りは切り替え、別の画面を開く行は開く）。
		//! @detail 変えられない行とスライダーの行では何もしない。
		//----------------------------------------------------------------------------
		void OptionsScreen::Activate(Setting setting)
		{
			if (!IsEnabled(setting)) {
				return;
			}
			switch (KindOf(setting)) {
			case RowKind::Toggle:
				Step(setting, 1);
				return;
			case RowKind::Choice: {
				// Enter では、次の選択肢へ回す（最後の次は最初）。
				const int count = static_cast<int>(ChoicesOf(setting, m_pending).size());
				if (count > 0) {
					const int previous = ChoiceOf(setting, m_pending);
					SetChoice(setting, (previous + 1 + count) % count);
					if (ChoiceOf(setting, m_pending) != previous) {
						PlayChangeSound();
					}
				}
				return;
			}
			case RowKind::Open:
				if (setting == Setting::Brightness) {
					PlayConfirmSound();
					m_repeat.Reset();
					m_brightness.Open(BrightnessCalibration::Mode::FromOptions);
				}
				return;
			default:
				return;
			}
		}

		//----------------------------------------------------------------------------
		//! 今のタブの値を、初めの値へ戻す（反映は適用の時）。
		//! @detail GRAPHICS は標準の段階へ戻す。画面モード・解像度・垂直同期・フレームレートの上限はここに書いた値、
		//! 視野角は DefaultFieldOfView、明るさ・マウス・音量は UserSettingsData の初めの値へ戻す。
		//----------------------------------------------------------------------------
		void OptionsScreen::ResetTab()
		{
			// 設定画面の中の値だけを戻す（反映は適用の時）。
			const UserSettingsData defaults;
			UserSettingsData& user = m_pending.User;
			switch (static_cast<Tab>(m_tab)) {
			case Tab::Graphics:
				m_pending.Graphics = GraphicsSettings::MakePreset(GraphicsQuality::Standard);
				return;
			case Tab::Display:
				m_pending.Mode = Engine::DisplayMode::Borderless;
				m_pending.WindowWidth = 0;
				m_pending.WindowHeight = 0;
				m_pending.VSyncEnabled = true;
				m_pending.FrameRateCap = 0;
				user.Brightness = defaults.Brightness;
				user.FieldOfView = DefaultFieldOfView;
				return;
			case Tab::Controls:
				user.MouseSensitivity = defaults.MouseSensitivity;
				user.InvertMouseY = defaults.InvertMouseY;
				return;
			case Tab::Audio:
				user.MasterVolume = defaults.MasterVolume;
				user.AmbienceVolume = defaults.AmbienceVolume;
				user.EffectsVolume = defaults.EffectsVolume;
				return;
			default:
				return;
			}
		}

		//----------------------------------------------------------------------------
		//! 変えた値をまとめて反映し、保存する。
		//! @detail 描画設定は GraphicsSettings、それ以外は UserSettings へ反映する。変えた値が無ければ何もしない。
		//! 画面モード・解像度が変わった時は、確認を出し、答えてから保存する。
		//----------------------------------------------------------------------------
		void OptionsScreen::Apply()
		{
			if (!HasChanges()) {
				return;
			}
			PlayConfirmSound();
			GraphicsSettings& graphics = GraphicsSettings::Instance();
			// 描画の値。どれかの段階と同じなら、その段階になる（GraphicsSettings::Set が決める）。
			graphics.Set(m_pending.Graphics);
			graphics.SetFrameRate(m_pending.VSyncEnabled, m_pending.FrameRateCap);
			graphics.ApplyFrameRateLimit();
			UserSettingsData user = m_pending.User;
			// 明るさの調整を済ませたかは、設定画面では変えない。
			user.BrightnessCalibrated = UserSettings::Instance().Get().BrightnessCalibrated;
			UserSettings::Instance().Set(user);

			const bool displayChanged = m_pending.Mode != graphics.GetDisplayMode() ||
				m_pending.WindowWidth != graphics.GetWindowWidth() || m_pending.WindowHeight != graphics.GetWindowHeight();
			if (displayChanged) {
				// 前の出し方と大きさを覚えてから変える（次のフレームの初めに Game が窓へ合わせる）。
				BeginDisplayChange();
				graphics.SetDisplayMode(m_pending.Mode);
				graphics.SetWindowSize(m_pending.WindowWidth, m_pending.WindowHeight);
			}
			// 収めた後の値を、設定画面の中の値にする（範囲の外の値は、適用で収まる）。
			m_pending = ReadApplied();
			if (!displayChanged) {
				SaveSettings();
			}
		}

		//----------------------------------------------------------------------------
		//! 画面モード・解像度を変える前の値を覚えて、確認を出す。
		//! @detail 既に確認を出している時は、初めに覚えた値のままにする。初めは「元に戻す」を選んでおく。
		//----------------------------------------------------------------------------
		void OptionsScreen::BeginDisplayChange()
		{
			if (m_confirm.IsActive) {
				return;
			}
			const GraphicsSettings& graphics = GraphicsSettings::Instance();
			m_confirm.IsActive = true;
			m_confirm.RemainingSeconds = ConfirmSeconds;
			m_confirm.KeepSelected = false;
			m_confirm.PreviousMode = graphics.GetDisplayMode();
			m_confirm.PreviousWidth = graphics.GetWindowWidth();
			m_confirm.PreviousHeight = graphics.GetWindowHeight();
			m_draggingRow = -1;
			m_repeat.Reset();
		}

		//----------------------------------------------------------------------------
		//! 「このままにしますか」の答えで、そのままにするか元へ戻し、保存する。
		//! @detail 「変更を適用しますか？」から適用していた時は、答えた後に閉じる。
		//----------------------------------------------------------------------------
		void OptionsScreen::FinishDisplayConfirm(bool keep)
		{
			if (!keep) {
				GraphicsSettings& graphics = GraphicsSettings::Instance();
				graphics.SetDisplayMode(m_confirm.PreviousMode);
				graphics.SetWindowSize(m_confirm.PreviousWidth, m_confirm.PreviousHeight);
				m_pending.Mode = graphics.GetDisplayMode();
				m_pending.WindowWidth = graphics.GetWindowWidth();
				m_pending.WindowHeight = graphics.GetWindowHeight();
			}
			m_confirm.IsActive = false;
			// 答えた後の出し方で、ほかの適用した値と一緒に保存する。
			SaveSettings();
			if (m_closeAfterConfirm) {
				Close();
			}
		}

		// ---------------------------------------------------------------------------------------------
		// 入力と動き
		// ---------------------------------------------------------------------------------------------

		//----------------------------------------------------------------------------
		//! タブを選び、1行目を選び直す。
		//! @detail スライダーのドラッグと押し続けを止め、行と説明をふわっと入れ替える。
		//----------------------------------------------------------------------------
		void OptionsScreen::SelectTab(int tab)
		{
			const int count = static_cast<int>(Tab::Count);
			m_tab = ((tab % count) + count) % count;
			m_rowHighlight.assign(GetRows().size(), 0.0f);
			m_draggingRow = -1;
			m_repeat.Reset();
			SelectRow(0, true);
			// 行と説明を、ふわっと入れ替える。
			m_tabFade = 0.0f;
		}

		//----------------------------------------------------------------------------
		//! 行を選ぶ。
		//! @detail 選びが変わっても音は鳴らさない（音はUpdateで、入力の前と比べて鳴らす）。
		//----------------------------------------------------------------------------
		void OptionsScreen::SelectRow(int row, bool instant)
		{
			const int count = static_cast<int>(GetRows().size());
			m_row = std::clamp(row, 0, (std::max)(count - 1, 0));
			if (instant) {
				for (std::size_t i = 0; i < m_rowHighlight.size(); ++i) {
					m_rowHighlight[i] = static_cast<int>(i) == m_row ? 1.0f : 0.0f;
				}
			}
		}

		//----------------------------------------------------------------------------
		//! マウスの位置（窓の中の画素）を、絵の座標へ移す。
		//----------------------------------------------------------------------------
		ImVec2 OptionsScreen::MouseCanvasPosition()
		{
			const Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			return ComputeWindowLayout().ToCanvas(static_cast<float>(input.GetMouseX()), static_cast<float>(input.GetMouseY()));
		}

		//----------------------------------------------------------------------------
		//! 行の中心の高さ（絵の座標）を返す。
		//----------------------------------------------------------------------------
		float OptionsScreen::GetRowCenterY(int row) const noexcept
		{
			return RowFirstY + RowSpacing * static_cast<float>(row);
		}

		//----------------------------------------------------------------------------
		//! タブの字の幅（絵の座標）を返す。
		//! @detail 字の画像が無い時は、決まった幅にする。
		//----------------------------------------------------------------------------
		float OptionsScreen::GetTabWidth(int tab) const
		{
			const auto& image = m_images[static_cast<std::size_t>(Image::TabGraphics) + static_cast<std::size_t>(tab)];
			return image ? static_cast<float>(image->GetWidth()) / TabImageScale * TabDrawScale : 100.0f;
		}

		//----------------------------------------------------------------------------
		//! タブの字の左端（絵の座標）を返す。
		//! @detail 前のタブの幅と間を、1つ目のタブの左端から足していく。
		//----------------------------------------------------------------------------
		float OptionsScreen::GetTabLeft(int tab) const
		{
			float left = TabFirstLeft;
			for (int i = 0; i < tab; ++i) {
				left += GetTabWidth(i) + TabGap;
			}
			return left;
		}

		//----------------------------------------------------------------------------
		//! 位置にあるタブを探す。
		//! @detail 帯と同じだけ、字の左右へ広く見る。
		//----------------------------------------------------------------------------
		int OptionsScreen::HitTestTab(ImVec2 point) const
		{
			if (std::abs(point.y - TabY) > TabHitHalfHeight) {
				return -1;
			}
			for (int i = 0; i < static_cast<int>(Tab::Count); ++i) {
				const float left = GetTabLeft(i);
				if (point.x >= left - TabBandPaddingX && point.x <= left + GetTabWidth(i) + TabBandPaddingX) {
					return i;
				}
			}
			return -1;
		}

		//----------------------------------------------------------------------------
		//! 位置にある行を探す。
		//! @detail 横は行の帯の左端から右端まで。
		//----------------------------------------------------------------------------
		int OptionsScreen::HitTestRow(ImVec2 point) const
		{
			if (point.x < RowLeft || point.x > RowRight) {
				return -1;
			}
			for (int i = 0; i < static_cast<int>(GetRows().size()); ++i) {
				if (std::abs(point.y - GetRowCenterY(i)) <= RowHitHalfHeight) {
					return i;
				}
			}
			return -1;
		}

		//----------------------------------------------------------------------------
		//! 設定画面が出ている度合いを返す。
		//! @detail 出ている度合いを、終わりほどゆっくりになるよう曲げる（1 - (1 - v)^2）。
		//----------------------------------------------------------------------------
		float OptionsScreen::GetVisibility() const noexcept
		{
			return 1.0f - (1.0f - m_visibility) * (1.0f - m_visibility);
		}

		//----------------------------------------------------------------------------
		//! 入力を読み、選び直しの動きを進める（出ている間、毎フレーム呼ぶ）。
		//! @detail ESC で閉じる（適用していない変更があれば、先に聞く）。閉じた後は、薄れていくだけ（入力は読まない）。
		//! 「このままにしますか」の残り秒数が尽きたら、元へ戻す。
		//----------------------------------------------------------------------------
		void OptionsScreen::Update(float deltaTime)
		{
			if (!IsVisible()) {
				return;
			}
			const bool hasTime = std::isfinite(deltaTime) && deltaTime > 0.0f;
			if (hasTime) {
				m_seconds = std::fmod(m_seconds + deltaTime, 3600.0f);
				m_visibility = m_isOpen ? (std::min)(m_visibility + deltaTime / OpenSeconds, 1.0f)
					: (std::max)(m_visibility - deltaTime / CloseSeconds, 0.0f);
				m_tabFade = (std::min)(m_tabFade + deltaTime / TabFadeSeconds, 1.0f);
				const bool dialogShown = m_confirm.IsActive || m_leave.IsActive;
				m_dialogVisibility = dialogShown ? (std::min)(m_dialogVisibility + deltaTime / DialogFadeSeconds, 1.0f)
					: (std::max)(m_dialogVisibility - deltaTime / DialogFadeSeconds, 0.0f);
			}
			// 小窓の中身を覚える（答えた後も、薄れきるまで同じ中身を描く）。
			if (m_confirm.IsActive) {
				m_dialog = Dialog::Display;
				m_dialogLeftSelected = m_confirm.KeepSelected;
				m_dialogSeconds = static_cast<int>(std::ceil((std::max)(m_confirm.RemainingSeconds, 0.0f)));
			}
			else if (m_leave.IsActive) {
				m_dialog = Dialog::Leave;
				m_dialogLeftSelected = m_leave.ApplySelected;
			}

			// 明るさの調整画面を出している間は、そちらが入力を受け取る（ESC も、そちらを閉じるだけ）。
			// 閉じた後も、薄れきるまで動かす。
			const bool brightnessWasOpen = m_brightness.IsOpen();
			if (m_brightness.IsVisible()) {
				m_brightness.Update(deltaTime);
			}
			if (brightnessWasOpen) {
				if (!m_brightness.IsOpen()) {
					// 決めた明るさは、調整画面がその場で反映して保存している。設定画面の中の値もそろえる。
					const UserSettingsData& applied = UserSettings::Instance().Get();
					m_pending.User.Brightness = applied.Brightness;
					m_pending.User.BrightnessCalibrated = applied.BrightnessCalibrated;
					if (m_closeWithBrightness) {
						m_closeWithBrightness = false;
						m_isOpen = false;
					}
				}
				return;
			}
			// 閉じた後は、薄れていくだけ。
			if (!m_isOpen) {
				return;
			}

			if (hasTime) {
				const float follow = 1.0f - std::exp(-HighlightSpeed * deltaTime);
				for (std::size_t i = 0; i < m_tabHighlight.size(); ++i) {
					m_tabHighlight[i] += ((static_cast<int>(i) == m_tab ? 1.0f : 0.0f) - m_tabHighlight[i]) * follow;
				}
				for (std::size_t i = 0; i < m_rowHighlight.size(); ++i) {
					m_rowHighlight[i] += ((static_cast<int>(i) == m_row ? 1.0f : 0.0f) - m_rowHighlight[i]) * follow;
				}
			}

			if (m_confirm.IsActive) {
				if (hasTime) {
					m_confirm.RemainingSeconds -= deltaTime;
				}
				if (m_confirm.RemainingSeconds <= 0.0f) {
					FinishDisplayConfirm(false);
					return;
				}
			}

			// 入力の前の選びを覚え、変わったらメニューの音を鳴らす（決めた・戻ったフレームは、その音だけ）。
			const int previousTab = m_tab;
			const int previousRow = m_row;
			const bool wasConfirming = m_confirm.IsActive;
			const bool previousKeep = m_confirm.KeepSelected;
			const bool wasLeaving = m_leave.IsActive;
			const bool previousApply = m_leave.ApplySelected;
			m_menuSoundPlayed = false;
			if (m_confirm.IsActive) {
				HandleConfirmInput();
			}
			else if (m_leave.IsActive) {
				HandleLeaveInput();
			}
			else {
				HandleInput(deltaTime);
			}
			const bool moved = m_tab != previousTab || m_row != previousRow ||
				(wasConfirming && m_confirm.IsActive && m_confirm.KeepSelected != previousKeep) ||
				(wasLeaving && m_leave.IsActive && m_leave.ApplySelected != previousApply);
			if (moved && !m_menuSoundPlayed) {
				MenuSounds::PlayMove();
			}
		}

		//----------------------------------------------------------------------------
		//! 決定の音を鳴らす（同じフレームには1回だけ）。
		//! @detail 適用から閉じる時などに重ねない。
		//----------------------------------------------------------------------------
		void OptionsScreen::PlayConfirmSound()
		{
			if (!m_menuSoundPlayed) {
				m_menuSoundPlayed = true;
				MenuSounds::PlayConfirm();
			}
		}

		//----------------------------------------------------------------------------
		//! ESCで戻る時に、選択の音を鳴らす。
		//! @detail 同じフレームに選び直しの音を重ねない。
		//----------------------------------------------------------------------------
		void OptionsScreen::PlayBackSound()
		{
			if (!m_menuSoundPlayed) {
				m_menuSoundPlayed = true;
				MenuSounds::PlayMove();
			}
		}

		//----------------------------------------------------------------------------
		//! 値を切り替えた時の音を鳴らす。
		//! @detail 同じフレームに選び直しの音を重ねない。
		//----------------------------------------------------------------------------
		void OptionsScreen::PlayChangeSound()
		{
			if (!m_menuSoundPlayed) {
				m_menuSoundPlayed = true;
				MenuSounds::PlayChange();
			}
		}

		//----------------------------------------------------------------------------
		//! 確認の小窓の 2 つのボタンのうち、指している方を探す。
		//----------------------------------------------------------------------------
		int OptionsScreen::HitTestConfirmButton(ImVec2 point)
		{
			if (std::abs(point.y - ConfirmButtonY) > ConfirmButtonHalfHeight) {
				return -1;
			}
			if (std::abs(point.x - (CanvasWidth * 0.5f - ConfirmButtonOffset)) <= ConfirmButtonHalfWidth) {
				return 0;
			}
			if (std::abs(point.x - (CanvasWidth * 0.5f + ConfirmButtonOffset)) <= ConfirmButtonHalfWidth) {
				return 1;
			}
			return -1;
		}

		//----------------------------------------------------------------------------
		//! 位置が「適用」の上かを調べる。
		//----------------------------------------------------------------------------
		bool OptionsScreen::HitTestApply(ImVec2 point)
		{
			return std::abs(point.y - ApplyCenterY) <= ApplyHalfHeight && std::abs(point.x - ApplyCenterX) <= ApplyHalfWidth;
		}

		//----------------------------------------------------------------------------
		//! 「このままにしますか」の入力を読む。
		//! @detail 左右キー（A・Dも）とマウスで選び、Enter・Space・クリックで答える。ESC は「元に戻す」と同じ。
		//----------------------------------------------------------------------------
		void OptionsScreen::HandleConfirmInput()
		{
			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			if (input.IsKeyTriggered(DIK_ESCAPE)) {
				PlayBackSound();
				FinishDisplayConfirm(false);
				return;
			}
			if (input.IsKeyTriggered(DIK_LEFT) || input.IsKeyTriggered(DIK_A)) {
				m_confirm.KeepSelected = true;
			}
			if (input.IsKeyTriggered(DIK_RIGHT) || input.IsKeyTriggered(DIK_D)) {
				m_confirm.KeepSelected = false;
			}
			if (input.IsKeyTriggered(DIK_RETURN) || input.IsKeyTriggered(DIK_NUMPADENTER) || input.IsKeyTriggered(DIK_SPACE)) {
				PlayConfirmSound();
				FinishDisplayConfirm(m_confirm.KeepSelected);
				return;
			}
			// マウス：左が「このままにする」、右が「元に戻す」。
			const ImVec2 point = MouseCanvasPosition();
			const bool mouseMoved = input.GetMouseDeltaX() != 0 || input.GetMouseDeltaY() != 0;
			const int hovered = HitTestConfirmButton(point);
			if (hovered >= 0 && mouseMoved) {
				m_confirm.KeepSelected = hovered == 0;
			}
			if (hovered >= 0 && input.IsMouseTriggered(Engine::Manager::InputManager::LEFT)) {
				PlayConfirmSound();
				FinishDisplayConfirm(hovered == 0);
			}
		}

		//----------------------------------------------------------------------------
		//! 「変更を適用しますか？」の入力を読む。
		//! @detail 左右キー（A・Dも）とマウスで選び、Enter・Space・クリックで答える。
		//----------------------------------------------------------------------------
		void OptionsScreen::HandleLeaveInput()
		{
			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			// ESC は、何もせずに設定画面へ戻る。
			if (input.IsKeyTriggered(DIK_ESCAPE)) {
				PlayBackSound();
				m_leave = LeaveConfirm{};
				return;
			}
			if (input.IsKeyTriggered(DIK_LEFT) || input.IsKeyTriggered(DIK_A)) {
				m_leave.ApplySelected = true;
			}
			if (input.IsKeyTriggered(DIK_RIGHT) || input.IsKeyTriggered(DIK_D)) {
				m_leave.ApplySelected = false;
			}
			if (input.IsKeyTriggered(DIK_RETURN) || input.IsKeyTriggered(DIK_NUMPADENTER) || input.IsKeyTriggered(DIK_SPACE)) {
				PlayConfirmSound();
				FinishLeaveConfirm(m_leave.ApplySelected);
				return;
			}
			// マウス：左が「適用する」、右が「捨てる」。
			const ImVec2 point = MouseCanvasPosition();
			const bool mouseMoved = input.GetMouseDeltaX() != 0 || input.GetMouseDeltaY() != 0;
			const int hovered = HitTestConfirmButton(point);
			if (hovered >= 0 && mouseMoved) {
				m_leave.ApplySelected = hovered == 0;
			}
			if (hovered >= 0 && input.IsMouseTriggered(Engine::Manager::InputManager::LEFT)) {
				PlayConfirmSound();
				FinishLeaveConfirm(hovered == 0);
			}
		}

		//----------------------------------------------------------------------------
		//! 設定画面の入力を読む（確認の小窓を出していない時）。
		//! @detail ESC で戻る・F か「適用」で適用・Q・E とタブのクリックでタブ・R で既定に戻す・上下キー（W・Sも）とマウスで行を選ぶ。
		//! 選んだ行は、Enter・Space で決め、左右キー（A・Dも）で変える。指しているスライダーはホイールでも動かす。
		//----------------------------------------------------------------------------
		void OptionsScreen::HandleInput(float deltaTime)
		{
			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			using Engine::Manager::InputManager;
			if (input.IsKeyTriggered(DIK_ESCAPE)) {
				PlayBackSound();
				RequestClose();
				return;
			}
			if (input.IsKeyTriggered(DIK_F)) {
				Apply();
				return;
			}
			if (input.IsKeyTriggered(DIK_Q)) {
				SelectTab(m_tab - 1);
				return;
			}
			if (input.IsKeyTriggered(DIK_E)) {
				SelectTab(m_tab + 1);
				return;
			}
			const ImVec2 point = MouseCanvasPosition();
			const bool clicked = input.IsMouseTriggered(InputManager::LEFT);
			if (clicked && HitTestApply(point)) {
				Apply();
				return;
			}
			if (clicked) {
				const int tab = HitTestTab(point);
				if (tab >= 0) {
					if (tab != m_tab) {
						SelectTab(tab);
					}
					return;
				}
			}
			if (input.IsKeyTriggered(DIK_R)) {
				ResetTab();
				return;
			}

			const std::vector<Setting>& rows = GetRows();
			const int count = static_cast<int>(rows.size());
			if (input.IsKeyTriggered(DIK_UP) || input.IsKeyTriggered(DIK_W)) {
				SelectRow((m_row + count - 1) % count, false);
				m_repeat.Reset();
			}
			if (input.IsKeyTriggered(DIK_DOWN) || input.IsKeyTriggered(DIK_S)) {
				SelectRow((m_row + 1) % count, false);
				m_repeat.Reset();
			}
			// マウスを実際に動かした時だけ、指している行を選ぶ（MenuList と同じ）。ドラッグ中は選び直さない。
			const bool mouseMoved = input.GetMouseDeltaX() != 0 || input.GetMouseDeltaY() != 0;
			const int hovered = HitTestRow(point);
			if (mouseMoved && hovered >= 0 && m_draggingRow < 0) {
				SelectRow(hovered, false);
			}

			if (input.IsKeyTriggered(DIK_RETURN) || input.IsKeyTriggered(DIK_NUMPADENTER) || input.IsKeyTriggered(DIK_SPACE)) {
				Activate(GetSelectedSetting());
				return;
			}
			const int direction = m_repeat.Update(deltaTime,
				input.IsKeyPressed(DIK_LEFT) || input.IsKeyPressed(DIK_A), input.IsKeyPressed(DIK_RIGHT) || input.IsKeyPressed(DIK_D),
				input.IsKeyTriggered(DIK_LEFT) || input.IsKeyTriggered(DIK_A), input.IsKeyTriggered(DIK_RIGHT) || input.IsKeyTriggered(DIK_D));
			if (direction != 0) {
				Step(GetSelectedSetting(), direction);
			}
			// ホイール：指しているスライダーの行を、1刻みずつ動かす。
			const int wheel = input.GetMouseWheel();
			if (wheel != 0 && hovered >= 0 && KindOf(rows[static_cast<std::size_t>(hovered)]) == RowKind::Slider) {
				Step(rows[static_cast<std::size_t>(hovered)], wheel > 0 ? 1 : -1);
			}

			// クリック：値の矢印で左右、入り切りは切り替え、スライダーはドラッグを始め、別の画面を開く行は開く。
			if (clicked && hovered >= 0) {
				SelectRow(hovered, false);
				const Setting setting = rows[static_cast<std::size_t>(hovered)];
				if (point.x >= ValueAreaLeft) {
					switch (KindOf(setting)) {
					case RowKind::Choice:
						Step(setting, point.x < ValueCenterX ? -1 : 1);
						break;
					case RowKind::Toggle:
						Step(setting, 1);
						break;
					case RowKind::Slider:
						if (IsEnabled(setting) && point.x >= SliderLeft - SliderHitMargin && point.x <= SliderRight + SliderHitMargin) {
							m_draggingRow = hovered;
						}
						break;
					case RowKind::Open:
						break;
					}
				}
				if (KindOf(setting) == RowKind::Open) {
					Activate(setting);
					return;
				}
			}
			if (m_draggingRow >= 0) {
				if (!input.IsMousePressed(InputManager::LEFT) || m_draggingRow >= count) {
					m_draggingRow = -1;
				}
				else {
					const Setting setting = rows[static_cast<std::size_t>(m_draggingRow)];
					const SliderRange range = RangeOf(setting);
					const float ratio = std::clamp((point.x - SliderLeft) / (SliderRight - SliderLeft), 0.0f, 1.0f);
					SetSliderValue(setting, range.Minimum + (range.Maximum - range.Minimum) * ratio);
				}
			}
		}

		// ---------------------------------------------------------------------------------------------
		// 描く
		// ---------------------------------------------------------------------------------------------

		//----------------------------------------------------------------------------
		//! 吹き付けの帯を描く。
		//! @detail 帯の画像が無い・伸び具合がほぼ0・幅が無い時は何もしない。
		//! 画像を左の端・真ん中・右の端の3つに切り、真ん中だけを伸ばして描く。
		//----------------------------------------------------------------------------
		void OptionsScreen::DrawBand(ImDrawList& drawList, const CanvasLayout& layout, float left, float right, float centerY, float halfHeight,
			float amount, float opacity, bool pulse) const
		{
			const auto& image = m_images[static_cast<std::size_t>(Image::SprayBand)];
			const ImTextureID band = ToTextureId(image);
			if (!band || amount <= 0.01f || right <= left) {
				return;
			}
			// 左から吹き付けるように伸びる（MenuList と同じ）。伸びた分だけ画像を切り出すので、かすれは伸び縮みしない。
			const float sweep = amount * amount * (3.0f - 2.0f * amount);
			const float flicker = pulse ? 1.0f - PulseDepth * (0.5f - 0.5f * std::cos(m_seconds * PulseHertz * 6.2831853f)) : 1.0f;
			const ImU32 color = ToColor(BandColor, flicker * opacity);
			const float visibleRight = left + (right - left) * sweep;

			// 両端のかすれは、画像の縦横の比のまま描き、真ん中だけを伸ばす（行のように長い帯でも、かすれが字の下まで伸びない）。
			const float aspect = image->GetHeight() > 0 ? static_cast<float>(image->GetWidth()) / static_cast<float>(image->GetHeight()) : 1.0f;
			const float capWidth = (std::min)(BandCapU * aspect * halfHeight * 2.0f, (right - left) * 0.5f);
			const struct {
				float Left;
				float Right;
				float U0;
				float U1;
			} slices[] = {
				{ left, left + capWidth, 0.0f, BandCapU },
				{ left + capWidth, right - capWidth, BandCapU, 1.0f - BandCapU },
				{ right - capWidth, right, 1.0f - BandCapU, 1.0f },
			};
			for (const auto& slice : slices) {
				if (slice.Right <= slice.Left || visibleRight <= slice.Left) {
					continue;
				}
				// 伸びている途中は、見えている所までを切り出す。
				const float sliceRight = (std::min)(slice.Right, visibleRight);
				const float u1 = slice.U0 + (slice.U1 - slice.U0) * (sliceRight - slice.Left) / (slice.Right - slice.Left);
				drawList.AddImage(band, layout.ToScreen(slice.Left, centerY - halfHeight), layout.ToScreen(sliceRight, centerY + halfHeight),
					ImVec2(slice.U0, 0.0f), ImVec2(u1, 1.0f), color);
			}
		}

		//----------------------------------------------------------------------------
		//! タブと、タブを替えるキーと、その下の線を描く。
		//! @detail タブごとに、選んだ見た目への近さに合わせて帯を伸ばし、字の色を灰色から黒っぽいインクの色へ移す。
		//----------------------------------------------------------------------------
		void OptionsScreen::DrawTabs(ImDrawList& drawList, const CanvasLayout& layout, float opacity) const
		{
			for (int i = 0; i < static_cast<int>(Tab::Count); ++i) {
				const auto& image = m_images[static_cast<std::size_t>(Image::TabGraphics) + static_cast<std::size_t>(i)];
				const float amount = m_tabHighlight[static_cast<std::size_t>(i)];
				const float left = GetTabLeft(i);
				const float width = GetTabWidth(i);
				DrawBand(drawList, layout, left - TabBandPaddingX, left + width + TabBandPaddingX, TabY, TabBandHalfHeight, amount, opacity, false);
				const ImTextureID id = ToTextureId(image);
				if (!id) {
					continue;
				}
				const float height = static_cast<float>(image->GetHeight()) / TabImageScale * TabDrawScale;
				const float padding = 2.0f * TabDrawScale;
				drawList.AddImage(id, layout.ToScreen(left - padding, TabY - height * 0.5f), layout.ToScreen(left - padding + width, TabY + height * 0.5f),
					ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), ToColor(Lerp(UnselectedColor, SelectedColor, amount), opacity));
			}
			// タブを替えるキー（左端に Q、右端に E）。
			const int last = static_cast<int>(Tab::Count) - 1;
			PutText(drawList, layout, TabFirstLeft - TabKeyGap, TabY, TabKeyFontSize, ToColor(SubTextColor, opacity), "Q", 0.5f);
			PutText(drawList, layout, GetTabLeft(last) + GetTabWidth(last) + TabKeyGap, TabY, TabKeyFontSize, ToColor(SubTextColor, opacity), "E", 0.5f);
			drawList.AddRectFilled(layout.ToScreen(RowLeft, TabLineY), layout.ToScreen(RowRight, TabLineY + 1.0f), ToColor(LineColor, opacity));
		}

		//----------------------------------------------------------------------------
		//! 行を1つ描く。
		//! @detail 帯・適用していない印・項目名と、行の種類に合わせた値（左右の矢印・スライダー・開く矢印）を描く。
		//! 変えられない行は薄くする。
		//----------------------------------------------------------------------------
		void OptionsScreen::DrawRow(ImDrawList& drawList, const CanvasLayout& layout, int row, float opacity) const
		{
			const Setting setting = GetRows()[static_cast<std::size_t>(row)];
			const float y = GetRowCenterY(row);
			const float amount = row < static_cast<int>(m_rowHighlight.size()) ? m_rowHighlight[static_cast<std::size_t>(row)] : 0.0f;
			const float rowOpacity = opacity * (IsEnabled(setting) ? 1.0f : DisabledOpacity);
			DrawBand(drawList, layout, RowLeft, RowRight, y, RowBandHalfHeight, amount, opacity, row == m_row);
			// 変えてまだ適用していない行の印（帯の外の、項目名の左）。
			if (IsChanged(setting)) {
				drawList.AddCircleFilled(layout.ToScreen(ChangedMarkX, y), ChangedMarkRadius * layout.Scale, ToColor(BandColor, opacity), 12);
			}

			// 帯の上では、字も値も黒っぽいインクの色にする。
			const ImU32 labelColor = ToColor(Lerp(UnselectedColor, SelectedColor, amount), rowOpacity);
			const ImU32 valueColor = ToColor(Lerp(ValueColor, SelectedColor, amount), rowOpacity);
			PutText(drawList, layout, LabelX, y, LabelFontSize, labelColor, LabelOf(setting), 0.0f);

			switch (KindOf(setting)) {
			case RowKind::Choice:
			case RowKind::Toggle: {
				PutText(drawList, layout, ValueCenterX, y, ValueFontSize, valueColor, TextOf(setting, m_pending).c_str(), 0.5f);
				// 端の選択肢では、その先の矢印を薄くする（入り切りは、どちらでも切り替わるので薄くしない）。
				const int current = ChoiceOf(setting, m_pending);
				const int count = static_cast<int>(ChoicesOf(setting, m_pending).size());
				const bool isToggle = KindOf(setting) == RowKind::Toggle;
				const bool canLeft = isToggle || current != 0;
				const bool canRight = isToggle || (current >= 0 && current < count - 1);
				const ImVec4 arrow = Lerp(BandColor, SelectedColor, amount);
				DrawArrow(drawList, layout, ValueCenterX - ArrowOffset, y, -1, ToColor(arrow, rowOpacity * (canLeft ? 1.0f : DisabledOpacity)));
				DrawArrow(drawList, layout, ValueCenterX + ArrowOffset, y, 1, ToColor(arrow, rowOpacity * (canRight ? 1.0f : DisabledOpacity)));
				break;
			}
			case RowKind::Slider: {
				const SliderRange range = RangeOf(setting);
				const float value = SliderValueOf(setting, m_pending);
				const float ratio = range.Maximum > range.Minimum ? std::clamp((value - range.Minimum) / (range.Maximum - range.Minimum), 0.0f, 1.0f) : 0.0f;
				const float knobX = SliderLeft + (SliderRight - SliderLeft) * ratio;
				const ImVec4 fill = Lerp(BandColor, SelectedColor, amount);
				const ImVec4 track = Lerp(TrackColor, ImVec4(SelectedColor.x, SelectedColor.y, SelectedColor.z, 0.3f), amount);
				drawList.AddRectFilled(layout.ToScreen(SliderLeft, y - SliderTrackHeight * 0.5f), layout.ToScreen(SliderRight, y + SliderTrackHeight * 0.5f),
					ToColor(track, rowOpacity));
				drawList.AddRectFilled(layout.ToScreen(SliderLeft, y - SliderTrackHeight * 0.5f), layout.ToScreen(knobX, y + SliderTrackHeight * 0.5f),
					ToColor(fill, rowOpacity));
				drawList.AddCircleFilled(layout.ToScreen(knobX, y), SliderKnobRadius * layout.Scale, ToColor(fill, rowOpacity), 20);
				PutText(drawList, layout, SliderValueX, y, ValueFontSize, valueColor, FormatSliderValue(setting, value).c_str(), 0.5f);
				break;
			}
			case RowKind::Open:
				PutText(drawList, layout, ValueCenterX, y, ValueFontSize, valueColor, TextOf(setting, m_pending).c_str(), 0.5f);
				DrawArrow(drawList, layout, ValueCenterX + ArrowOffset, y, 1, ToColor(Lerp(BandColor, SelectedColor, amount), rowOpacity));
				break;
			}
		}

		//----------------------------------------------------------------------------
		//! 下の線・選んだ項目の説明・キーの案内・「適用」を描く。
		//----------------------------------------------------------------------------
		void OptionsScreen::DrawFooter(ImDrawList& drawList, const CanvasLayout& layout, float opacity, float descriptionOpacity) const
		{
			drawList.AddRectFilled(layout.ToScreen(RowLeft, FooterLineY), layout.ToScreen(RowRight, FooterLineY + 1.0f), ToColor(LineColor, opacity));
			// 選んでいる項目の説明（長い時は折り返す）。
			const float fontSize = DescriptionFontSize * layout.Scale;
			const ImVec2 position = layout.ToScreen(LabelX, DescriptionTop);
			AddMenuText(drawList, fontSize, position, ToColor(ValueColor, descriptionOpacity * 0.9f), DescriptionOf(GetSelectedSetting()),
				(DescriptionRight - LabelX) * layout.Scale);
			PutText(drawList, layout, HintCenterX, HintY, HintFontSize, ToColor(SubTextColor, opacity), HintText, 0.5f);

			// 「適用」（説明の右）。変えた値がある時は帯を敷いて黒い字、無い時は薄い字だけ。
			const bool hasChanges = HasChanges();
			DrawBand(drawList, layout, ApplyCenterX - ApplyHalfWidth, ApplyCenterX + ApplyHalfWidth, ApplyCenterY, ApplyHalfHeight * 1.3f,
				hasChanges ? 1.0f : 0.0f, opacity, hasChanges);
			PutText(drawList, layout, ApplyCenterX, ApplyCenterY, ValueFontSize,
				ToColor(hasChanges ? SelectedColor : SubTextColor, opacity * (hasChanges ? 1.0f : ApplyIdleOpacity)), ApplyText, 0.5f);
		}

		//----------------------------------------------------------------------------
		//! 確認の小窓（見出し・その下の字・左右のボタン）を描く。
		//! @detail 後ろを半分暗くしてから、枠のある小窓を真ん中に描く。選んでいるボタンには帯を敷く。
		//----------------------------------------------------------------------------
		void OptionsScreen::DrawConfirm(ImDrawList& drawList, const CanvasLayout& layout, ImVec2 viewportMin, ImVec2 viewportMax, float opacity,
			const char* title, const char* detail, const char* leftText, const char* rightText, bool leftSelected) const
		{
			drawList.AddRectFilled(viewportMin, viewportMax, ToColor(ImVec4(0.0f, 0.0f, 0.0f, 0.5f), opacity));
			const float centerX = CanvasWidth * 0.5f;
			drawList.AddRectFilled(layout.ToScreen(centerX - ConfirmHalfWidth, ConfirmTop), layout.ToScreen(centerX + ConfirmHalfWidth, ConfirmBottom),
				ToColor(PanelColor, opacity));
			drawList.AddRect(layout.ToScreen(centerX - ConfirmHalfWidth, ConfirmTop), layout.ToScreen(centerX + ConfirmHalfWidth, ConfirmBottom),
				ToColor(LineColor, opacity));
			PutText(drawList, layout, centerX, ConfirmTitleY, LabelFontSize, ToColor(ValueColor, opacity), title, 0.5f);
			PutText(drawList, layout, centerX, ConfirmCountY, DescriptionFontSize, ToColor(SubTextColor, opacity), detail, 0.5f);

			const struct {
				float X;
				const char* Text;
				bool Selected;
			} buttons[] = {
				{ centerX - ConfirmButtonOffset, leftText, leftSelected },
				{ centerX + ConfirmButtonOffset, rightText, !leftSelected },
			};
			for (const auto& button : buttons) {
				DrawBand(drawList, layout, button.X - ConfirmButtonHalfWidth, button.X + ConfirmButtonHalfWidth, ConfirmButtonY, RowBandHalfHeight,
					button.Selected ? 1.0f : 0.0f, opacity, button.Selected);
				PutText(drawList, layout, button.X, ConfirmButtonY, ValueFontSize,
					ToColor(button.Selected ? SelectedColor : UnselectedColor, opacity), button.Text, 0.5f);
			}
		}

		//----------------------------------------------------------------------------
		//! 持ち主の絵の上に重ねて描く（出ている間）。
		//! @detail 後ろを暗くし、見出し・タブ・行・下の説明・確認の小窓・明るさの調整画面の順に描く。見えていない時は何もしない。
		//----------------------------------------------------------------------------
		void OptionsScreen::Draw(ImDrawList& drawList, const CanvasLayout& layout, ImVec2 viewportMin, ImVec2 viewportMax, float opacity) const
		{
			if (!IsVisible()) {
				return;
			}
			// 初めての起動は、明るさの調整画面だけ（設定画面の中身は描かない）。
			if (m_brightnessOnly) {
				m_brightness.Draw(drawList, layout, viewportMin, viewportMax, opacity);
				return;
			}
			// 開く時にふわっと出て、閉じる時に薄れて消える。明るさの調整画面とは、入れ替わるように薄れる。
			const float shown = opacity * GetVisibility();
			const float alpha = shown * (1.0f - m_brightness.GetVisibility());
			const float tab = m_tabFade * (2.0f - m_tabFade);

			// 後ろの絵（タイトル画面・止めた場面）を暗くする。
			drawList.AddRectFilled(viewportMin, viewportMax, ToColor(ImVec4(0.0f, 0.0f, 0.0f, VeilOpacity), shown));

			// 見出し「OPTIONS」。
			const auto& heading = m_images[static_cast<std::size_t>(Image::Heading)];
			if (const ImTextureID id = ToTextureId(heading)) {
				const float width = static_cast<float>(heading->GetWidth()) * HeadingDrawScale;
				const float height = static_cast<float>(heading->GetHeight()) * HeadingDrawScale;
				drawList.AddImage(id, layout.ToScreen(HeadingLeft, HeadingCenterY - height * 0.5f),
					layout.ToScreen(HeadingLeft + width, HeadingCenterY + height * 0.5f), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
					ToColor(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), alpha));
			}

			DrawTabs(drawList, layout, alpha);
			for (int i = 0; i < static_cast<int>(GetRows().size()); ++i) {
				DrawRow(drawList, layout, i, alpha * tab);
			}
			DrawFooter(drawList, layout, alpha, alpha * tab);

			// 確認の小窓（薄れて出て、薄れて消える）。
			const float dialog = alpha * m_dialogVisibility * (2.0f - m_dialogVisibility);
			if (dialog > 0.0f && m_dialog == Dialog::Display) {
				char count[64];
				std::snprintf(count, sizeof(count), "%d 秒で元に戻します", m_dialogSeconds);
				DrawConfirm(drawList, layout, viewportMin, viewportMax, dialog, DisplayConfirmTitle, count, DisplayConfirmKeep, DisplayConfirmRevert,
					m_dialogLeftSelected);
			}
			else if (dialog > 0.0f && m_dialog == Dialog::Leave) {
				DrawConfirm(drawList, layout, viewportMin, viewportMax, dialog, LeaveConfirmTitle, LeaveConfirmDetail, LeaveConfirmApply, LeaveConfirmDiscard,
					m_dialogLeftSelected);
			}

			// 明るさの調整画面（設定画面から開いた時）。
			m_brightness.Draw(drawList, layout, viewportMin, viewportMax, shown);
		}
	} // namespace UI
} // namespace Game
