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

namespace Game {
	namespace UI {
		namespace {
			using Engine::GraphicsQuality;
			using Engine::GraphicsSettings;
			using Engine::GraphicsSettingsData;

			constexpr const char* ImageFolder = "Assets/Texture/Title/";
			constexpr const char* ImageFiles[] = { "options_heading", "tab_graphics", "tab_display", "tab_controls", "tab_audio", "spray_band" };
			static_assert(std::size(ImageFiles) == 6, "Imageと画像の名前の数を合わせる");

			// --- 置き方（1280x720の絵の座標） ---
			// 見出し「OPTIONS」（画像は2倍の大きさで、字の周りに24の余白がある）。一時停止の「PAUSED」より小さく、左上に置く。
			constexpr float HeadingLeft = 70.0f;
			constexpr float HeadingCenterY = 70.0f;
			constexpr float HeadingDrawScale = 0.21f;		// 画像の1画素を、絵の何画素にするか
			// タブ（字の画像は3倍の大きさで、左に2の余白がある）。
			constexpr float TabImageScale = 3.0f;
			constexpr float TabDrawScale = 0.62f;			// 字の画像を、メニューの字の何倍で描くか
			constexpr float TabY = 160.0f;
			constexpr float TabFirstLeft = 132.0f;
			constexpr float TabGap = 60.0f;
			constexpr float TabBandPaddingX = 18.0f;
			constexpr float TabBandHalfHeight = 26.0f;
			constexpr float TabHitHalfHeight = 22.0f;
			constexpr float TabKeyFontSize = 17.0f;
			constexpr float TabKeyGap = 34.0f;				// タブの端から、Q・E の字までの間
			constexpr float TabLineY = 194.0f;
			// 行。
			constexpr float RowFirstY = 240.0f;
			constexpr float RowSpacing = 50.0f;
			constexpr float RowHitHalfHeight = 23.0f;
			constexpr float RowLeft = 104.0f;
			constexpr float RowRight = 1176.0f;
			constexpr float RowBandHalfHeight = 30.0f;		// 画像の上下には飛沫のための余白があるので、帯そのものは約6割の高さ
			constexpr float LabelX = 136.0f;
			constexpr float LabelFontSize = 22.0f;
			constexpr float ValueFontSize = 21.0f;
			constexpr float ValueCenterX = 940.0f;
			constexpr float ValueAreaLeft = 780.0f;			// ここより右のクリックで値を変える
			constexpr float ArrowOffset = 126.0f;			// 値の中心から、左右の矢印までの間
			constexpr float ArrowHalfSize = 7.0f;
			constexpr float SliderLeft = 820.0f;
			constexpr float SliderRight = 1040.0f;
			constexpr float SliderValueX = 1098.0f;
			constexpr float SliderTrackHeight = 4.0f;
			constexpr float SliderKnobRadius = 8.0f;
			constexpr float SliderHitMargin = 14.0f;
			// 下の説明と、キーの案内。
			constexpr float FooterLineY = 600.0f;
			constexpr float DescriptionTop = 618.0f;
			constexpr float DescriptionFontSize = 19.0f;
			constexpr float HintY = 684.0f;
			constexpr float HintFontSize = 17.0f;
			constexpr const char* HintText = "↑↓ 項目　　←→ 変更　　Q・E タブ　　R 既定に戻す　　Esc 戻る";
			// 「このままにしますか」の小窓。
			constexpr float ConfirmSeconds = 15.0f;
			constexpr float ConfirmHalfWidth = 280.0f;
			constexpr float ConfirmTop = 270.0f;
			constexpr float ConfirmBottom = 460.0f;
			constexpr float ConfirmTitleY = 318.0f;
			constexpr float ConfirmCountY = 356.0f;
			constexpr float ConfirmButtonY = 412.0f;
			constexpr float ConfirmButtonOffset = 130.0f;	// 中央から、ボタンの中心までの左右の間
			constexpr float ConfirmButtonHalfWidth = 100.0f;
			constexpr float ConfirmButtonHalfHeight = 24.0f;
			// 動き。
			constexpr float OpenSeconds = 0.2f;
			constexpr float VeilOpacity = 0.82f;
			constexpr float HighlightSpeed = 22.0f;
			constexpr float PulseHertz = 1.2f;
			constexpr float PulseDepth = 0.12f;
			// 吹き付けの帯の画像の、左右の端のかすれの幅（画像の幅に対する割合。spray_band.png は 640x128 で、かすれは端から約 30 画素）。
			constexpr float BandCapU = 0.075f;

