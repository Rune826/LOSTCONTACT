#include "EnemyAwarenessHud.h"

#include "../EnemyController/EnemyController.h"
#include "../../Utility/ScreenProjection.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/DebugUI.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr ImU32 OutlineColor = IM_COL32(0, 0, 0, 220);
			// 捜索している鬼の「？」（黄）と、発見の反応中の「！」（赤）。
			constexpr const char* SearchMark = "\xEF\xBC\x9F";	// 全角の「？」（UTF-8）
			constexpr ImU32 SearchMarkColor = IM_COL32(255, 210, 60, 255);
			constexpr const char* DiscoverMark = "\xEF\xBC\x81";	// 全角の「！」（UTF-8）
			constexpr ImU32 DiscoverMarkColor = IM_COL32(235, 60, 50, 255);
			// 眠っている鬼の「Zz」。
			constexpr const char* SleepMark = "Zz";
			constexpr ImU32 SleepMarkColor = IM_COL32(170, 210, 255, 255);

			// 黒い縁取りを付けた文字を、(centerX, centerY) を中心にして描く。
			void DrawOutlinedMark(ImDrawList* drawList, float centerX, float centerY, const char* text, ImU32 color, float scale)
			{
				ImFont* font = Engine::DebugUI::GetOverlayInstructionFont();
				if (!font) {
					font = ImGui::GetFont();
				}
				const float fontSize = font->FontSize * scale;
				const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
				const ImVec2 textPosition(centerX - textSize.x * 0.5f, centerY - textSize.y * 0.5f);
				const ImVec2 outlineOffsets[] = {
					ImVec2(-1.5f, 0.0f), ImVec2(1.5f, 0.0f), ImVec2(0.0f, -1.5f), ImVec2(0.0f, 1.5f) };
				for (const ImVec2& offset : outlineOffsets) {
					drawList->AddText(font, fontSize,
						ImVec2(textPosition.x + offset.x * scale, textPosition.y + offset.y * scale),
						OutlineColor, text);
				}
				drawList->AddText(font, fontSize, textPosition, color, text);
			}
		}

		EnemyAwarenessHud::EnemyAwarenessHud(float gaugeHeight) noexcept
			: m_gaugeHeight(gaugeHeight)
		{
		}

		void EnemyAwarenessHud::Init()
		{
			Engine::GameObject* owner = GetOwner();
			if (owner) {
				m_transform = owner->GetComponent<Engine::Component::Transform>();
				m_controller = owner->GetComponent<EnemyController>();
			}
			if (!m_transform || !m_controller) {
				Engine::LogError(
					"EnemyAwarenessHudにはTransformと、先に追加したEnemyControllerが必要です。");
				SetActive(false);
				return;
			}

			// 製品用Overlayへ登録し、Debug Windowとは独立した描画順で呼び出してもらう。
			m_overlayFunctionId = Engine::DebugUI::RegisterOverlayFunction(
				[this]() {
					DrawOverlay();
				});
		}

		void EnemyAwarenessHud::Uninit()
		{
			// リトライやScene終了時に古いthisを呼ばないよう、破棄前に登録を解除する。
			Engine::DebugUI::UnregisterOverlayFunction(m_overlayFunctionId);
			m_overlayFunctionId = Engine::InvalidDebugFunctionId;
			m_transform = nullptr;
			m_controller = nullptr;
		}

		void EnemyAwarenessHud::DrawOverlay()
		{
			if (!m_transform || !m_controller || !IsActive()) {
				return;
			}
			// 視認係数そのものは内部の値なので、画面には出さない。出すのは状態の印だけ。
			const char* mark = nullptr;
			ImU32 color = SearchMarkColor;
			switch (m_controller->GetState()) {
			case EnemyController::State::Sleep:
				mark = SleepMark;
				color = SleepMarkColor;
				break;
			case EnemyController::State::Search:
				mark = SearchMark;
				color = SearchMarkColor;
				break;
			case EnemyController::State::Discovered:
				mark = DiscoverMark;
				color = DiscoverMarkColor;
				break;
			default:
				break;
			}
			if (!mark) {
				return;
			}

			ImVec2 center;
			const Engine::Vector3 anchor =
				m_transform->GetPosition() + Engine::Vector3(0.0f, m_gaugeHeight, 0.0f);
			if (!Utility::ProjectToScreen(anchor, center) || !Utility::IsInsideViewport(center)) {
				return;
			}
			ImDrawList* drawList = ImGui::GetBackgroundDrawList();
			if (!drawList) {
				return;
			}
			DrawOutlinedMark(drawList, center.x, center.y, mark, color, Utility::GetUiScale());
		}

		void EnemyAwarenessHud::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			// キーの名前は、ゲージを出していた頃のまま（保存データを変えないため）。
			visitor.Float("gaugeHeight", "頭上の印の高さ", m_gaugeHeight, { 0.0f, 300.0f, "%.1f" });
		}
	} // namespace Component
} // namespace Game
