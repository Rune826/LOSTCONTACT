//! @file PlayerHiding.cpp
//! @brief PlayerHidingコンポーネントの実装

#include "PlayerHiding.h"

#include <algorithm>

#include "../CharacterFigure/CharacterFigure.h"
#include "../EnemyVision/EnemyVision.h"
#include "../HidingSpot/HidingSpot.h"
#include "../PlayerController/PlayerController.h"
#include "../../Utility/ScreenProjection/ScreenProjection.h"
#include "../../../Engine/Component/Collider/Collider.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../../Engine/Utility/GameUI/GameUI.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr const char* EnterPrompt = "E 隠れる";	//!< 隠れ場所の近くで出す案内
			constexpr const char* ExitPrompt = "E 出る";		//!< 隠れている間に出す案内
			//! 案内を出す、画面の下端からの距離（画面高720pxでの値）。
			//! @detail 案内は画面下の中央、下端から少し上に出す。
			constexpr float PromptBottomMargin = 90.0f;
			constexpr ImU32 PromptColor = IM_COL32(255, 255, 255, 240);		//!< 案内の字の色
			constexpr ImU32 PromptOutlineColor = IM_COL32(0, 0, 0, 220);	//!< 案内の字の縁取りの色
			//! 隠れ中に暗くする画面の端の幅（画面の短い辺に対する割合）。
			constexpr float VignetteWidthRatio = 0.22f;
			constexpr ImU32 VignetteEdgeColor = IM_COL32(0, 0, 0, 200);		//!< 画面の端の暗さ
			constexpr ImU32 VignetteInnerColor = IM_COL32(0, 0, 0, 0);		//!< 暗くする帯の内側の色（透明）
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectの操作・姿・当たり判定を受け取って作る。
		//----------------------------------------------------------------------------
		PlayerHiding::PlayerHiding(
			PlayerController* controller,
			CharacterFigure* figure,
			Engine::Component::Collider* collider) noexcept
			: m_controller(controller),
			m_figure(figure),
			m_collider(collider)
		{
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのTransformを探し、描画の関数をGameUIへ登録する。
		//! @detail PlayerController・CharacterFigure・Collider・Transformのどれかが無ければ、
		//! エラーを出してこのコンポーネントを止める。
		//----------------------------------------------------------------------------
		void PlayerHiding::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_controller || !m_figure || !m_collider || !m_transform) {
				Engine::LogError("PlayerHidingにはPlayerController・CharacterFigure・Collider・Transformが必要です。");
				SetActive(false);
				return;
			}
			// ゲームUIへ登録し、毎フレーム描いてもらう。
			m_uiFunctionId = Engine::GameUI::Register(
				[this]() {
					DrawOverlay();
				});
		}

		//----------------------------------------------------------------------------
		//! Eを押したフレームに、出入りを頼む。
		//----------------------------------------------------------------------------
		void PlayerHiding::Update(float deltaTime)
		{
			(void)deltaTime;
			if (Engine::Manager::InputManager::Instance().IsKeyTriggered(DIK_E)) {
				RequestToggle();
			}
		}

		//----------------------------------------------------------------------------
		//! GameUIへの登録を外し、全ての参照を手放して、隠れていない状態へ戻す。
		//! @detail 隠れ場所・Enemyの視界は、指す先には触らずに一覧を空にするだけ（先に破棄されている事がある）。
		//----------------------------------------------------------------------------
		void PlayerHiding::Uninit()
		{
			Engine::GameUI::Unregister(m_uiFunctionId);
			m_uiFunctionId = Engine::InvalidGameUIFunctionId;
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

		//----------------------------------------------------------------------------
		//! 使える隠れ場所を登録する。
		//----------------------------------------------------------------------------
		void PlayerHiding::AddHidingSpot(HidingSpot* spot)
		{
			if (spot) {
				m_spots.push_back(spot);
			}
		}

		//----------------------------------------------------------------------------
		//! 入る瞬間を見ているかを調べる、Enemyの視界を登録する。
		//----------------------------------------------------------------------------
		void PlayerHiding::AddWatcher(EnemyVision* watcher)
		{
			if (watcher) {
				m_watchers.push_back(watcher);
			}
		}

		//----------------------------------------------------------------------------
		//! Eを押した時と同じく、隠れていれば出て、近くに隠れ場所があれば入る。
		//! @detail キーボードの代わりに自己検証から呼ぶこともできる。
		//! 出る方は、操作を止められている間（決着の後など）でも出られる。SetLockedで止めた間は、出入りとも出来ない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 今の位置から使える、いちばん近い隠れ場所を返す。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! spotへ入る（Enemyに見られていたかを調べ、立ち位置をそろえ、姿と当たり判定を消して操作を止める）。
		//----------------------------------------------------------------------------
		void PlayerHiding::Enter(HidingSpot* spot)
		{
			// 入る瞬間にPlayerが見えていたEnemyには見つかる（企画書「隠れる（初版の値）」）。
			// 直前のLateUpdateの結果ではなく、入るこの瞬間のEnemyとPlayerの位置・向き・姿勢で視線が通るかを確かめる。
			// 前のフレームの結果だと、物陰へ入った・Enemyが振り向いたのと同じフレームに隠れた時に、見られ方が食い違う。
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

		//----------------------------------------------------------------------------
		//! 今の隠れ場所の正面に出て、姿と当たり判定と操作を戻す。
		//! @detail 高さは今のまま。見られていた印も下ろす。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 隠れ中の画面の端の暗さと、出入りの案内を描く。
		//! @detail GameUIから呼ばれる。案内は、出入りできる時だけ出す（近くでは「E 隠れる」、中では「E 出る」）。
		//----------------------------------------------------------------------------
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
			ImFont* font = Engine::GameUI::GetInstructionFont();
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