			const ImVec4 BandColor(240.0f / 255.0f, 190.0f / 255.0f, 95.0f / 255.0f, 0.95f);
			const ImVec4 UnselectedColor(170.0f / 255.0f, 178.0f / 255.0f, 184.0f / 255.0f, 0.85f);
			const ImVec4 SelectedColor(22.0f / 255.0f, 19.0f / 255.0f, 12.0f / 255.0f, 1.0f);
			const ImVec4 ValueColor(214.0f / 255.0f, 218.0f / 255.0f, 214.0f / 255.0f, 1.0f);
			const ImVec4 TrackColor(90.0f / 255.0f, 96.0f / 255.0f, 100.0f / 255.0f, 1.0f);
			const ImVec4 SubTextColor(150.0f / 255.0f, 158.0f / 255.0f, 164.0f / 255.0f, 1.0f);
			const ImVec4 LineColor(120.0f / 255.0f, 126.0f / 255.0f, 130.0f / 255.0f, 0.5f);
			const ImVec4 PanelColor(10.0f / 255.0f, 12.0f / 255.0f, 14.0f / 255.0f, 0.92f);
			constexpr float DisabledOpacity = 0.35f;

			// 設定の初めの値（R で戻す値）。
			constexpr float DefaultFieldOfView = 60.0f;

			struct WindowSize {
				std::uint32_t Width = 0;
				std::uint32_t Height = 0;
			};
			// 解像度（ウィンドウの大きさ）の選択肢。エディタの描画設定と同じ候補から、窓が乗っている画面に入る物だけ。
			std::vector<WindowSize> GetWindowSizes()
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
				const GraphicsSettings& settings = GraphicsSettings::Instance();
				const WindowSize current{ settings.GetWindowWidth(), settings.GetWindowHeight() };
				if (std::none_of(sizes.begin(), sizes.end(), [&current](const WindowSize& size) {
					return size.Width == current.Width && size.Height == current.Height; })) {
					sizes.push_back(current);
				}
				return sizes;
			}

			constexpr int FrameRateCaps[] = { 30, 60, 120, 144, 0 };
			constexpr std::uint32_t AnisotropyLevels[] = { 1, 2, 4, 8, 16 };
			constexpr Engine::DisplayMode DisplayModes[] = { Engine::DisplayMode::Windowed, Engine::DisplayMode::Borderless, Engine::DisplayMode::Fullscreen };
			constexpr GraphicsQuality Qualities[] = { GraphicsQuality::Low, GraphicsQuality::Standard, GraphicsQuality::High };

			// 影の品質は、影の値を段階（低・標準・高）の値からまとめて入れる。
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
			bool HasSameShadowValues(const GraphicsSettingsData& a, const GraphicsSettingsData& b) noexcept
			{
				return a.ShadowMapSize == b.ShadowMapSize && a.ShadowFilterTaps == b.ShadowFilterTaps &&
					a.ShadowFilterFadeDistance == b.ShadowFilterFadeDistance && a.LocalShadowMapSize == b.LocalShadowMapSize &&
					a.LocalShadowFilterTaps == b.LocalShadowFilterTaps && a.MovingShadowDistance == b.MovingShadowDistance &&
					a.MovingShadowOnlyOnScreen == b.MovingShadowOnlyOnScreen;
			}

			ImVec4 Lerp(const ImVec4& a, const ImVec4& b, float t) noexcept
			{
				return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
			}

			ImVec2 TextSize(float size, const char* text)
			{
				ImFont* font = Engine::GameUI::GetInstructionFont();
				return font ? font->CalcTextSizeA(size, FLT_MAX, 0.0f, text) : ImVec2(0.0f, 0.0f);
			}

			// 文字を置く。align は 0 で左端、0.5 で中央を x に合わせる。y は字の中心。
			void PutText(ImDrawList& drawList, const CanvasLayout& layout, float x, float y, float size, ImU32 color, const char* text, float align)
			{
				const float fontSize = size * layout.Scale;
				const ImVec2 textSize = TextSize(fontSize, text);
				const ImVec2 position = layout.ToScreen(x, y);
				drawList.AddText(Engine::GameUI::GetInstructionFont(), fontSize,
					ImVec2(position.x - textSize.x * align, position.y - textSize.y * 0.5f), color, text);
			}

			// 左右の矢印（右向きなら direction = 1）。
			void DrawArrow(ImDrawList& drawList, const CanvasLayout& layout, float x, float y, int direction, ImU32 color)
			{
				const float tip = static_cast<float>(direction) * ArrowHalfSize;
				drawList.AddTriangleFilled(layout.ToScreen(x + tip, y), layout.ToScreen(x - tip, y - ArrowHalfSize),
					layout.ToScreen(x - tip, y + ArrowHalfSize), color);
			}
		}

