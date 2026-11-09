#include "PlayerCover.h"

#include <algorithm>
#include <cmath>

#include "../PlayerController/PlayerController.h"
#include "../../Utility/ScreenProjection.h"
#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/DebugUI.h"

namespace Game {
	namespace Component {
		namespace {
			// 背中を付けられる相手。壁・柱・箱・ロッカー（すべてWallレイヤー）。
			constexpr Engine::LayerMask CoverMask =
				Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall);
			// 壁を探すレイの高さ（足元から）。胴の高さで探し、低い物陰は腰の高さで追い、目の少し下で低いかを確かめる。
			constexpr float ChestRayHeight = 45.0f;
			constexpr float LowRayHeight = 30.0f;
			constexpr float LowCoverCheckHeight = 75.0f;
			// 壁の面とみなす法線の傾き（上下成分の大きさ）の上限。
			constexpr float WallNormalMaxY = 0.3f;
			// カバー中に背中と壁の間に残す隙間と、壁を追うレイの余裕。
			constexpr float CoverGap = 0.5f;
			constexpr float FollowRayMargin = 20.0f;
			// 背中の壁がこれより大きく向きを変えたら、別の面（角の向こう）とみなす。
			constexpr float SameWallCosine = 0.8f;
			// 壁から離れる方への入力がこれ以上なら抜ける。
			constexpr float ExitInputCosine = 0.5f;

			constexpr const char* CoverPrompt = "カバー中";
			// 「E 隠れる」と重ならないよう、その少し上に出す（画面高720pxでの値）。
			constexpr float PromptBottomMargin = 134.0f;
			constexpr ImU32 PromptColor = IM_COL32(255, 255, 255, 240);
			constexpr ImU32 PromptOutlineColor = IM_COL32(0, 0, 0, 220);
		}

		PlayerCover::PlayerCover(PlayerController* controller, float playerRadius) noexcept
			: m_controller(controller),
			m_playerRadius(playerRadius)
		{
		}

