#include "BrightnessCalibration.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>

#include "../../Core/UserSettings/UserSettings.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Resource/Texture/TextureResource.h"
#include "../../../Engine/Utility/GameUI/GameUI.h"

namespace Game {
	namespace UI {
		namespace {
			// 開く・閉じる時に薄れる秒数（企画書「画面の切り替わり」）。
			constexpr float FadeInSeconds = 0.25f;
			constexpr float FadeOutSeconds = 0.3f;
			// 置き方（1280x720の絵の座標）。
			constexpr float CenterX = 640.0f;
			constexpr float TitleY = 140.0f;
			constexpr float TitleFontSize = 34.0f;
			constexpr float MarkY = 316.0f;
			constexpr float MarkSpacing = 210.0f;
			constexpr float MarkRadius = 54.0f;
			constexpr float InstructionY = 430.0f;
			constexpr float InstructionFontSize = 21.0f;
			constexpr float SliderY = 500.0f;
			constexpr float SliderHalfWidth = 220.0f;
			constexpr float SliderHitHalfHeight = 18.0f;
			constexpr float SliderTrackHeight = 4.0f;
			constexpr float SliderKnobRadius = 9.0f;
			constexpr float ValueFontSize = 19.0f;
			constexpr float DecideY = 580.0f;
			constexpr float DecideFontSize = 22.0f;
			constexpr float DecideHalfWidth = 90.0f;
			constexpr float DecideHalfHeight = 26.0f;
			constexpr float HintY = 668.0f;
			constexpr float HintFontSize = 17.0f;
			// 明るさは、ガンマの値をそのまま見せず、0〜100 の整数で見せる（真ん中の 50 が何もしない 1）。
			// 0〜50 で下限〜1、50〜100 で 1〜上限へ、それぞれまっすぐ変える。
			constexpr float LevelMaximum = 100.0f;
			constexpr float LevelMiddle = 50.0f;
			// 1回の左右・ホイールで変える量（0〜100 の段で）。
			constexpr float Step = 2.0f;
			constexpr float PulseHertz = 1.2f;
			constexpr float PulseDepth = 0.12f;
			const ImVec4 TextColor(214.0f / 255.0f, 218.0f / 255.0f, 214.0f / 255.0f, 1.0f);
			const ImVec4 SubTextColor(150.0f / 255.0f, 158.0f / 255.0f, 164.0f / 255.0f, 1.0f);
			const ImVec4 TrackColor(90.0f / 255.0f, 96.0f / 255.0f, 100.0f / 255.0f, 1.0f);
			const ImVec4 AccentColor(240.0f / 255.0f, 190.0f / 255.0f, 95.0f / 255.0f, 0.95f);
			const ImVec4 InkColor(22.0f / 255.0f, 19.0f / 255.0f, 12.0f / 255.0f, 1.0f);

			constexpr const char* TitleText = "明るさの調整";
			constexpr const char* InstructionText = "真ん中のマークがうっすら見え、右のマークが見えない明るさに合わせてください";
			constexpr const char* DecideText = "決定";
			constexpr const char* HintFromOptions = "←→ 調整　　Enter 決定　　Esc 戻る";
			constexpr const char* HintFirstRun = "←→ 調整　　Enter 決定　　Esc このまま進む";

			// 文字を、中心(x, y)（絵の座標）に置く。
			void DrawCenteredText(ImDrawList& drawList, const CanvasLayout& layout, float x, float y, float size, ImU32 color, const char* text)
			{
				ImFont* font = Engine::GameUI::GetMenuFont();
				const float fontSize = size * layout.Scale;
				const ImVec2 textSize = font ? font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text) : ImVec2(0.0f, 0.0f);
				const ImVec2 center = layout.ToScreen(x, y);
				// 左上を画面の画素にそろえる（半端な位置だと、字がぼやけて見える）。
				drawList.AddText(font, fontSize, ImVec2(std::round(center.x - textSize.x * 0.5f), std::round(center.y - textSize.y * 0.5f)), color, text);
			}

			// 明るさ（ガンマ）を、0〜100 の段にする（整数に丸める）。
			float LevelOf(float brightness) noexcept
			{
				const float level = brightness < 1.0f
					? LevelMiddle * (brightness - UserSettings::MinimumBrightness) / (1.0f - UserSettings::MinimumBrightness)
					: LevelMiddle + (LevelMaximum - LevelMiddle) * (brightness - 1.0f) / (UserSettings::MaximumBrightness - 1.0f);
				return std::clamp(std::round(level), 0.0f, LevelMaximum);
			}

