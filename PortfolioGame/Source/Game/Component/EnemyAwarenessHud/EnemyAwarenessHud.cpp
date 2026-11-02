#include "EnemyAwarenessHud.h"

#include <algorithm>

#include "../EnemyController/EnemyController.h"
#include "../EnemyVision/EnemyVision.h"
#include "../../Utility/ScreenProjection.h"
#include "../../../Engine/Component/Transform/Transform.h"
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
			const float awareness = std::clamp(m_vision->GetAwareness(), 0.0f, 1.0f);
			if (awareness <= 0.0f) {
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
			const float halfWidth = GaugeWidth * scale * 0.5f;
			const float halfHeight = GaugeHeight * scale * 0.5f;
			const ImVec2 minCorner(center.x - halfWidth, center.y - halfHeight);
			const ImVec2 maxCorner(center.x + halfWidth, center.y + halfHeight);
			const ImU32 fillColor = m_controller->GetState() == EnemyController::State::Alerted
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
	} // namespace Component
} // namespace Game
