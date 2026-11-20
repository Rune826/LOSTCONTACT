#include "StageResultOverlay.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "../StageFlow/StageFlow.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/DebugUI.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr float DefaultFadeDuration = 0.5f;
			constexpr float MaximumBackgroundOpacity = 0.6f;
			constexpr float RetryInstructionSpacing = 24.0f;
			constexpr const char* CaughtMessage = "つかまった";
			constexpr const char* DownMessage = "やられた";
			constexpr const char* ClearedMessage = "クリア";
			constexpr const char* RetryInstruction = "Rキーでリトライ";
			// 捕まった時の見出しは、明るい床の上でも危険と分かる赤みのある白にする。
			constexpr ImVec4 CaughtTitleColor(1.0f, 0.55f, 0.5f, 1.0f);
			// クリアの見出しは、成功と分かる明るい黄色にする。
			constexpr ImVec4 ClearedTitleColor(1.0f, 0.9f, 0.35f, 1.0f);
		}

		const char* StageResultOverlay::GetTitleText() noexcept
		{
			static const std::string text = std::string(CaughtMessage) + DownMessage + ClearedMessage;
			return text.c_str();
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
			if (missingTitle > 0 || missingInstruction > 0) {
				Engine::LogError("結果の表示に、Fontが持っていない字があります（見出し " + std::to_string(missingTitle) +
					" 字・案内 " + std::to_string(missingInstruction) + " 字）。見出しの字は、StageResultOverlay::GetTitleTextへ入れてください。");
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

			// StageFlowは同じGameObjectで先にLateUpdateするので、捕まったフレームから表示を始められる。
			m_isVisible = true;
			if (!std::isfinite(deltaTime) || deltaTime <= 0.0f || m_opacity >= 1.0f) {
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

			// 結果ごとの見出し。
			const bool isCleared = m_stageFlow->GetResult() == StageFlow::Result::Cleared;
			const char* title = isCleared ? ClearedMessage :
				m_stageFlow->GetResult() == StageFlow::Result::Down ? DownMessage : CaughtMessage;
			ImVec4 titleColor = isCleared ? ClearedTitleColor : CaughtTitleColor;
			titleColor.w = m_opacity;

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
				ImFont* titleFont = Engine::DebugUI::GetOverlayTitleFont();
				if (titleFont) {
					ImGui::PushFont(titleFont);
				}
				const ImVec2 titleSize = ImGui::CalcTextSize(title);
				const ImVec2 titlePosition(
					(std::max)(0.0f, (viewport->Size.x - titleSize.x) * 0.5f),
					(std::max)(0.0f, (viewport->Size.y - titleSize.y) * 0.5f));
				ImGui::SetCursorPos(titlePosition);
				ImGui::PushStyleColor(ImGuiCol_Text, titleColor);
				ImGui::TextUnformatted(title);
				ImGui::PopStyleColor();
				if (titleFont) {
					ImGui::PopFont();
				}

				if (IsFadeComplete()) {
					// 暗転し終わってから案内を出し、途中のR入力を誘わないようにする。
					ImFont* instructionFont = Engine::DebugUI::GetOverlayInstructionFont();
					if (instructionFont) {
						ImGui::PushFont(instructionFont);
					}
					const ImVec2 instructionSize = ImGui::CalcTextSize(RetryInstruction);
					ImGui::SetCursorPos(ImVec2(
						(std::max)(0.0f, (viewport->Size.x - instructionSize.x) * 0.5f),
						titlePosition.y + titleSize.y + RetryInstructionSpacing));
					ImGui::TextUnformatted(RetryInstruction);
					if (instructionFont) {
						ImGui::PopFont();
					}
				}
			}
			ImGui::End();

			ImGui::PopStyleColor();
			ImGui::PopStyleVar(3);
		}

		void StageResultOverlay::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			visitor.Float("fadeDuration", "結果が出るまでの秒数", m_fadeDuration, { 0.05f, 3.0f, "%.2f" });
			visitor.Float("downDelaySeconds", "倒れてから結果を出し始めるまでの秒数", m_downDelaySeconds, { 0.0f, 6.0f, "%.2f" });
		}
	} // namespace Component
} // namespace Game