			// 0〜100 の段（整数に丸める）から、明るさ（ガンマ）を決める。
			float BrightnessOf(float level) noexcept
			{
				level = std::clamp(std::round(level), 0.0f, LevelMaximum);
				return level < LevelMiddle
					? UserSettings::MinimumBrightness + (1.0f - UserSettings::MinimumBrightness) * level / LevelMiddle
					: 1.0f + (UserSettings::MaximumBrightness - 1.0f) * (level - LevelMiddle) / (LevelMaximum - LevelMiddle);
			}
		}

		float BrightnessCalibration::ToDisplayValue(float level, float brightness) noexcept
		{
			// PostProcessRenderer のトーンマップと同じ式：明るさのガンマを掛けてから、sRGB へ直す。
			float value = std::clamp(level, 0.0f, 1.0f);
			if (brightness > 0.0f && brightness != 1.0f) {
				value = std::pow(value, 1.0f / brightness);
			}
			return value <= 0.0031308f ? value * 12.92f : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
		}

		const char* BrightnessCalibration::GetAllText()
		{
			static const std::string text = std::string(TitleText) + InstructionText + DecideText + HintFromOptions + HintFirstRun;
			return text.c_str();
		}

		float BrightnessCalibration::SliderLeft() noexcept
		{
			return CenterX - SliderHalfWidth;
		}

		float BrightnessCalibration::SliderRight() noexcept
		{
			return CenterX + SliderHalfWidth;
		}

		void BrightnessCalibration::Open(Mode mode)
		{
			m_mode = mode;
			m_originalBrightness = UserSettings::Instance().Get().Brightness;
			m_isDragging = false;
			m_repeat.Reset();
			m_seconds = 0.0f;
			m_isOpen = true;
			// 初めての起動は、黒い画面からそのまま出す（タイトルの絵を透かさない）。
			if (mode == Mode::FirstRun) {
				m_visibility = 1.0f;
			}
		}

		float BrightnessCalibration::GetVisibility() const noexcept
		{
			return 1.0f - (1.0f - m_visibility) * (1.0f - m_visibility);
		}

		void BrightnessCalibration::SetBrightness(float brightness)
		{
			UserSettingsData data = UserSettings::Instance().Get();
			data.Brightness = brightness;
			UserSettings::Instance().Set(data);
		}

		void BrightnessCalibration::Finish(bool accept)
		{
			UserSettingsData data = UserSettings::Instance().Get();
			if (!accept) {
				data.Brightness = m_originalBrightness;
			}
			// 初めての起動では、ESC で済ませても、次からは出さない（初めの値のまま進む）。
			if (accept || m_mode == Mode::FirstRun) {
				data.BrightnessCalibrated = true;
			}
			UserSettings::Instance().Set(data);
			// 決めた時（設定画面から開いた時も、設定画面の適用を待たない）と、初めての起動の時は、その場で保存する。
			if ((accept || m_mode == Mode::FirstRun) && UserSettings::Instance().IsPersistent()) {
				UserSettings::Instance().Save();
			}
			m_isDragging = false;
			m_isOpen = false;
		}

		void BrightnessCalibration::Update(float deltaTime)
		{
			if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
				m_seconds = std::fmod(m_seconds + deltaTime, 3600.0f);
				m_visibility = m_isOpen ? (std::min)(m_visibility + deltaTime / FadeInSeconds, 1.0f)
					: (std::max)(m_visibility - deltaTime / FadeOutSeconds, 0.0f);
			}
			if (!m_isOpen) {
				return;
			}
			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			if (input.IsKeyTriggered(DIK_ESCAPE)) {
				Finish(false);
				return;
			}
			if (input.IsKeyTriggered(DIK_RETURN) || input.IsKeyTriggered(DIK_NUMPADENTER) || input.IsKeyTriggered(DIK_SPACE)) {
				Finish(true);
				return;
			}

			const float current = LevelOf(UserSettings::Instance().Get().Brightness);
			const int direction = m_repeat.Update(deltaTime,
				input.IsKeyPressed(DIK_LEFT) || input.IsKeyPressed(DIK_A), input.IsKeyPressed(DIK_RIGHT) || input.IsKeyPressed(DIK_D),
				input.IsKeyTriggered(DIK_LEFT) || input.IsKeyTriggered(DIK_A), input.IsKeyTriggered(DIK_RIGHT) || input.IsKeyTriggered(DIK_D));
			if (direction != 0) {
				SetBrightness(BrightnessOf(current + Step * static_cast<float>(direction)));
			}
			const int wheel = input.GetMouseWheel();
			if (wheel != 0) {
				SetBrightness(BrightnessOf(LevelOf(UserSettings::Instance().Get().Brightness) + Step * (wheel > 0 ? 1.0f : -1.0f)));
			}

