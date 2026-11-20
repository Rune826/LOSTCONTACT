#include "PlayerHiding.h"

#include <algorithm>

#include "../CharacterFigure/CharacterFigure.h"
#include "../EnemyVision/EnemyVision.h"
#include "../HidingSpot/HidingSpot.h"
#include "../PlayerController/PlayerController.h"
#include "../../Utility/ScreenProjection.h"
#include "../../../Engine/Component/Collider/Collider.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/DebugUI.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr const char* EnterPrompt = "E 隠れる";
			constexpr const char* ExitPrompt = "E 出る";
			// 案内は画面下の中央、下端から少し上に出す（画面高720pxでの値）。
			constexpr float PromptBottomMargin = 90.0f;
			constexpr ImU32 PromptColor = IM_COL32(255, 255, 255, 240);
			constexpr ImU32 PromptOutlineColor = IM_COL32(0, 0, 0, 220);
			// 隠れ中に暗くする画面の端の幅（画面の短い辺に対する割合）と、端の暗さ。
			constexpr float VignetteWidthRatio = 0.22f;
			constexpr ImU32 VignetteEdgeColor = IM_COL32(0, 0, 0, 200);
			constexpr ImU32 VignetteInnerColor = IM_COL32(0, 0, 0, 0);
		}

		PlayerHiding::PlayerHiding(
			PlayerController* controller,
			CharacterFigure* figure,
			Engine::Component::Collider* collider) noexcept
			: m_controller(controller),
			m_figure(figure),
			m_collider(collider)
		{
		}

		void PlayerHiding::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_controller || !m_figure || !m_collider || !m_transform) {
				Engine::LogError("PlayerHidingにはPlayerController・CharacterFigure・Collider・Transformが必要です。");
				SetActive(false);
				return;
			}
			// 製品表示へ登録し、Debug Windowとは独立した描画順で呼び出してもらう。
			m_overlayFunctionId = Engine::DebugUI::RegisterOverlayFunction(
				[this]() {
					DrawOverlay();
				});
		}

		void PlayerHiding::Update(float deltaTime)
		{
			(void)deltaTime;
			if (Engine::Manager::InputManager::Instance().IsKeyTriggered(DIK_E)) {
				RequestToggle();
			}
		}

		void PlayerHiding::Uninit()
		{
			Engine::DebugUI::UnregisterOverlayFunction(m_overlayFunctionId);
			m_overlayFunctionId = Engine::InvalidDebugFunctionId;
			m_controller = nullptr;
			m_figure = nullptr;
			m_collider = nullptr;
			m_transform = nullptr;
			m_spots.clear();
			m_watchers.clear();
			m_hiddenSpot = nullptr;
			m_isExposed = false;
			m_isLocked = false;
		}

		void PlayerHiding::AddHidingSpot(HidingSpot* spot)
		{
			if (spot) {
				m_spots.push_back(spot);
			}
		}

		void PlayerHiding::AddWatcher(EnemyVision* watcher)
		{
			if (watcher) {
				m_watchers.push_back(watcher);
			}
		}

		bool PlayerHiding::RequestToggle()
		{
			if (!IsActive() || m_isLocked || !m_transform) {
				return false;
			}
			if (IsHidden()) {
				Exit();
				return true;
			}
			// 決着した後など、操作を止められている間は入れない。
			if (!m_controller->IsControlEnabled()) {
				return false;
			}
			HidingSpot* spot = FindUsableSpot();
			if (!spot) {
				return false;
			}
			Enter(spot);
			return true;
		}

		HidingSpot* PlayerHiding::FindUsableSpot() const
		{
			if (!m_transform) {
				return nullptr;
			}
			const Engine::Vector3 position = m_transform->GetPosition();
			HidingSpot* nearest = nullptr;
			float nearestDistance = 0.0f;
			for (HidingSpot* spot : m_spots) {
				if (!spot || !spot->IsWithinUseDistance(position)) {
					continue;
				}
				const float distance = spot->GetDistanceToFront(position);
				if (!nearest || distance < nearestDistance) {
					nearest = spot;
					nearestDistance = distance;
				}
			}
			return nearest;
		}

		void PlayerHiding::Enter(HidingSpot* spot)
		{
			// 入る瞬間に主人公が見えていた鬼には見つかる（企画書「隠れる（初版の値）」）。
			// 直前のLateUpdateの結果ではなく、入るこの瞬間の鬼と主人公の位置・向き・姿勢で視線が通るかを確かめる。
			// 前のフレームの結果だと、物陰へ入った・鬼が振り向いたのと同じフレームに隠れた時に、見られ方が食い違う。
			m_isExposed = false;
			const Engine::Vector3 seenPosition = m_transform->GetPosition();
			for (EnemyVision* watcher : m_watchers) {
				if (watcher && watcher->CanSeeTargetNow()) {
					watcher->ForceFullVisibility(seenPosition);
					m_isExposed = true;
				}
			}

			// 隠れ場所の正面に立ち位置をそろえ、姿と当たり判定を消して操作を止める。
			const Engine::Vector3 front = spot->GetFrontPosition();
			m_transform->SetPosition(Engine::Vector3(front.x, m_transform->GetPosition().y, front.z));
			m_controller->ClearScriptedInput();
			// 伏せていた（伏せる・起きる途中だった）時は、しゃがんだ姿勢で入る（出た時は、しゃがんで正面に出る）。
			if (m_controller->IsProne() || m_controller->IsChangingPosture()) {
				m_controller->SetCrouching(true);
			}
			m_controller->SetControlEnabled(false);
			m_figure->SetVisible(false);
			m_collider->SetActive(false);
			m_hiddenSpot = spot;
		}

		void PlayerHiding::Exit()
		{
			const Engine::Vector3 front = m_hiddenSpot->GetFrontPosition();
			m_transform->SetPosition(Engine::Vector3(front.x, m_transform->GetPosition().y, front.z));
			m_figure->SetVisible(true);
			m_collider->SetActive(true);
			m_controller->SetControlEnabled(true);
			m_hiddenSpot = nullptr;
			m_isExposed = false;
		}

		void PlayerHiding::DrawOverlay()
		{
			if (!IsActive() || !m_transform || !ImGui::GetCurrentContext()) {
				return;
			}
			ImGuiViewport* viewport = ImGui::GetMainViewport();
			ImDrawList* drawList = ImGui::GetBackgroundDrawList();
			if (!viewport || !drawList || viewport->Size.x <= 0.0f || viewport->Size.y <= 0.0f) {
				return;
			}
			const ImVec2 minCorner = viewport->Pos;
			const ImVec2 maxCorner(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y);

			if (IsHidden()) {
				// 画面の四辺から内側へ、暗さを0へ近づける帯を重ねて、隠れていることを示す。
				const float width = (std::min)(viewport->Size.x, viewport->Size.y) * VignetteWidthRatio;
				drawList->AddRectFilledMultiColor(minCorner, ImVec2(maxCorner.x, minCorner.y + width),
					VignetteEdgeColor, VignetteEdgeColor, VignetteInnerColor, VignetteInnerColor);
				drawList->AddRectFilledMultiColor(ImVec2(minCorner.x, maxCorner.y - width), maxCorner,
					VignetteInnerColor, VignetteInnerColor, VignetteEdgeColor, VignetteEdgeColor);
				drawList->AddRectFilledMultiColor(minCorner, ImVec2(minCorner.x + width, maxCorner.y),
					VignetteEdgeColor, VignetteInnerColor, VignetteInnerColor, VignetteEdgeColor);
				drawList->AddRectFilledMultiColor(ImVec2(maxCorner.x - width, minCorner.y), maxCorner,
					VignetteInnerColor, VignetteEdgeColor, VignetteEdgeColor, VignetteInnerColor);
			}

			// 出入りできる時だけ案内を出す。
			const char* prompt = nullptr;
			if (!m_isLocked) {
				if (IsHidden()) {
					prompt = ExitPrompt;
				}
				else if (m_controller && m_controller->IsControlEnabled() && FindUsableSpot()) {
					prompt = EnterPrompt;
				}
			}
			if (!prompt) {
				return;
			}
			ImFont* font = Engine::DebugUI::GetOverlayInstructionFont();
			if (!font) {
				font = ImGui::GetFont();
			}
			const float scale = Utility::GetUiScale();
			const float fontSize = font->FontSize * scale;
			const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, prompt);
			const ImVec2 position(
				minCorner.x + (viewport->Size.x - textSize.x) * 0.5f,
				maxCorner.y - PromptBottomMargin * scale - textSize.y);
			const ImVec2 outlineOffsets[] = {
				ImVec2(-1.5f, 0.0f), ImVec2(1.5f, 0.0f), ImVec2(0.0f, -1.5f), ImVec2(0.0f, 1.5f) };
			for (const ImVec2& offset : outlineOffsets) {
				drawList->AddText(font, fontSize,
					ImVec2(position.x + offset.x * scale, position.y + offset.y * scale),
					PromptOutlineColor, prompt);
			}
			drawList->AddText(font, fontSize, position, PromptColor, prompt);
		}
	} // namespace Component
} // namespace Game
