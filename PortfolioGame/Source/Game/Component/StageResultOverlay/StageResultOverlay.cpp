#include "StageResultOverlay.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>

#include "../StageFlow/StageFlow.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/DebugUI.h"
#include "../../../Library/Imgui/imgui_internal.h"	// 字の色を上下でぼかす（ShadeVertsLinearColorGradientKeepAlpha）

namespace Game {
	namespace Component {
		namespace {
			constexpr float DefaultFadeDuration = 0.5f;
			constexpr float MaximumBackgroundOpacity = 0.6f;
			constexpr float RetryInstructionSpacing = 24.0f;
			constexpr const char* DownMessage = "GAME OVER";
			constexpr const char* ClearedMessage = "クリア";
			// 案内は英字だけにする（1字ずつ並べるので、1字が1バイトの字に限る）。
			constexpr const char* RetryInstruction = "PRESS R TO RETRY";
			// 案内の字の間（字の大きさに対する割合）と色。色は真っ白にせず、少し暗くして見出しより目立たせない。
			constexpr float RetryInstructionTrackingRatio = 0.2f;
			constexpr ImVec4 RetryInstructionColor(0.86f, 0.82f, 0.8f, 1.0f);
			// 案内がふわっと出るまでの秒数。
			constexpr float RetryInstructionFadeInSeconds = 0.4f;
			// 明滅の1回の秒数と、いちばん暗い時の不透明度。
			constexpr float RetryInstructionPulseSeconds = 1.8f;
			constexpr float RetryInstructionMinimumOpacity = 0.35f;
			// 倒れた時の見出しは、画面の幅のこの割合まで（Nosiferは横に広い字体なので、狭い画面でははみ出さないよう縮める）。
			constexpr float DownTitleMaxWidthRatio = 0.84f;
			// 倒れた時の見出しの字の大きさの上限（画面の高さに対する割合）。
			constexpr float DownTitleMaxHeightRatio = 0.21f;
			// 見出しの中心の高さ（画面の上からの割合）。垂れる血と案内の分、少し上に置く。
			constexpr float DownTitleCenterRatio = 0.42f;
			// 出始めの大きさ（倍）。暗転の間にこの大きさから縮み、叩きつけるように止まる。
			constexpr float DownTitleSlamScale = 1.6f;
			// 叩きつけた後、飛び散った血が広がり切るまでの秒数。
			constexpr float SplatterSpreadSeconds = 0.15f;
			// 字から垂れる血（字体にもともとある短い垂れに、長く伸びていく物を足す）。字ごとに垂らす割合と、
			// いちばん長い物の長さ（字の大きさに対する割合）。
			constexpr float DripChance = 0.6f;
			constexpr float DripMaxLengthRatio = 0.7f;
			// 字の上と下の色（上は鮮やかな血、下は固まりかけた暗い血）。垂れる血は下の色から始まる。
			constexpr ImVec4 BloodTopColor(0.88f, 0.06f, 0.05f, 1.0f);
			constexpr ImVec4 BloodBottomColor(0.38f, 0.0f, 0.01f, 1.0f);
			constexpr ImVec4 DripTipColor(0.24f, 0.0f, 0.01f, 1.0f);
			// 字と垂れる血の縁取り（赤く暗い画面の上でも、形が読めるように）。
			constexpr ImVec4 BloodOutlineColor(0.04f, 0.0f, 0.0f, 0.9f);
			// 字の後ろに飛び散った血（字より暗くして、字を読みにくくしない）。
			constexpr ImVec4 SplatterColor(0.3f, 0.0f, 0.01f, 0.8f);
			// 垂れた血の先の、濡れた光り。
			constexpr ImVec4 WetHighlightColor(1.0f, 0.55f, 0.5f, 0.35f);
			// クリアの見出しは、成功と分かる明るい黄色にする。
			constexpr ImVec4 ClearedTitleColor(1.0f, 0.9f, 0.35f, 1.0f);

			// 0〜1の決まった値（同じ番号なら毎回同じ）。血の形を、毎フレーム同じに描くための乱数。
			float Hash01(unsigned int n) noexcept
			{
				n = (n << 13u) ^ n;
				n = n * (n * n * 15731u + 789221u) + 1376312589u;
				return static_cast<float>(n & 0x7fffffffu) / 2147483647.0f;
			}