		OptionsScreen::OptionsScreen() noexcept = default;
		OptionsScreen::~OptionsScreen() = default;

		void OptionsScreen::Load()
		{
			for (std::size_t i = 0; i < m_images.size(); ++i) {
				m_images[i] = LoadOverlayTexture(std::string(ImageFolder) + ImageFiles[i] + ".png", "設定画面");
			}
			m_brightness.SetBandImage(m_images[static_cast<std::size_t>(Image::SprayBand)]);

			// 画面に出す字が、字体に入っているか（無い字は「?」になる）。足りなければ ImGuiSystem の字の範囲へ足す。
			if (const ImFont* font = Engine::GameUI::GetInstructionFont()) {
				std::string text = HintText;
				for (int i = 0; i < static_cast<int>(Setting::Count); ++i) {
					const Setting setting = static_cast<Setting>(i);
					text += LabelOf(setting);
					text += DescriptionOf(setting);
					for (const std::string& choice : ChoicesOf(setting)) {
						text += choice;
					}
				}
				const int missing = Engine::GameUI::CountMissingGlyphs(font, text.c_str());
				if (missing > 0) {
					Engine::LogWarning("設定画面の字のうち " + std::to_string(missing) + " 字が、字体に入っていません（「?」で出ます）。");
				}
			}
		}

		void OptionsScreen::Unload() noexcept
		{
			for (auto& image : m_images) {
				image.reset();
			}
			m_brightness.SetBandImage(nullptr);
			m_isOpen = false;
		}

		void OptionsScreen::Open()
		{
			m_isOpen = true;
			m_closeWithBrightness = false;
			m_confirm = DisplayConfirm{};
			m_openSeconds = 0.0f;
			SelectTab(static_cast<int>(Tab::Graphics));
			for (std::size_t i = 0; i < m_tabHighlight.size(); ++i) {
				m_tabHighlight[i] = static_cast<int>(i) == m_tab ? 1.0f : 0.0f;
			}
		}

		void OptionsScreen::OpenFirstRunBrightness()
		{
			Open();
			m_closeWithBrightness = true;
			m_brightness.Open(BrightnessCalibration::Mode::FirstRun);
		}

		void OptionsScreen::SaveSettings()
		{
			if (!UserSettings::Instance().IsPersistent()) {
				return;
			}
			UserSettings::Instance().Save();
			GraphicsSettings::Instance().Save();
		}

		void OptionsScreen::Close()
		{
			SaveSettings();
			m_isOpen = false;
			m_draggingRow = -1;
			m_repeat.Reset();
		}

		// ---------------------------------------------------------------------------------------------
		// 行の中身
		// ---------------------------------------------------------------------------------------------

		const std::vector<OptionsScreen::Setting>& OptionsScreen::GetRows() const
		{
			static const std::vector<Setting> Rows[] = {
				{ Setting::Quality, Setting::Texture, Setting::Shadow, Setting::AntiAliasing, Setting::AmbientOcclusion, Setting::Bloom, Setting::Anisotropy },
				{ Setting::DisplayMode, Setting::Resolution, Setting::VSync, Setting::FrameRateCap, Setting::Brightness, Setting::FieldOfView },
				{ Setting::MouseSensitivity, Setting::InvertMouseY },
				{ Setting::MasterVolume, Setting::EffectsVolume },
			};
			static_assert(std::size(Rows) == static_cast<std::size_t>(Tab::Count), "タブと行の並びの数を合わせる");
			return Rows[std::clamp(m_tab, 0, static_cast<int>(Tab::Count) - 1)];
		}

