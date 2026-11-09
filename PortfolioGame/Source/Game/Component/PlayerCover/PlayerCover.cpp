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
			// 肩を付けられる相手。壁・柱・箱・ロッカー（すべてWallレイヤー）。
			constexpr Engine::LayerMask CoverMask =
				Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall);
			// 壁を探すレイの高さ（足元から）。胴の高さで探し、低い物陰は腰の高さで追い、目の少し下で低いかを確かめる。
			constexpr float ChestRayHeight = 45.0f;
			constexpr float LowRayHeight = 30.0f;
			constexpr float LowCoverCheckHeight = 75.0f;
			// 壁の面とみなす法線の傾き（上下成分の大きさ）の上限。
			constexpr float WallNormalMaxY = 0.3f;
			// カバー中に体と壁の間に残す隙間と、壁を追うレイの余裕。
			constexpr float CoverGap = 0.5f;
			constexpr float FollowRayMargin = 20.0f;
			// 体の両脇のレイは、体の端から少し内側で飛ばす（壁の端ちょうどで当たり外れが揺れないように）。
			constexpr float SideRayInset = 1.0f;
			// 進む向きの、体の先からこの距離の所に壁が無ければ「壁の端」とみなす。
			constexpr float EdgeProbeDistance = 6.0f;
			// 背中側の壁がこれより大きく向きを変えたら、別の面（角の向こう）とみなす。
			constexpr float SameWallCosine = 0.8f;
			// 壁から離れる方への入力がこれ以上なら抜ける。
			constexpr float ExitInputCosine = 0.5f;
			// 入る前の向きの横成分がこれより小さければ、入る前の体の向きで向く側を決める。
			constexpr float FacingInputThreshold = 0.05f;

			constexpr const char* CoverPrompt = "カバー中";
			// 「E 隠れる」と重ならないよう、その少し上に出す（画面高720pxでの値）。
			constexpr float PromptBottomMargin = 134.0f;
			constexpr ImU32 PromptColor = IM_COL32(255, 255, 255, 240);
			constexpr ImU32 PromptOutlineColor = IM_COL32(0, 0, 0, 220);

			Engine::Vector3 TangentOf(const Engine::Vector3& normal) noexcept
			{
				return Engine::Vector3(normal.z, 0.0f, -normal.x);
			}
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
			// 外からカバーを解かれた（自己検証の置き直しなど）時は、構えの様子も戻しておく。
			if (!IsInCover() && m_aimState != AimState::None) {
				m_aimState = AimState::None;
				m_leanBlend = 0.0f;
			}
			// 操作が止まっている（隠れた・決着した）時は、カバーに入らず、入っていれば抜ける。
			if (!m_controller->IsControlEnabled()) {
				m_pushTimer = 0.0f;
				if (IsInCover()) {
					Exit();
				}
				return;
			}

			const Engine::Vector3 input = m_controller->GetMoveInputDirection();
			if (IsInCover()) {
				UpdateAim(deltaTime);
				if (!IsInCover() || m_aimState != AimState::None) {
					return;
				}
				// 壁から離れる方へ入力したら抜ける。
				if (input.Dot(m_controller->GetCoverNormal()) > ExitInputCosine) {
					Exit();
					return;
				}
				// 低い物陰ではしゃがんだままにする（Ctrlで立っても戻す）。
				if (m_isLowCover && !m_controller->IsCrouching()) {
					m_controller->SetCrouching(true);
				}
				return;
			}

			// 入力の向きに、届く距離の壁があり、壁へ向かう向きに近ければ、押し続けた時間を数える。
			// 走っている間と構えている間は入らない。
			Engine::Vector3 normal;
			float distance = 0.0f;
			if (input.LengthSquared() > 0.0f && !m_controller->IsRunning() && !m_controller->IsAiming() &&
				FindWall(m_transform->GetPosition(), input, ChestRayHeight, m_playerRadius + m_reach, normal, distance) &&
				input.Dot(-normal) >= std::cos(m_maxAngle)) {
				m_pushTimer += deltaTime;
				if (m_pushTimer >= m_pushSeconds) {
					Enter(normal, input);
				}
			}
			else {
				m_pushTimer = 0.0f;
			}
		}

		void PlayerCover::LateUpdate(float deltaTime)
		{
			(void)deltaTime;
			// 端から体を出している間・立ち上がっている間は、位置を戻さない（構えを離すと元の位置へ戻る）。
			if (!IsInCover() || m_aimState != AimState::None) {
				return;
			}
			// 押し戻し後の位置で、体が全部壁の陰か確かめる。外れていれば（端を越えた）、陰に入っていた最後の位置へ戻して止める。
			const Engine::Vector3 coverNormal = m_controller->GetCoverNormal();
			Engine::Vector3 position = m_transform->GetPosition();
			if (IsBodyCovered(position, coverNormal)) {
				// 少し離れてしまったら、体を壁へ戻す。
				Engine::Vector3 normal;
				float distance = 0.0f;
				if (FindWall(position, -coverNormal, GetFollowHeight(), m_playerRadius + FollowRayMargin, normal, distance)) {
					const float gap = distance - m_playerRadius;
					if (gap > CoverGap * 4.0f) {
						position -= coverNormal * (gap - CoverGap);
						m_transform->SetPosition(position);
					}
				}
				m_lastValidPosition = position;
				return;
			}
			position.x = m_lastValidPosition.x;
			position.z = m_lastValidPosition.z;
			m_transform->SetPosition(position);
			Engine::Vector3 normal;
			float distance = 0.0f;
			if (!FindWall(position, -coverNormal, GetFollowHeight(), m_playerRadius + FollowRayMargin, normal, distance)) {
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
			m_aimState = AimState::None;
			m_leanBlend = 0.0f;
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

		void PlayerCover::SetLeanParameters(float distance, float seconds) noexcept
		{
			if (std::isfinite(distance) && distance >= 0.0f && std::isfinite(seconds) && seconds > 0.0f) {
				m_leanDistance = distance;
				m_leanSeconds = seconds;
			}
		}

		bool PlayerCover::IsInCover() const noexcept
		{
			return m_controller && m_controller->IsInCover();
		}

		bool PlayerCover::IsAtEdge() const
		{
			if (!IsInCover() || !m_transform) {
				return false;
			}
			// 進む向きの、体の先の少し向こうで背中側に同じ壁が無ければ端。
			const Engine::Vector3 coverNormal = m_controller->GetCoverNormal();
			const Engine::Vector3 probe = m_transform->GetPosition() +
				m_controller->GetCoverFacing() * (m_playerRadius + EdgeProbeDistance);
			Engine::Vector3 normal;
			float distance = 0.0f;
			return !FindWall(probe, -coverNormal, GetFollowHeight(), m_playerRadius + FollowRayMargin, normal, distance) ||
				normal.Dot(coverNormal) < SameWallCosine;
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
			// 床や箱の上面のような水平な面には肩を付けない。
			if (std::abs(hit.Normal.y) > WallNormalMaxY) {
				return false;
			}
			outNormal = Engine::Vector3(hit.Normal.x, 0.0f, hit.Normal.z);
			outNormal.Normalize();
			outDistance = hit.Distance;
			return true;
		}

		bool PlayerCover::IsBodyCovered(const Engine::Vector3& position, const Engine::Vector3& coverNormal) const
		{
			// 体の中心と、壁に沿った両脇（体の端の少し内側）の3か所で、背中側に同じ向きの壁があれば、体は全部壁の陰。
			const Engine::Vector3 tangent = TangentOf(coverNormal);
			const float side = m_playerRadius - SideRayInset;
			for (const float offset : { 0.0f, side, -side }) {
				Engine::Vector3 normal;
				float distance = 0.0f;
				if (!FindWall(position + tangent * offset, -coverNormal, GetFollowHeight(),
					m_playerRadius + FollowRayMargin, normal, distance) ||
					normal.Dot(coverNormal) < SameWallCosine) {
					return false;
				}
			}
			return true;
		}

		float PlayerCover::GetFollowHeight() const noexcept
		{
			return m_isLowCover ? LowRayHeight : ChestRayHeight;
		}

		void PlayerCover::Enter(const Engine::Vector3& wallNormal, const Engine::Vector3& input)
		{
			Engine::Vector3 position = m_transform->GetPosition();
			// 目の少し下の高さで壁が無ければ、腰の高さの低い物陰とみなす。
			Engine::Vector3 normal;
			float distance = 0.0f;
			m_isLowCover = !FindWall(position, -wallNormal, LowCoverCheckHeight, m_playerRadius + m_reach + 5.0f, normal, distance);

			// 体を壁へ付ける（体の表面と壁の間をCoverGapにする）。
			if (FindWall(position, -wallNormal, GetFollowHeight(), m_playerRadius + m_reach + FollowRayMargin, normal, distance)) {
				position -= wallNormal * (distance - m_playerRadius - CoverGap);
			}
			// 体が全部壁の陰に入る位置を、壁に沿って半径の範囲で探す。見つからない（体より細い柱など）なら入らない。
			const Engine::Vector3 tangent = TangentOf(wallNormal);
			bool found = false;
			for (int step = 0; step <= static_cast<int>(m_playerRadius) * 2 && !found; ++step) {
				const float offset = (step % 2 == 0 ? 1.0f : -1.0f) * static_cast<float>((step + 1) / 2);
				if (IsBodyCovered(position + tangent * offset, wallNormal)) {
					position += tangent * offset;
					found = true;
				}
			}
			if (!found) {
				m_isLowCover = false;
				m_pushTimer = 0.0f;
				return;
			}
			m_transform->SetPosition(position);
			m_lastValidPosition = position;

			// 入る前の入力に横の成分があればその向き、無ければ入る前の体の向きに近い側を向く。
			const float lateral = input.Dot(tangent);
			Engine::Vector3 facingHint = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
			if (std::abs(lateral) > FacingInputThreshold) {
				facingHint = tangent * lateral;
			}
			m_wasCrouching = m_controller->IsCrouching();
			if (m_isLowCover) {
				m_controller->SetCrouching(true);
			}
			m_controller->EnterCover(wallNormal, facingHint, m_sideSpeed);
			m_aimState = AimState::None;
			m_leanBlend = 0.0f;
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
			m_aimState = AimState::None;
			m_leanBlend = 0.0f;
			m_pushTimer = 0.0f;
		}

		void PlayerCover::UpdateAim(float deltaTime)
		{
			const bool aiming = m_controller->IsAiming();
			switch (m_aimState) {
			case AimState::None:
				if (!aiming) {
					return;
				}
				if (m_isLowCover) {
					// 低い物陰では立ち上がって、物陰越しに狙う。
					m_aimState = AimState::PopUp;
					m_controller->SetCrouching(false);
					m_controller->SetCoverMovementLocked(true);
				}
				else if (IsAtEdge()) {
					// 壁の端では、進む向きへ体を出して狙う。出る前の位置へ戻れるよう覚えておく。
					m_aimState = AimState::LeanOut;
					m_coverPosition = m_transform->GetPosition();
					m_leanBlend = 0.0f;
					m_controller->SetCoverMovementLocked(true);
				}
				else {
					// 壁の途中で構えたら、カバーを抜けて構える。
					Exit();
				}
				return;
			case AimState::PopUp:
				if (!aiming) {
					m_controller->SetCrouching(true);
					m_controller->SetCoverMovementLocked(false);
					m_aimState = AimState::None;
				}
				return;
			case AimState::LeanOut: {
				const float step = deltaTime / m_leanSeconds;
				m_leanBlend = std::clamp(m_leanBlend + (aiming ? step : -step), 0.0f, 1.0f);
				Engine::Vector3 position = m_coverPosition +
					m_controller->GetCoverFacing() * (m_leanDistance * m_leanBlend);
				position.y = m_transform->GetPosition().y;
				m_transform->SetPosition(position);
				if (!aiming && m_leanBlend <= 0.0f) {
					m_controller->SetCoverMovementLocked(false);
					m_lastValidPosition = position;
					m_aimState = AimState::None;
				}
				return;
			}
			}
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
