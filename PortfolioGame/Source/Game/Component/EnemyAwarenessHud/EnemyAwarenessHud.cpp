#include "EnemyAwarenessHud.h"

#include <algorithm>

#include "../EnemyController/EnemyController.h"
#include "../EnemyVision/EnemyVision.h"
#include "../../Utility/ScreenProjection.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/DebugUI.h"

namespace Game {
	namespace Component {
		namespace {
			// 画面高720pxでの大きさ。解像度に合わせて拡縮する。
			constexpr float GaugeWidth = 48.0f;
			constexpr float GaugeHeight = 7.0f;
			constexpr float OutlineThickness = 2.0f;

			constexpr ImU32 OutlineColor = IM_COL32(0, 0, 0, 220);
			constexpr ImU32 BackgroundColor = IM_COL32(40, 40, 40, 180);
			constexpr ImU32 SuspiciousColor = IM_COL32(255, 210, 60, 255);
			constexpr ImU32 AlertedColor = IM_COL32(235, 60, 50, 255);
			// 物音を調べに行く鬼の「？」。ゲージより少し上に出す。
			constexpr const char* InvestigateMark = "\xEF\xBC\x9F";	// 全角の「？」（UTF-8）
			constexpr ImU32 InvestigateMarkColor = IM_COL32(255, 210, 60, 255);
			constexpr float InvestigateMarkOffsetY = 12.0f;
			// 眠っている鬼の「Zz」。
			constexpr const char* SleepMark = "Zz";
			constexpr ImU32 SleepMarkColor = IM_COL32(170, 210, 255, 255);

			// 黒い縁取りを付けた文字を、centerXへ中央そろえで描く。centeredOnYなら上下の中央をy、そうでなければ下端をyにする。
			void DrawOutlinedMark(ImDrawList* drawList, float centerX, float y, bool centeredOnY, const char* text, ImU32 color, float scale)
			{
				ImFont* font = Engine::DebugUI::GetOverlayInstructionFont();
				if (!font) {
					font = ImGui::GetFont();
				}
				const float fontSize = font->FontSize * scale;
				const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
				const float bottom = centeredOnY ? y + textSize.y * 0.5f : y;
				const ImVec2 textPosition(centerX - textSize.x * 0.5f, bottom - textSize.y);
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
				m_vision = owner->GetComponent<EnemyVision>();
				m_controller = owner->GetComponent<EnemyController>();
			}
			if (!m_transform || !m_vision || !m_controller) {
				Engine::LogError(
					"EnemyAwarenessHudにはTransformと、先に追加したEnemyVision・EnemyControllerが必要です。");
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
			m_vision = nullptr;
			m_controller = nullptr;
		}

		void EnemyAwarenessHud::DrawOverlay()
		{
			if (!m_transform || !m_vision || !m_controller || !IsActive()) {
				return;
			}
			// 視認係数（0～100）を、ゲージを塗る割合（0～1）にする。
			const float awareness = std::clamp(m_vision->GetVisibility() / EnemyVision::MaxVisibility, 0.0f, 1.0f);
			const bool isInvestigating = m_controller->GetState() == EnemyController::State::Investigate;
			const bool isSleeping = m_controller->IsSleeping();
			if (awareness <= 0.0f && !isInvestigating && !isSleeping) {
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

			const float scale = Utility::GetUiScale();
			if (isSleeping) {
				// 眠っている間はゲージを出さず（空のまま）、「Zz」だけをゲージの位置に出す。
				DrawOutlinedMark(drawList, center.x, center.y, true, SleepMark, SleepMarkColor, scale);
				return;
			}
			if (isInvestigating) {
				// 黒い縁取りを付けた「？」を、ゲージが出ている時はその上、出ていない時はゲージの位置に置く。
				if (awareness > 0.0f) {
					DrawOutlinedMark(drawList, center.x, center.y - InvestigateMarkOffsetY * scale, false,
						InvestigateMark, InvestigateMarkColor, scale);
				}
				else {
					DrawOutlinedMark(drawList, center.x, center.y, true, InvestigateMark, InvestigateMarkColor, scale);
				}
			}
			if (awareness <= 0.0f) {
				return;
			}
			const float halfWidth = GaugeWidth * scale * 0.5f;
			const float halfHeight = GaugeHeight * scale * 0.5f;
			const ImVec2 minCorner(center.x - halfWidth, center.y - halfHeight);
			const ImVec2 maxCorner(center.x + halfWidth, center.y + halfHeight);
			const ImU32 fillColor = m_controller->GetState() == EnemyController::State::Chase
				? AlertedColor
				: SuspiciousColor;

			// 暗い下地へ溜まった割合だけ色を重ね、黒い枠で明るい床の上でも読めるようにする。
			drawList->AddRectFilled(minCorner, maxCorner, BackgroundColor);
			drawList->AddRectFilled(
				minCorner,
				ImVec2(minCorner.x + halfWidth * 2.0f * awareness, maxCorner.y),
				fillColor);
			drawList->AddRect(minCorner, maxCorner, OutlineColor, 0.0f, 0, OutlineThickness * scale);
		}

		void EnemyAwarenessHud::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			visitor.Float("gaugeHeight", "ゲージの高さ", m_gaugeHeight, { 0.0f, 300.0f, "%.1f" });
		}
	} // namespace Component
} // namespace Game