			const ImVec2 mouse = ComputeWindowLayout().ToCanvas(static_cast<float>(input.GetMouseX()), static_cast<float>(input.GetMouseY()));
			if (input.IsMouseTriggered(Engine::Manager::InputManager::LEFT)) {
				if (std::abs(mouse.y - SliderY) <= SliderHitHalfHeight && mouse.x >= SliderLeft() - SliderKnobRadius &&
					mouse.x <= SliderRight() + SliderKnobRadius) {
					m_isDragging = true;
				}
				else if (std::abs(mouse.y - DecideY) <= DecideHalfHeight && std::abs(mouse.x - CenterX) <= DecideHalfWidth) {
					Finish(true);
					return;
				}
			}
			if (m_isDragging) {
				if (!input.IsMousePressed(Engine::Manager::InputManager::LEFT)) {
					m_isDragging = false;
				}
				else {
					const float ratio = std::clamp((mouse.x - SliderLeft()) / (SliderRight() - SliderLeft()), 0.0f, 1.0f);
					SetBrightness(BrightnessOf(ratio * LevelMaximum));
				}
			}
		}

		void BrightnessCalibration::Draw(ImDrawList& drawList, const CanvasLayout& layout, ImVec2 viewportMin, ImVec2 viewportMax, float opacity) const
		{
			if (!IsVisible()) {
				return;
			}
			opacity *= GetVisibility();
			// 黒い画面（後ろの絵は見せない。マークの見え方が、後ろの明るさに左右されないように）。
			drawList.AddRectFilled(viewportMin, viewportMax, ToColor(ImVec4(0.0f, 0.0f, 0.0f, 1.0f), opacity));

			const float brightness = UserSettings::Instance().Get().Brightness;
			DrawCenteredText(drawList, layout, CenterX, TitleY, TitleFontSize, ToColor(TextColor, opacity), TitleText);

			// 暗さの違うマーク（左・真ん中・右）。色は、今の明るさを掛けた時にゲームの画面で出る色。
			for (int i = 0; i < 3; ++i) {
				const float value = ToDisplayValue(MarkLevels[i], brightness);
				const ImVec2 center = layout.ToScreen(CenterX + MarkSpacing * static_cast<float>(i - 1), MarkY);
				drawList.AddCircleFilled(center, MarkRadius * layout.Scale, ToColor(ImVec4(value, value, value, 1.0f), opacity), 48);
			}

			DrawCenteredText(drawList, layout, CenterX, InstructionY, InstructionFontSize, ToColor(SubTextColor, opacity), InstructionText);

			// スライダー（左が暗い、右が明るい）。
			const float level = LevelOf(brightness);
			const float ratio = level / LevelMaximum;
			const float knobX = SliderLeft() + (SliderRight() - SliderLeft()) * ratio;
			drawList.AddRectFilled(layout.ToScreen(SliderLeft(), SliderY - SliderTrackHeight * 0.5f),
				layout.ToScreen(SliderRight(), SliderY + SliderTrackHeight * 0.5f), ToColor(TrackColor, opacity));
			drawList.AddRectFilled(layout.ToScreen(SliderLeft(), SliderY - SliderTrackHeight * 0.5f),
				layout.ToScreen(knobX, SliderY + SliderTrackHeight * 0.5f), ToColor(AccentColor, opacity));
			drawList.AddCircleFilled(layout.ToScreen(knobX, SliderY), SliderKnobRadius * layout.Scale, ToColor(AccentColor, opacity), 24);
			char value[16];
			std::snprintf(value, sizeof(value), "%.0f", level);
			DrawCenteredText(drawList, layout, SliderRight() + 56.0f, SliderY, ValueFontSize, ToColor(SubTextColor, opacity), value);

			// 「決定」（ほかのメニューと同じ、琥珀色の吹き付けの帯の上に黒い字）。
			const float pulse = 1.0f - PulseDepth * (0.5f - 0.5f * std::cos(m_seconds * PulseHertz * 6.2831853f));
			if (const ImTextureID band = ToTextureId(m_band)) {
				drawList.AddImage(band, layout.ToScreen(CenterX - DecideHalfWidth, DecideY - DecideHalfHeight * 1.27f),
					layout.ToScreen(CenterX + DecideHalfWidth, DecideY + DecideHalfHeight * 1.27f),
					ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), ToColor(AccentColor, pulse * opacity));
			}
			else {
				drawList.AddRectFilled(layout.ToScreen(CenterX - DecideHalfWidth, DecideY - DecideHalfHeight * 0.6f),
					layout.ToScreen(CenterX + DecideHalfWidth, DecideY + DecideHalfHeight * 0.6f), ToColor(AccentColor, pulse * opacity));
			}
			DrawCenteredText(drawList, layout, CenterX, DecideY, DecideFontSize, ToColor(InkColor, opacity), DecideText);

			DrawCenteredText(drawList, layout, CenterX, HintY, HintFontSize, ToColor(SubTextColor, opacity),
				m_mode == Mode::FirstRun ? HintFirstRun : HintFromOptions);
		}
	} // namespace UI
} // namespace Game