			// 速く動き出して、ゆっくり止まる（0〜1）。
			float EaseOutCubic(float t) noexcept
			{
				const float u = 1.0f - std::clamp(t, 0.0f, 1.0f);
				return 1.0f - u * u * u;
			}

			ImU32 ToColor(const ImVec4& color, float opacity) noexcept
			{
				return ImGui::ColorConvertFloat4ToU32(ImVec4(color.x, color.y, color.z, color.w * opacity));
			}
		}

		const char* StageResultOverlay::GetTitleText() noexcept
		{
			static const std::string text = std::string(DownMessage) + ClearedMessage;
			return text.c_str();
		}

		const char* StageResultOverlay::GetDownTitleText() noexcept
		{
			return DownMessage;
		}

		const char* StageResultOverlay::GetInstructionText() noexcept
		{
			return RetryInstruction;
		}

		StageResultOverlay::StageResultOverlay(float fadeDuration) noexcept
			: m_fadeDuration(
				std::isfinite(fadeDuration) && fadeDuration > 0.0f
					? fadeDuration
					: DefaultFadeDuration)
		{
		}

		void StageResultOverlay::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_stageFlow = owner
				? owner->GetComponent<StageFlow>()
				: nullptr;
			if (!m_stageFlow) {
				Engine::LogError("StageResultOverlayには、先に追加したStageFlowが必要です。");
				SetActive(false);
				return;
			}

			// 大見出しのFontは字を絞っている。出す文言の字が入っていなければ、画面では代わりの字になるので知らせる
			// （見出しに漢字を足して、GetTitleTextへ入れ忘れた時など）。
			const int missingTitle = Engine::DebugUI::CountMissingGlyphs(Engine::DebugUI::GetOverlayTitleFont(), GetTitleText());
			const int missingInstruction = Engine::DebugUI::CountMissingGlyphs(Engine::DebugUI::GetOverlayInstructionFont(), GetInstructionText());
			// 倒れた時の見出しのホラー調の字体（読めなかった時は、大見出しのFontで代わりに描くので数えない）。
			const int missingHorror = Engine::DebugUI::CountMissingGlyphs(Engine::DebugUI::GetOverlayHorrorFont(), GetDownTitleText());
			if (missingTitle > 0 || missingInstruction > 0 || missingHorror > 0) {
				Engine::LogError("結果の表示に、Fontが持っていない字があります（見出し " + std::to_string(missingTitle) +
					" 字・案内 " + std::to_string(missingInstruction) +
					" 字・倒れた時の見出し " + std::to_string(missingHorror) + " 字）。見出しの字は、StageResultOverlay::GetTitleTextへ入れてください。");
			}

			// 製品表示専用リストへ登録し、Debug Windowとは独立した描画順で呼び出してもらう。
			m_overlayFunctionId = Engine::DebugUI::RegisterOverlayFunction(
				[this]() {
					DrawOverlay();
				});
		}

		void StageResultOverlay::LateUpdate(float deltaTime)
		{
			if (!m_stageFlow || !m_stageFlow->IsFinished()) {
				// Scene生成直後は必ず非表示から始め、古いSceneの進行率を持ち越さない。
				m_elapsedTime = 0.0f;
				m_delayElapsed = 0.0f;
				m_shownSeconds = 0.0f;
				m_afterFadeSeconds = 0.0f;
				m_opacity = 0.0f;
				m_isVisible = false;
				return;
			}

			// 倒れた時は、倒れる動きと赤く暗くなる画面を先に見せてから、結果を出し始める。
			if (m_stageFlow->GetResult() == StageFlow::Result::Down && m_delayElapsed < m_downDelaySeconds) {
				if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
					m_delayElapsed += deltaTime;
				}
				if (m_delayElapsed < m_downDelaySeconds) {
					return;
				}
			}