		OptionsScreen::Setting OptionsScreen::GetSelectedSetting() const
		{
			const std::vector<Setting>& rows = GetRows();
			return rows[static_cast<std::size_t>(std::clamp(m_row, 0, static_cast<int>(rows.size()) - 1))];
		}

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
			case Setting::EffectsVolume:
				return RowKind::Slider;
			case Setting::Brightness:
				return RowKind::Open;
			default:
				return RowKind::Choice;
			}
		}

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
			case Setting::EffectsVolume: return "効果音の音量";
			default: return "";
			}
		}

		const char* OptionsScreen::DescriptionOf(Setting setting) noexcept
		{
			switch (setting) {
			case Setting::Quality: return "描画の質をまとめて選ぶ。下の項目を変えると「カスタム」になる。反射の細かさや照明の数の上限は、ここでだけ変わる。";
			case Setting::Texture: return "模様の細かさ。中は近くで見た模様が少しぼけ、低はさらに面の細かな凹凸が消える。";
			case Setting::Shadow: return "影の細かさと、縁のなめらかさ。低くするほど軽くなるが、影の縁が粗くなる。";
			case Setting::AntiAliasing: return "物の縁のギザギザを減らす。FXAA は軽いが少しぼける。MSAA はきれいだが、数を上げるほど重い。";
			case Setting::AmbientOcclusion: return "部屋の角や物の根元を暗くして、立体感を出す。";
			case Setting::Bloom: return "明るい照明や光る物の周りに、光をにじませる。";
			case Setting::Anisotropy: return "斜めに見た床や壁の模様を、奥までくっきり見せる。";
			case Setting::DisplayMode: return "仮想フルスクリーンは、枠の無い窓で画面を覆う。フルスクリーンは画面を独占する。変えると、このままにするかを聞く。";
			case Setting::Resolution: return "ウィンドウの大きさ。ウィンドウの時だけ選べる。";
			case Setting::VSync: return "画面の書き換えに合わせて表示し、絵のずれ（ティアリング）を防ぐ。";
			case Setting::FrameRateCap: return "1 秒に描く回数の上限。垂直同期がオフの時だけ選べる。";
			case Setting::Brightness: return "明るさの調整画面を開く。暗い所の見え方を、使っている画面に合わせる。";
			case Setting::FieldOfView: return "見える範囲の広さ（縦の角度）。構えた時は、同じ割合で狭くなる。";
			case Setting::MouseSensitivity: return "マウスで視点を回す速さ。";
			case Setting::InvertMouseY: return "オンにすると、マウスを上へ動かした時に下を向く。";
			case Setting::MasterVolume: return "ゲーム全体の音の大きさ。";
			case Setting::EffectsVolume: return "足音や銃声など、効果音の大きさ。";
			default: return "";
			}
		}

		OptionsScreen::SliderRange OptionsScreen::RangeOf(Setting setting) noexcept
		{
			switch (setting) {
			case Setting::FieldOfView: return { UserSettings::MinimumFieldOfView, UserSettings::MaximumFieldOfView, 1.0f };
			case Setting::MouseSensitivity: return { UserSettings::MinimumMouseSensitivity, UserSettings::MaximumMouseSensitivity, 0.05f };
			default: return { 0.0f, 1.0f, 0.05f };
			}
		}

		std::vector<std::string> OptionsScreen::ChoicesOf(Setting setting)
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
				for (const WindowSize& size : GetWindowSizes()) {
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

		int OptionsScreen::CurrentChoice(Setting setting)
		{
			const GraphicsSettings& graphics = GraphicsSettings::Instance();
			const GraphicsSettingsData& data = graphics.Get();
			const UserSettingsData& user = UserSettings::Instance().Get();
			switch (setting) {
			case Setting::Quality:
				for (int i = 0; i < static_cast<int>(std::size(Qualities)); ++i) {
					if (graphics.GetQuality() == Qualities[i]) {
						return i;
					}
				}
				return -1;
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
					if (graphics.GetDisplayMode() == DisplayModes[i]) {
						return i;
					}
				}
				return -1;
			case Setting::Resolution: {
				const std::vector<WindowSize> sizes = GetWindowSizes();
				for (int i = 0; i < static_cast<int>(sizes.size()); ++i) {
					if (sizes[static_cast<std::size_t>(i)].Width == graphics.GetWindowWidth() &&
						sizes[static_cast<std::size_t>(i)].Height == graphics.GetWindowHeight()) {
						return i;
					}
				}
				return -1;
			}
			case Setting::VSync:
				return graphics.IsVSyncEnabled() ? 1 : 0;
			case Setting::FrameRateCap:
				for (int i = 0; i < static_cast<int>(std::size(FrameRateCaps)); ++i) {
					if (graphics.GetFrameRateCap() == FrameRateCaps[i]) {
						return i;
					}
				}
				return -1;
			case Setting::InvertMouseY:
				return user.InvertMouseY ? 1 : 0;
			default:
				return -1;
			}
		}

		std::string OptionsScreen::CurrentText(Setting setting)
		{
			switch (KindOf(setting)) {
			case RowKind::Slider:
				return FormatSliderValue(setting, GetSliderValue(setting));
			case RowKind::Open:
				return "調整する";
			default:
				break;
			}
			const int current = CurrentChoice(setting);
			const std::vector<std::string> choices = ChoicesOf(setting);
			if (current >= 0 && current < static_cast<int>(choices.size())) {
				return choices[static_cast<std::size_t>(current)];
			}
			// どの選択肢とも違う値（ファイルへ手で書いた値など）。
			if (setting == Setting::FrameRateCap) {
				return std::to_string(GraphicsSettings::Instance().GetFrameRateCap());
			}
			return "カスタム";
		}

		float OptionsScreen::GetSliderValue(Setting setting)
		{
			const UserSettingsData& user = UserSettings::Instance().Get();
			switch (setting) {
			case Setting::FieldOfView: return user.FieldOfView;
			case Setting::MouseSensitivity: return user.MouseSensitivity;
			case Setting::MasterVolume: return user.MasterVolume;
			case Setting::EffectsVolume: return user.EffectsVolume;
			default: return 0.0f;
			}
		}

		std::string OptionsScreen::FormatSliderValue(Setting setting, float value)
		{
			char text[16];
			switch (setting) {
			case Setting::FieldOfView:
				std::snprintf(text, sizeof(text), "%.0f°", value);
				break;
			case Setting::MouseSensitivity:
				std::snprintf(text, sizeof(text), "%.2f", value);
				break;
			default:
				std::snprintf(text, sizeof(text), "%.0f", value * 100.0f);
				break;
			}
			return text;
		}

		bool OptionsScreen::IsEnabled(Setting setting)
		{
			const GraphicsSettings& graphics = GraphicsSettings::Instance();
			switch (setting) {
			case Setting::Resolution: return graphics.GetDisplayMode() == Engine::DisplayMode::Windowed;
			case Setting::FrameRateCap: return !graphics.IsVSyncEnabled();
			default: return true;
			}
		}

		// ---------------------------------------------------------------------------------------------
		// 値を変える
		// ---------------------------------------------------------------------------------------------

		void OptionsScreen::SetChoice(Setting setting, int index)
		{
			GraphicsSettings& graphics = GraphicsSettings::Instance();
			GraphicsSettingsData data = graphics.Get();
			UserSettingsData user = UserSettings::Instance().Get();
			const std::size_t at = static_cast<std::size_t>((std::max)(index, 0));
			switch (setting) {
			case Setting::Quality:
				if (at < std::size(Qualities)) {
					graphics.SetQuality(Qualities[at]);
				}
				return;
			case Setting::Texture:
				data.Texture = static_cast<Engine::TextureQuality>(std::clamp(index, 0, 2));
				break;
			case Setting::Shadow:
				if (at < std::size(Qualities)) {
					CopyShadowValues(data, GraphicsSettings::MakePreset(Qualities[at]));
				}
				break;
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
				break;
			case Setting::AmbientOcclusion:
				data.AmbientOcclusionEnabled = index == 1;
				break;
			case Setting::Bloom:
				data.BloomEnabled = index == 1;
				break;
			case Setting::Anisotropy:
				if (at < std::size(AnisotropyLevels)) {
					data.Anisotropy = AnisotropyLevels[at];
				}
				break;
			case Setting::DisplayMode:
				if (at < std::size(DisplayModes) && DisplayModes[at] != graphics.GetDisplayMode()) {
					BeginDisplayChange();
					graphics.SetDisplayMode(DisplayModes[at]);
				}
				return;
			case Setting::Resolution: {
				const std::vector<WindowSize> sizes = GetWindowSizes();
				if (at < sizes.size() && (sizes[at].Width != graphics.GetWindowWidth() || sizes[at].Height != graphics.GetWindowHeight())) {
					BeginDisplayChange();
					graphics.SetWindowSize(sizes[at].Width, sizes[at].Height);
				}
				return;
			}
			case Setting::VSync:
				graphics.SetFrameRate(index == 1, graphics.GetFrameRateCap());
				graphics.ApplyFrameRateLimit();
				return;
			case Setting::FrameRateCap:
				if (at < std::size(FrameRateCaps)) {
					graphics.SetFrameRate(graphics.IsVSyncEnabled(), FrameRateCaps[at]);
					graphics.ApplyFrameRateLimit();
				}
				return;
			case Setting::InvertMouseY:
				user.InvertMouseY = index == 1;
				UserSettings::Instance().Set(user);
				return;
			default:
				return;
			}
			// 描画の値を1項目変えた時は、どの段階とも違えば「カスタム」になる（GraphicsSettings::Set が決める）。
			graphics.Set(data);
		}

		void OptionsScreen::SetSliderValue(Setting setting, float value)
		{
			const SliderRange range = RangeOf(setting);
			// 刻みに合わせる（キーで動かした時に、0.30000001 のような半端を残さない）。
			value = std::round(value / range.Step) * range.Step;
			value = std::clamp(value, range.Minimum, range.Maximum);
			UserSettingsData user = UserSettings::Instance().Get();
			switch (setting) {
			case Setting::FieldOfView: user.FieldOfView = value; break;
			case Setting::MouseSensitivity: user.MouseSensitivity = value; break;
			case Setting::MasterVolume: user.MasterVolume = value; break;
			case Setting::EffectsVolume: user.EffectsVolume = value; break;
			default: return;
			}
			UserSettings::Instance().Set(user);
		}

		void OptionsScreen::Step(Setting setting, int direction)
		{
			if (direction == 0 || !IsEnabled(setting)) {
				return;
			}
			switch (KindOf(setting)) {
			case RowKind::Toggle:
				// 入り切りは、左右どちらでも切り替える。
				SetChoice(setting, CurrentChoice(setting) == 1 ? 0 : 1);
				return;
			case RowKind::Slider:
				SetSliderValue(setting, GetSliderValue(setting) + RangeOf(setting).Step * static_cast<float>(direction));
				return;
			case RowKind::Choice: {
				const int count = static_cast<int>(ChoicesOf(setting).size());
				int current = CurrentChoice(setting);
				// どの選択肢とも違う時（「カスタム」）は、一番後ろの選択肢の後ろにいるものとして動かす。
				if (current < 0) {
					current = count;
				}
				const int next = current + (direction < 0 ? -1 : 1);
				if (next >= 0 && next < count) {
					SetChoice(setting, next);
				}
				return;
			}
			default:
				return;
			}
		}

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
				const int count = static_cast<int>(ChoicesOf(setting).size());
				if (count > 0) {
					SetChoice(setting, (CurrentChoice(setting) + 1 + count) % count);
				}
				return;
			}
			case RowKind::Open:
				if (setting == Setting::Brightness) {
					m_repeat.Reset();
					m_brightness.Open(BrightnessCalibration::Mode::FromOptions);
				}
				return;
			default:
				return;
			}
		}

		void OptionsScreen::ResetTab()
		{
			GraphicsSettings& graphics = GraphicsSettings::Instance();
			UserSettingsData user = UserSettings::Instance().Get();
			const UserSettingsData defaults;
			switch (static_cast<Tab>(m_tab)) {
			case Tab::Graphics:
				graphics.SetQuality(GraphicsQuality::Standard);
				return;
			case Tab::Display:
				if (graphics.GetDisplayMode() != Engine::DisplayMode::Borderless || graphics.GetWindowWidth() != 0 || graphics.GetWindowHeight() != 0) {
					BeginDisplayChange();
					graphics.SetDisplayMode(Engine::DisplayMode::Borderless);
					graphics.SetWindowSize(0, 0);
				}
				graphics.SetFrameRate(true, 0);
				graphics.ApplyFrameRateLimit();
				user.Brightness = defaults.Brightness;
				user.FieldOfView = DefaultFieldOfView;
				break;
			case Tab::Controls:
				user.MouseSensitivity = defaults.MouseSensitivity;
				user.InvertMouseY = defaults.InvertMouseY;
				break;
			case Tab::Audio:
				user.MasterVolume = defaults.MasterVolume;
				user.EffectsVolume = defaults.EffectsVolume;
				break;
			default:
				return;
			}
			UserSettings::Instance().Set(user);
		}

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

		void OptionsScreen::FinishDisplayConfirm(bool keep)
		{
			if (!keep) {
				GraphicsSettings& graphics = GraphicsSettings::Instance();
				graphics.SetDisplayMode(m_confirm.PreviousMode);
				graphics.SetWindowSize(m_confirm.PreviousWidth, m_confirm.PreviousHeight);
			}
			m_confirm.IsActive = false;
		}

		// ---------------------------------------------------------------------------------------------
		// 入力と動き
		// ---------------------------------------------------------------------------------------------

		void OptionsScreen::SelectTab(int tab)
		{
			const int count = static_cast<int>(Tab::Count);
			m_tab = ((tab % count) + count) % count;
			m_rowHighlight.assign(GetRows().size(), 0.0f);
			m_draggingRow = -1;
			m_repeat.Reset();
			SelectRow(0, true);
		}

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

		ImVec2 OptionsScreen::MouseCanvasPosition()
		{
			const Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			return ComputeWindowLayout().ToCanvas(static_cast<float>(input.GetMouseX()), static_cast<float>(input.GetMouseY()));
		}

		float OptionsScreen::GetRowCenterY(int row) const noexcept
		{
			return RowFirstY + RowSpacing * static_cast<float>(row);
		}

		float OptionsScreen::GetTabWidth(int tab) const
		{
			const auto& image = m_images[static_cast<std::size_t>(Image::TabGraphics) + static_cast<std::size_t>(tab)];
			return image ? static_cast<float>(image->GetWidth()) / TabImageScale * TabDrawScale : 100.0f;
		}

		float OptionsScreen::GetTabLeft(int tab) const
		{
			float left = TabFirstLeft;
			for (int i = 0; i < tab; ++i) {
				left += GetTabWidth(i) + TabGap;
			}
			return left;
		}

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

		void OptionsScreen::Update(float deltaTime)
		{
			if (!m_isOpen) {
				return;
			}
			const bool hasTime = std::isfinite(deltaTime) && deltaTime > 0.0f;
			if (hasTime) {
				m_seconds = std::fmod(m_seconds + deltaTime, 3600.0f);
				m_openSeconds = (std::min)(m_openSeconds + deltaTime, OpenSeconds);
			}

			// 明るさの調整画面を出している間は、そちらが入力を受け取る（ESC も、そちらを閉じるだけ）。
			if (m_brightness.IsOpen()) {
				m_brightness.Update(deltaTime);
				if (!m_brightness.IsOpen() && m_closeWithBrightness) {
					m_closeWithBrightness = false;
					m_isOpen = false;
				}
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
				HandleConfirmInput();
				return;
			}
			HandleInput(deltaTime);
		}

		void OptionsScreen::HandleConfirmInput()
		{
			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			if (input.IsKeyTriggered(DIK_ESCAPE)) {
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
				FinishDisplayConfirm(m_confirm.KeepSelected);
				return;
			}
			// マウス：左が「このままにする」、右が「元に戻す」。
			const ImVec2 point = MouseCanvasPosition();
			const bool mouseMoved = input.GetMouseDeltaX() != 0 || input.GetMouseDeltaY() != 0;
			int hovered = -1;
			if (std::abs(point.y - ConfirmButtonY) <= ConfirmButtonHalfHeight) {
				if (std::abs(point.x - (CanvasWidth * 0.5f - ConfirmButtonOffset)) <= ConfirmButtonHalfWidth) {
					hovered = 1;
				}
				else if (std::abs(point.x - (CanvasWidth * 0.5f + ConfirmButtonOffset)) <= ConfirmButtonHalfWidth) {
					hovered = 0;
				}
			}
			if (hovered >= 0 && mouseMoved) {
				m_confirm.KeepSelected = hovered == 1;
			}
			if (hovered >= 0 && input.IsMouseTriggered(Engine::Manager::InputManager::LEFT)) {
				FinishDisplayConfirm(hovered == 1);
			}
		}

		void OptionsScreen::HandleInput(float deltaTime)
		{
			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			using Engine::Manager::InputManager;
			if (input.IsKeyTriggered(DIK_ESCAPE)) {
				Close();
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

		void OptionsScreen::DrawRow(ImDrawList& drawList, const CanvasLayout& layout, int row, float opacity) const
		{
			const Setting setting = GetRows()[static_cast<std::size_t>(row)];
			const float y = GetRowCenterY(row);
			const float amount = row < static_cast<int>(m_rowHighlight.size()) ? m_rowHighlight[static_cast<std::size_t>(row)] : 0.0f;
			const float rowOpacity = opacity * (IsEnabled(setting) ? 1.0f : DisabledOpacity);
			DrawBand(drawList, layout, RowLeft, RowRight, y, RowBandHalfHeight, amount, opacity, row == m_row);

			// 帯の上では、字も値も黒っぽいインクの色にする。
			const ImU32 labelColor = ToColor(Lerp(UnselectedColor, SelectedColor, amount), rowOpacity);
			const ImU32 valueColor = ToColor(Lerp(ValueColor, SelectedColor, amount), rowOpacity);
			PutText(drawList, layout, LabelX, y, LabelFontSize, labelColor, LabelOf(setting), 0.0f);

			switch (KindOf(setting)) {
			case RowKind::Choice:
			case RowKind::Toggle: {
				PutText(drawList, layout, ValueCenterX, y, ValueFontSize, valueColor, CurrentText(setting).c_str(), 0.5f);
				// 端の選択肢では、その先の矢印を薄くする（入り切りは、どちらでも切り替わるので薄くしない）。
				const int current = CurrentChoice(setting);
				const int count = static_cast<int>(ChoicesOf(setting).size());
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
				const float value = GetSliderValue(setting);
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
				PutText(drawList, layout, ValueCenterX, y, ValueFontSize, valueColor, CurrentText(setting).c_str(), 0.5f);
				DrawArrow(drawList, layout, ValueCenterX + ArrowOffset, y, 1, ToColor(Lerp(BandColor, SelectedColor, amount), rowOpacity));
				break;
			}
		}

		void OptionsScreen::DrawFooter(ImDrawList& drawList, const CanvasLayout& layout, float opacity) const
		{
			drawList.AddRectFilled(layout.ToScreen(RowLeft, FooterLineY), layout.ToScreen(RowRight, FooterLineY + 1.0f), ToColor(LineColor, opacity));
			// 選んでいる項目の説明（長い時は折り返す）。
			const float fontSize = DescriptionFontSize * layout.Scale;
			const ImVec2 position = layout.ToScreen(LabelX, DescriptionTop);
			drawList.AddText(Engine::GameUI::GetInstructionFont(), fontSize, position, ToColor(ValueColor, opacity * 0.9f),
				DescriptionOf(GetSelectedSetting()), nullptr, (RowRight - LabelX) * layout.Scale);
			PutText(drawList, layout, CanvasWidth * 0.5f, HintY, HintFontSize, ToColor(SubTextColor, opacity), HintText, 0.5f);
		}

		void OptionsScreen::DrawConfirm(ImDrawList& drawList, const CanvasLayout& layout, ImVec2 viewportMin, ImVec2 viewportMax, float opacity) const
		{
			drawList.AddRectFilled(viewportMin, viewportMax, ToColor(ImVec4(0.0f, 0.0f, 0.0f, 0.5f), opacity));
			const float centerX = CanvasWidth * 0.5f;
			drawList.AddRectFilled(layout.ToScreen(centerX - ConfirmHalfWidth, ConfirmTop), layout.ToScreen(centerX + ConfirmHalfWidth, ConfirmBottom),
				ToColor(PanelColor, opacity));
			drawList.AddRect(layout.ToScreen(centerX - ConfirmHalfWidth, ConfirmTop), layout.ToScreen(centerX + ConfirmHalfWidth, ConfirmBottom),
				ToColor(LineColor, opacity));
			PutText(drawList, layout, centerX, ConfirmTitleY, LabelFontSize, ToColor(ValueColor, opacity), "この表示のままにしますか？", 0.5f);
			char count[64];
			std::snprintf(count, sizeof(count), "%d 秒で元に戻します", static_cast<int>(std::ceil((std::max)(m_confirm.RemainingSeconds, 0.0f))));
			PutText(drawList, layout, centerX, ConfirmCountY, DescriptionFontSize, ToColor(SubTextColor, opacity), count, 0.5f);

			const struct {
				float X;
				const char* Text;
				bool Selected;
			} buttons[] = {
				{ centerX - ConfirmButtonOffset, "このままにする", m_confirm.KeepSelected },
				{ centerX + ConfirmButtonOffset, "元に戻す", !m_confirm.KeepSelected },
			};
			for (const auto& button : buttons) {
				DrawBand(drawList, layout, button.X - ConfirmButtonHalfWidth, button.X + ConfirmButtonHalfWidth, ConfirmButtonY, RowBandHalfHeight,
					button.Selected ? 1.0f : 0.0f, opacity, button.Selected);
				PutText(drawList, layout, button.X, ConfirmButtonY, ValueFontSize,
					ToColor(button.Selected ? SelectedColor : UnselectedColor, opacity), button.Text, 0.5f);
			}
		}

		void OptionsScreen::Draw(ImDrawList& drawList, const CanvasLayout& layout, ImVec2 viewportMin, ImVec2 viewportMax, float opacity) const
		{
			if (!m_isOpen) {
				return;
			}
			if (m_brightness.IsOpen()) {
				m_brightness.Draw(drawList, layout, viewportMin, viewportMax, opacity);
				return;
			}
			// 開く時に、ふわっと出る。
			const float open = OpenSeconds > 0.0f ? std::clamp(m_openSeconds / OpenSeconds, 0.0f, 1.0f) : 1.0f;
			const float alpha = opacity * (1.0f - (1.0f - open) * (1.0f - open));

			// 後ろの絵（タイトル画面・止めた場面）を暗くする。
			drawList.AddRectFilled(viewportMin, viewportMax, ToColor(ImVec4(0.0f, 0.0f, 0.0f, VeilOpacity), alpha));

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
				DrawRow(drawList, layout, i, alpha);
			}
			DrawFooter(drawList, layout, alpha);
			if (m_confirm.IsActive) {
				DrawConfirm(drawList, layout, viewportMin, viewportMax, alpha);
			}
		}
	} // namespace UI
} // namespace Game