		void PlayerCover::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_controller || !m_transform) {
				Engine::LogError("PlayerCoverにはPlayerControllerとTransformが必要です。");
				SetActive(false);
				return;
			}
			m_overlayFunctionId = Engine::DebugUI::RegisterOverlayFunction(
				[this]() {
					DrawOverlay();
				});
		}

		void PlayerCover::Update(float deltaTime)
		{
			if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			const Engine::Vector3 input = m_controller->GetMoveInputDirection();
			// 操作が止まっている（隠れた・決着した）時と、構えた時は、カバーに入らず、入っていれば抜ける。
			if (!m_controller->IsControlEnabled() || m_controller->IsAiming()) {
				m_pushTimer = 0.0f;
				if (IsInCover()) {
					Exit();
				}
				return;
			}

			if (IsInCover()) {
				// 壁から離れる方へ入力したら抜ける。
				if (input.Dot(m_controller->GetCoverNormal()) > ExitInputCosine) {
					Exit();
					return;
				}
				// 低い物陰ではしゃがんだままにする（Ctrlで立ち上がっても戻す）。
				if (m_isLowCover && !m_controller->IsCrouching()) {
					m_controller->SetCrouching(true);
				}
				return;
			}

			// 入力の向きに、届く距離の壁があり、壁へ向かう向きに近ければ、押し続けた時間を数える。
			// 走っている間は入らない（走って壁へぶつかるたびに張り付かないように）。
			Engine::Vector3 normal;
			float distance = 0.0f;
			if (input.LengthSquared() > 0.0f && !m_controller->IsRunning() &&
				FindWall(m_transform->GetPosition(), input, ChestRayHeight, m_playerRadius + m_reach, normal, distance) &&
				input.Dot(-normal) >= std::cos(m_maxAngle)) {
				m_pushTimer += deltaTime;
				if (m_pushTimer >= m_pushSeconds) {
					Enter(normal);
				}
			}
			else {
				m_pushTimer = 0.0f;
			}
		}

		void PlayerCover::LateUpdate(float deltaTime)
		{
			(void)deltaTime;
			if (!IsInCover()) {
				return;
			}
			// 押し戻し後の位置で背中の壁を確かめる。壁が無ければ（端を越えた）、壁があった最後の位置へ戻して止める。
			const Engine::Vector3 coverNormal = m_controller->GetCoverNormal();
			const float height = m_isLowCover ? LowRayHeight : ChestRayHeight;
			const float length = m_playerRadius + FollowRayMargin;
			Engine::Vector3 position = m_transform->GetPosition();
			Engine::Vector3 normal;
			float distance = 0.0f;
			if (FindWall(position, -coverNormal, height, length, normal, distance) && normal.Dot(coverNormal) >= SameWallCosine) {
				// 少し離れてしまったら、背中を壁へ戻す。
				const float gap = distance - m_playerRadius;
				if (gap > CoverGap * 4.0f) {
					position -= coverNormal * (gap - CoverGap);
					m_transform->SetPosition(position);
				}
				m_lastValidPosition = position;
				return;
			}
			position.x = m_lastValidPosition.x;
			position.z = m_lastValidPosition.z;
			m_transform->SetPosition(position);
			if (!FindWall(position, -coverNormal, height, length, normal, distance)) {
				Exit();
			}
		}

		void PlayerCover::Uninit()
		{
			Engine::DebugUI::UnregisterOverlayFunction(m_overlayFunctionId);
			m_overlayFunctionId = Engine::InvalidDebugFunctionId;
			m_controller = nullptr;
			m_transform = nullptr;
			m_pushTimer = 0.0f;
			m_isLowCover = false;
		}

		void PlayerCover::SetEnterParameters(float reach, float pushSeconds, float maxAngle) noexcept
		{
			if (std::isfinite(reach) && reach >= 0.0f && std::isfinite(pushSeconds) && pushSeconds >= 0.0f &&
				std::isfinite(maxAngle) && maxAngle > 0.0f && maxAngle < Engine::PI * 0.5f) {
				m_reach = reach;
				m_pushSeconds = pushSeconds;
				m_maxAngle = maxAngle;
			}
		}

		void PlayerCover::SetSideSpeed(float speed) noexcept
		{
			if (std::isfinite(speed) && speed >= 0.0f) {
				m_sideSpeed = speed;
			}
		}

		bool PlayerCover::IsInCover() const noexcept
		{
			return m_controller && m_controller->IsInCover();
		}

		bool PlayerCover::FindWall(
			const Engine::Vector3& position, const Engine::Vector3& direction, float height, float length,
			Engine::Vector3& outNormal, float& outDistance) const
		{
			Engine::Vector3 flat(direction.x, 0.0f, direction.z);
			if (flat.LengthSquared() <= 1.0e-8f) {
				return false;
			}
			flat.Normalize();
			Engine::Collision::RaycastHit hit;
			if (!Engine::Manager::ColliderManager::Instance().Raycast(
				position + Engine::Vector3(0.0f, height, 0.0f), flat, length, CoverMask, hit)) {
				return false;
			}
			// 床や箱の上面のような水平な面には背中を付けない。
			if (std::abs(hit.Normal.y) > WallNormalMaxY) {
				return false;
			}
			outNormal = Engine::Vector3(hit.Normal.x, 0.0f, hit.Normal.z);
			outNormal.Normalize();
			outDistance = hit.Distance;
			return true;
		}

		void PlayerCover::Enter(const Engine::Vector3& wallNormal)
		{
			const Engine::Vector3 position = m_transform->GetPosition();
			// 目の少し下の高さで壁が無ければ、腰の高さの低い物陰とみなす。
			Engine::Vector3 normal;
			float distance = 0.0f;
			m_isLowCover = !FindWall(position, -wallNormal, LowCoverCheckHeight, m_playerRadius + m_reach + 5.0f, normal, distance);
			m_wasCrouching = m_controller->IsCrouching();
			if (m_isLowCover) {
				m_controller->SetCrouching(true);
			}
			// 背中を壁へ付ける（体の表面と壁の間をCoverGapにする）。
			Engine::Vector3 snapped = position;
			if (FindWall(position, -wallNormal, m_isLowCover ? LowRayHeight : ChestRayHeight,
				m_playerRadius + m_reach + FollowRayMargin, normal, distance)) {
				snapped -= wallNormal * (distance - m_playerRadius - CoverGap);
				m_transform->SetPosition(snapped);
			}
			m_lastValidPosition = snapped;
			m_controller->EnterCover(wallNormal, m_sideSpeed);
			m_pushTimer = 0.0f;
		}

		void PlayerCover::Exit()
		{
			m_controller->ExitCover();
			// 低い物陰で自動でしゃがんだ場合は、入る前の姿勢へ戻す。
			if (m_isLowCover && !m_wasCrouching) {
				m_controller->SetCrouching(false);
			}
			m_isLowCover = false;
			m_pushTimer = 0.0f;
		}

		void PlayerCover::DrawOverlay()
		{
			if (!IsActive() || !IsInCover() || !ImGui::GetCurrentContext()) {
				return;
			}
			ImGuiViewport* viewport = ImGui::GetMainViewport();
			ImDrawList* drawList = ImGui::GetBackgroundDrawList();
			if (!viewport || !drawList || viewport->Size.x <= 0.0f || viewport->Size.y <= 0.0f) {
				return;
			}
			ImFont* font = Engine::DebugUI::GetOverlayInstructionFont();
			if (!font) {
				font = ImGui::GetFont();
			}
			const float scale = Utility::GetUiScale();
			const float fontSize = font->FontSize * scale;
			const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, CoverPrompt);
			const ImVec2 position(
				viewport->Pos.x + (viewport->Size.x - textSize.x) * 0.5f,
				viewport->Pos.y + viewport->Size.y - PromptBottomMargin * scale - textSize.y);
			const ImVec2 outlineOffsets[] = {
				ImVec2(-1.5f, 0.0f), ImVec2(1.5f, 0.0f), ImVec2(0.0f, -1.5f), ImVec2(0.0f, 1.5f) };
			for (const ImVec2& offset : outlineOffsets) {
				drawList->AddText(font, fontSize,
					ImVec2(position.x + offset.x * scale, position.y + offset.y * scale),
					PromptOutlineColor, CoverPrompt);
			}
			drawList->AddText(font, fontSize, position, PromptColor, CoverPrompt);
		}
	} // namespace Component
} // namespace Game