			// StageFlowは同じGameObjectで先にLateUpdateするので、決着したフレームから表示を始められる。
			m_isVisible = true;
			if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
				// 血が垂れ切った後は使わないので、長く出したままでも増え続けないよう止める。
				m_shownSeconds = (std::min)(m_shownSeconds + deltaTime, 60.0f);
			}
			if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			if (m_opacity >= 1.0f) {
				// 暗転し終わった後の秒数（案内を出すまでの間）。案内が出た後は使わないので、増え続けないよう止める。
				m_afterFadeSeconds = (std::min)(m_afterFadeSeconds + deltaTime, m_instructionDelaySeconds + 60.0f);
				return;
			}
			m_elapsedTime = (std::min)(m_elapsedTime + deltaTime, m_fadeDuration);
			// 秒数が0以下なら（手で書いたJSONなど）、すぐに出し切る（0で割って不透明度をNaNにしない）。
			m_opacity = m_fadeDuration > 0.0f ? std::clamp(m_elapsedTime / m_fadeDuration, 0.0f, 1.0f) : 1.0f;
		}

		void StageResultOverlay::Uninit()
		{
			// DebugUI終了後に呼ばれても解除APIは安全に何もしない。
			Engine::DebugUI::UnregisterOverlayFunction(m_overlayFunctionId);
			m_overlayFunctionId = Engine::InvalidDebugFunctionId;
			m_stageFlow = nullptr;
			m_elapsedTime = 0.0f;
			m_delayElapsed = 0.0f;
			m_shownSeconds = 0.0f;
			m_afterFadeSeconds = 0.0f;
			m_opacity = 0.0f;
			m_isVisible = false;
		}

		void StageResultOverlay::DrawOverlay()
		{
			if (!m_isVisible || m_opacity <= 0.0f || !m_stageFlow || !ImGui::GetCurrentContext()) {
				return;
			}
			ImGuiViewport* viewport = ImGui::GetMainViewport();
			if (!viewport || viewport->Size.x <= 0.0f || viewport->Size.y <= 0.0f) {
				return;
			}

			const bool isCleared = m_stageFlow->GetResult() == StageFlow::Result::Cleared;

			// 現在のViewport全体へ追従させ、解像度変更後も画面中央を保つ。
			ImGui::SetNextWindowPos(viewport->Pos);
			ImGui::SetNextWindowSize(viewport->Size);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
			ImGui::PushStyleColor(
				ImGuiCol_WindowBg,
				ImVec4(0.0f, 0.0f, 0.0f, MaximumBackgroundOpacity * m_opacity));

			constexpr ImGuiWindowFlags WindowFlags =
				ImGuiWindowFlags_NoDecoration |
				ImGuiWindowFlags_NoMove |
				ImGuiWindowFlags_NoSavedSettings |
				ImGuiWindowFlags_NoInputs |
				ImGuiWindowFlags_NoNav |
				ImGuiWindowFlags_NoBringToFrontOnFocus |
				ImGuiWindowFlags_NoFocusOnAppearing;

			if (ImGui::Begin("##StageResultOverlay", nullptr, WindowFlags)) {
				// リトライの案内を置く高さ（窓の中の位置）。
				float instructionY = 0.0f;
				if (isCleared) {
					ImFont* titleFont = Engine::DebugUI::GetOverlayTitleFont();
					if (titleFont) {
						ImGui::PushFont(titleFont);
					}
					const ImVec2 titleSize = ImGui::CalcTextSize(ClearedMessage);
					const ImVec2 titlePosition(
						(std::max)(0.0f, (viewport->Size.x - titleSize.x) * 0.5f),
						(std::max)(0.0f, (viewport->Size.y - titleSize.y) * 0.5f));
					ImGui::SetCursorPos(titlePosition);
					ImVec4 titleColor = ClearedTitleColor;
					titleColor.w = m_opacity;
					ImGui::PushStyleColor(ImGuiCol_Text, titleColor);
					ImGui::TextUnformatted(ClearedMessage);
					ImGui::PopStyleColor();
					if (titleFont) {
						ImGui::PopFont();
					}
					instructionY = titlePosition.y + titleSize.y + RetryInstructionSpacing;
				}
				else {
					// 血の垂れるホラー調の「GAME OVER」。
					instructionY = DrawDownTitle(viewport->Pos.x, viewport->Pos.y, viewport->Size.x, viewport->Size.y) - viewport->Pos.y;
				}

				if (IsInstructionShown()) {
					// 暗転し終わって間を置いてから案内を出し、途中のR入力を誘わないようにする。
					// 字の間を広げて並べ、ふわっと出してから、ゆっくり明滅させる。
					ImFont* instructionFont = Engine::DebugUI::GetOverlayInstructionFont();
					if (!instructionFont) {
						instructionFont = ImGui::GetFont();
					}
					const float fontSize = instructionFont->FontSize;
					const float tracking = fontSize * RetryInstructionTrackingRatio;
					float instructionWidth = 0.0f;
					for (const char* c = RetryInstruction; *c; ++c) {
						instructionWidth += instructionFont->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, c, c + 1).x + (c[1] ? tracking : 0.0f);
					}
					const float instructionSeconds = (std::max)(0.0f, m_afterFadeSeconds - m_instructionDelaySeconds);
					const float fadeIn = std::clamp(instructionSeconds / RetryInstructionFadeInSeconds, 0.0f, 1.0f);
					const float pulseSeconds = (std::max)(0.0f, instructionSeconds - RetryInstructionFadeInSeconds);
					const float pulse = 0.5f + 0.5f * std::cos(pulseSeconds / RetryInstructionPulseSeconds * 6.2831853f);
					ImVec4 instructionColor = RetryInstructionColor;
					instructionColor.w *= fadeIn * (RetryInstructionMinimumOpacity + (1.0f - RetryInstructionMinimumOpacity) * pulse);
					const ImU32 color = ImGui::ColorConvertFloat4ToU32(instructionColor);
					ImDrawList* drawList = ImGui::GetWindowDrawList();
					float x = viewport->Pos.x + (std::max)(0.0f, (viewport->Size.x - instructionWidth) * 0.5f);
					const float y = viewport->Pos.y + instructionY;
					for (const char* c = RetryInstruction; *c; ++c) {
						drawList->AddText(instructionFont, fontSize, ImVec2(std::floor(x), y), color, c, c + 1);
						x += instructionFont->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, c, c + 1).x + tracking;
					}
				}
			}
			ImGui::End();

			ImGui::PopStyleColor();
			ImGui::PopStyleVar(3);
		}

		float StageResultOverlay::DrawDownTitle(float viewportX, float viewportY, float viewportWidth, float viewportHeight) const
		{
			ImDrawList* drawList = ImGui::GetWindowDrawList();
			// ホラー調の字体が読めなかった時は、大見出しのFontで同じように描く。
			ImFont* font = Engine::DebugUI::GetOverlayHorrorFont();
			if (!font) {
				font = Engine::DebugUI::GetOverlayTitleFont();
			}
			if (!font) {
				font = ImGui::GetFont();
			}
			const float bakedSize = font->FontSize;
			const ImVec2 bakedTextSize = font->CalcTextSizeA(bakedSize, FLT_MAX, 0.0f, DownMessage);

			// 止まった時の字の大きさ。字の画像より大きくは描かない（ぼやける）。画面からはみ出さないよう縮める。
			float size = (std::min)(bakedSize, viewportHeight * DownTitleMaxHeightRatio);
			if (bakedTextSize.x > 0.0f) {
				size = (std::min)(size, viewportWidth * DownTitleMaxWidthRatio / bakedTextSize.x * bakedSize);
			}
			size = (std::max)(size, 1.0f);
			// 暗転の間に、大きい所から縮んで止まる（叩きつける）。
			const float slam = EaseOutCubic(m_opacity);
			const float drawSize = size * (DownTitleSlamScale + (1.0f - DownTitleSlamScale) * slam);
			const float scale = drawSize / bakedSize;
			const ImVec2 textSize(bakedTextSize.x * scale, bakedTextSize.y * scale);
			const ImVec2 center(viewportX + viewportWidth * 0.5f, viewportY + viewportHeight * DownTitleCenterRatio);
			const ImVec2 textPos(std::floor(center.x - textSize.x * 0.5f), std::floor(center.y - textSize.y * 0.5f));
			const float baselineY = textPos.y + font->Ascent * scale;
			const float opacity = m_opacity;

			// 字の上下の端（色を上下でぼかす範囲）。
			float glyphTop = FLT_MAX;
			float glyphBottom = -FLT_MAX;
			for (const char* c = DownMessage; *c; ++c) {
				if (const ImFontGlyph* glyph = font->FindGlyph(static_cast<ImWchar>(*c)); glyph && glyph->Visible) {
					glyphTop = (std::min)(glyphTop, glyph->Y0);
					glyphBottom = (std::max)(glyphBottom, glyph->Y1);
				}
			}
			if (glyphTop > glyphBottom) {
				glyphTop = 0.0f;
				glyphBottom = bakedSize;
			}

			// 叩きつけた瞬間に、字の後ろへ血が飛び散る。いくつかの円を重ねて、いびつな染みにする。
			const float splatter = EaseOutCubic((m_shownSeconds - m_fadeDuration * 0.85f) / SplatterSpreadSeconds);
			if (splatter > 0.0f) {
				const ImU32 splatterColor = ToColor(SplatterColor, opacity);
				constexpr int SplatterCount = 7;
				for (int i = 0; i < SplatterCount; ++i) {
					const unsigned int seed = 101u + static_cast<unsigned int>(i) * 31u;
					const ImVec2 blob(
						center.x + (Hash01(seed + 1u) - 0.5f) * textSize.x * 1.15f,
						center.y + (Hash01(seed + 2u) - 0.5f) * textSize.y * 1.3f);
					const float radius = size * (0.12f + 0.24f * Hash01(seed + 3u)) * splatter;
					drawList->AddCircleFilled(blob, radius * 0.8f, splatterColor, 24);
					// 染みのふち（いびつな膨らみ）。
					for (int k = 0; k < 7; ++k) {
						const unsigned int s = seed + 10u + static_cast<unsigned int>(k) * 5u;
						const float angle = Hash01(s) * 6.2831853f;
						const float reach = radius * (0.35f + 0.4f * Hash01(s + 2u));
						const float lump = radius * (0.3f + 0.35f * Hash01(s + 1u));
						drawList->AddCircleFilled(ImVec2(blob.x + std::cos(angle) * reach, blob.y + std::sin(angle) * reach), lump, splatterColor, 16);
					}
					// 1つの向きへ飛んだ細かい滴（遠いほど小さい）。
					const float sprayAngle = Hash01(seed + 7u) * 6.2831853f;
					for (int k = 0; k < 6; ++k) {
						const unsigned int s = seed + 50u + static_cast<unsigned int>(k) * 3u;
						const float angle = sprayAngle + (Hash01(s) - 0.5f) * 1.1f;
						const float t = static_cast<float>(k + 1) / 6.0f;
						const float distance = radius * (1.1f + 1.8f * t + 0.3f * Hash01(s + 1u));
						const float drop = (std::max)(1.0f, radius * (0.16f - 0.11f * t) * (0.6f + 0.6f * Hash01(s + 2u)));
						drawList->AddCircleFilled(ImVec2(blob.x + std::cos(angle) * distance, blob.y + std::sin(angle) * distance), drop, splatterColor, 12);
					}
				}
			}

			// 影と縁取り。
			drawList->AddText(font, drawSize, ImVec2(textPos.x, textPos.y + drawSize * 0.05f),
				ImGui::ColorConvertFloat4ToU32(ImVec4(0.0f, 0.0f, 0.0f, 0.75f * opacity)), DownMessage);
			const ImU32 outlineColor = ToColor(BloodOutlineColor, opacity);
			const float outline = (std::max)(1.0f, drawSize * 0.02f);
			for (int i = 0; i < 8; ++i) {
				const float angle = static_cast<float>(i) * 0.7853982f;
				drawList->AddText(font, drawSize,
					ImVec2(textPos.x + std::cos(angle) * outline, textPos.y + std::sin(angle) * outline),
					outlineColor, DownMessage);
			}

			// 叩きつけた後、字の下の端から血が垂れていく。字ごとに長さと速さを変える。
			const float dripTime = m_shownSeconds - m_fadeDuration;
			if (dripTime > 0.0f) {
				const ImU32 dripTop = ToColor(BloodBottomColor, opacity);
				const ImU32 dripTip = ToColor(DripTipColor, opacity);
				const ImU32 wetColor = ToColor(WetHighlightColor, opacity);
				float penX = textPos.x;
				unsigned int glyphIndex = 0;
				for (const char* c = DownMessage; *c; ++c, ++glyphIndex) {
					const ImFontGlyph* glyph = font->FindGlyph(static_cast<ImWchar>(*c));
					if (!glyph) {
						continue;
					}
					if (glyph->Visible && Hash01(glyphIndex * 13u + 5u) < DripChance) {
						{
							const unsigned int s = glyphIndex * 13u + 1u;
							const float fraction = 0.25f + 0.5f * Hash01(s);
							const float x = penX + (glyph->X0 + (glyph->X1 - glyph->X0) * fraction) * scale;
							const float width = drawSize * (0.045f + 0.035f * Hash01(s + 1u));
							const float lengthRandom = Hash01(s + 2u);
							const float maxLength = drawSize * DripMaxLengthRatio * (0.35f + 0.65f * lengthRandom);
							const float delay = 0.1f + 0.8f * Hash01(s + 3u);
							const float duration = 1.2f + 2.4f * Hash01(s + 4u);
							// 出始めは速く、だんだん遅くなって止まる（血が固まっていく）。
							const float progress = std::clamp((dripTime - delay) / duration, 0.0f, 1.0f);
							const float grow = 1.0f - (1.0f - progress) * (1.0f - progress);
							if (grow <= 0.0f) {
								continue;
							}
							const float top = baselineY - width * 1.5f;
							const float bottom = baselineY + maxLength * grow;
							const float half = width * 0.5f;
							const float bulb = width * 0.62f * (0.6f + 0.4f * grow);
							drawList->AddRectFilled(ImVec2(x - half - outline, top), ImVec2(x + half + outline, bottom), outlineColor, half);
							drawList->AddCircleFilled(ImVec2(x, bottom), bulb + outline, outlineColor, 16);
							drawList->AddRectFilledMultiColor(ImVec2(x - half, top), ImVec2(x + half, bottom), dripTop, dripTop, dripTip, dripTip);
							drawList->AddCircleFilled(ImVec2(x, bottom), bulb, dripTip, 16);
							drawList->AddCircleFilled(ImVec2(x - bulb * 0.35f, bottom - bulb * 0.35f), bulb * 0.25f, wetColor, 8);
						}
					}
					penX += glyph->AdvanceX * scale;
				}
			}

			// 字。上は鮮やかな血、下は暗い血の色へ、上下でぼかす。
			const int vertexStart = drawList->VtxBuffer.Size;
			drawList->AddText(font, drawSize, textPos, ImGui::ColorConvertFloat4ToU32(ImVec4(1.0f, 1.0f, 1.0f, opacity)), DownMessage);
			const int vertexEnd = drawList->VtxBuffer.Size;
			ImGui::ShadeVertsLinearColorGradientKeepAlpha(drawList, vertexStart, vertexEnd,
				ImVec2(textPos.x, textPos.y + glyphTop * scale), ImVec2(textPos.x, textPos.y + glyphBottom * scale),
				ImGui::ColorConvertFloat4ToU32(BloodTopColor), ImGui::ColorConvertFloat4ToU32(BloodBottomColor));

			// 案内は、垂れ切った血より下へ置く（止まった時の大きさで決め、血が伸びても動かさない）。
			const float restScale = size / bakedSize;
			const float restBaseline = center.y - bakedTextSize.y * restScale * 0.5f + font->Ascent * restScale;
			return (std::max)(restBaseline + size * DripMaxLengthRatio, center.y - bakedTextSize.y * restScale * 0.5f + glyphBottom * restScale)
				+ RetryInstructionSpacing * 1.5f;
		}

		void StageResultOverlay::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			visitor.Float("fadeDuration", "結果が出るまでの秒数", m_fadeDuration, { 0.05f, 3.0f, "%.2f" });
			visitor.Float("downDelaySeconds", "倒れてから結果を出し始めるまでの秒数", m_downDelaySeconds, { 0.0f, 6.0f, "%.2f" });
			visitor.Float("instructionDelaySeconds", "暗くなり終わってからリトライの案内を出すまでの秒数", m_instructionDelaySeconds, { 0.0f, 5.0f, "%.2f" });
		}
	} // namespace Component
} // namespace Game
