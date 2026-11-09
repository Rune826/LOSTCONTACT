#include "PlayerCover.h"

#include <algorithm>
#include <cmath>

#include "../CharacterFigure/CharacterFigure.h"
#include "../PlayerCamera/PlayerCamera.h"
#include "../PlayerController/PlayerController.h"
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
			// 体の両端のレイは、体の端から少し内側で飛ばす（壁の端ちょうどで当たり外れが揺れないように）。
			constexpr float SideRayInset = 1.0f;
			// 進む向きの、体の先からこの距離の所に壁が無ければ「壁の端」とみなす。
			constexpr float EdgeProbeDistance = 6.0f;
			// 背中側の壁がこれより大きく向きを変えたら、別の面（角の向こう）とみなす。
			constexpr float SameWallCosine = 0.8f;
			// 壁から離れる方への入力がこれ以上なら抜ける。
			constexpr float ExitInputCosine = 0.5f;
			// 向きを変えた・姿勢の値を変えたなどで体の広がりが増えた時に、陰に入る位置を探す範囲（体の半径の倍）と、
			// そこへ戻す速さ（units/s。一瞬で飛ばないように）。
			constexpr float CoverSearchRadiusScale = 2.0f;
			constexpr float CoverRecoverSpeed = 80.0f;
			// 入る前の向きの横成分がこれより小さければ、入る前の体の向きで向く側を決める。
			constexpr float FacingInputThreshold = 0.05f;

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
			// UI側にthisを残さないよう、登録IDはUninitまで保持する。
			m_debugFunctionId = Engine::DebugUI::RegisterDebugFunction(
				[this]() {
					DrawDebugUI();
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
			// 端から体を出している間・立ち上がっている間は、位置を戻さない（構えを離すと元の位置へ戻る）。
			if (!IsInCover() || m_aimState != AimState::None) {
				return;
			}
			// 押し戻し後の位置で、体が全部壁の陰か確かめる。外れていれば（端を越えた）、陰に入っていた最後の位置へ戻して止める。
			const Engine::Vector3 coverNormal = m_controller->GetCoverNormal();
			const Engine::Vector3 facing = m_controller->GetCoverFacing();
			Engine::Vector3 position = m_transform->GetPosition();
			if (IsBodyCovered(position, coverNormal, facing)) {
				// 少し離れてしまったら、体を壁へ戻す。
				Engine::Vector3 normal;
				float distance = 0.0f;
				if (FindWall(position, -coverNormal, GetFollowHeight(), m_playerRadius + FollowRayMargin, normal, distance)) {
					const float gap = distance - m_playerRadius;
					if (gap > CoverGap * 4.0f) {
						position -= coverNormal * (gap - CoverGap);
						SetPositionAndRefollow(position);
					}
				}
				m_lastValidPosition = position;
				return;
			}
			// 端を越えた。陰に入っていた最後の位置へ戻して止める。
			// その位置でも陰から出ている（向きを変えて体の前が端の側になった時など）なら、陰に入る一番近い位置へ少しずつ戻す。
			Engine::Vector3 last(m_lastValidPosition.x, position.y, m_lastValidPosition.z);
			Engine::Vector3 covered = last;
			if (!IsBodyCovered(last, coverNormal, facing) &&
				FindCoveredPosition(covered, coverNormal, facing, m_playerRadius * CoverSearchRadiusScale)) {
				const Engine::Vector3 toCovered = covered - last;
				const float length = toCovered.Length();
				const float maxStep = CoverRecoverSpeed * (std::isfinite(deltaTime) ? (std::max)(deltaTime, 0.0f) : 0.0f);
				m_lastValidPosition = length <= maxStep ? covered : last + toCovered * (maxStep / length);
			}
			position.x = m_lastValidPosition.x;
			position.z = m_lastValidPosition.z;
			SetPositionAndRefollow(position);
			Engine::Vector3 normal;
			float distance = 0.0f;
			if (!FindWall(position, -coverNormal, GetFollowHeight(), m_playerRadius + FollowRayMargin, normal, distance)) {
				Exit();
			}
		}

		void PlayerCover::Uninit()
		{
			Engine::DebugUI::UnregisterDebugFunction(m_debugFunctionId);
			m_debugFunctionId = Engine::InvalidDebugFunctionId;
			m_controller = nullptr;
			m_figure = nullptr;
			m_camera = nullptr;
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
			// 進む向きの、体の先（見た目の広がりを含む）の少し向こうで背中側に同じ壁が無ければ端。
			const Engine::Vector3 coverNormal = m_controller->GetCoverNormal();
			const Engine::Vector3 facing = m_controller->GetCoverFacing();
			float front = 0.0f;
			float back = 0.0f;
			GetBodyExtents(coverNormal, facing, front, back);
			const Engine::Vector3 probe = m_transform->GetPosition() + facing * (front + EdgeProbeDistance);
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

		bool PlayerCover::IsBodyCovered(
			const Engine::Vector3& position, const Engine::Vector3& coverNormal, const Engine::Vector3& facing) const
		{
			// 体の中心と、壁に沿った前後の端（見た目の広がりを含む体の端の少し内側）の3か所で、背中側に同じ向きの壁があれば、体は全部壁の陰。
			float front = 0.0f;
			float back = 0.0f;
			GetBodyExtents(coverNormal, facing, front, back);
			for (const float offset : { 0.0f, front - SideRayInset, -(back - SideRayInset) }) {
				Engine::Vector3 normal;
				float distance = 0.0f;
				if (!FindWall(position + facing * offset, -coverNormal, GetFollowHeight(),
					m_playerRadius + FollowRayMargin, normal, distance) ||
					normal.Dot(coverNormal) < SameWallCosine) {
					return false;
				}
			}
			return true;
		}

		bool PlayerCover::FindCoveredPosition(
			Engine::Vector3& position, const Engine::Vector3& coverNormal, const Engine::Vector3& facing, float maxOffset) const
		{
			const int steps = static_cast<int>(maxOffset) * 2;
			for (int step = 0; step <= steps; ++step) {
				const float offset = (step % 2 == 0 ? 1.0f : -1.0f) * static_cast<float>((step + 1) / 2);
				if (IsBodyCovered(position + facing * offset, coverNormal, facing)) {
					position += facing * offset;
					return true;
				}
			}
			return false;
		}

		void PlayerCover::GetBodyExtents(
			const Engine::Vector3& coverNormal, const Engine::Vector3& facing, float& outFront, float& outBack) const noexcept
		{
			outFront = m_playerRadius;
			outBack = m_playerRadius;
			if (!m_figure) {
				return;
			}
			// 体の右は、正面(+Z)を回した向きから求める（CharacterFigureと同じ）。
			const Engine::Vector3 right(facing.z, 0.0f, -facing.x);
			const bool wallOnRight = (-coverNormal).Dot(right) >= 0.0f;
			const CharacterFigure::CoverExtent extent = m_figure->GetCoverExtent(wallOnRight, m_controller->IsCrouching());
			outFront = (std::max)(outFront, extent.Front);
			outBack = (std::max)(outBack, extent.Back);
		}

		void PlayerCover::SetPositionAndRefollow(const Engine::Vector3& position)
		{
			m_transform->SetPosition(position);
			// カメラは主人公より先にLateUpdateで追従を済ませているので、直した位置へ同じフレームのうちに追従し直させる。
			// そうしないと、カメラが直す前の位置を見たまま描かれ、壁の端で押し続けると画面が揺れる。
			if (m_camera) {
				m_camera->RefollowTarget();
			}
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
			// 入る前の入力に横の成分があればその向き、無ければ入る前の体の向きに近い側を向く（PlayerController::EnterCoverと同じ決め方）。
			const Engine::Vector3 tangent = TangentOf(wallNormal);
			const float lateral = input.Dot(tangent);
			Engine::Vector3 facingHint = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
			if (std::abs(lateral) > FacingInputThreshold) {
				facingHint = tangent * lateral;
			}
			const Engine::Vector3 facing = tangent.Dot(facingHint) >= 0.0f ? tangent : -tangent;
			// 低い物陰ではしゃがむので、体の広がりもしゃがんだ姿勢で測る。
			m_wasCrouching = m_controller->IsCrouching();
			if (m_isLowCover) {
				m_controller->SetCrouching(true);
			}
			// 体が全部壁の陰に入る位置を、壁に沿って体の広がり（前後の大きい方）の範囲で探す。見つからない（体より細い柱など）なら入らない。
			float front = 0.0f;
			float back = 0.0f;
			GetBodyExtents(wallNormal, facing, front, back);
			if (!FindCoveredPosition(position, wallNormal, facing, (std::max)(front, back))) {
				if (m_isLowCover && !m_wasCrouching) {
					m_controller->SetCrouching(false);
				}
				m_isLowCover = false;
				m_pushTimer = 0.0f;
				return;
			}
			m_transform->SetPosition(position);
			m_lastValidPosition = position;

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
					// 端で止まる位置は見た目の体の前の広がりの分だけ手前になるので、その分も多く出す。
					m_aimState = AimState::LeanOut;
					m_coverPosition = m_transform->GetPosition();
					float front = 0.0f;
					float back = 0.0f;
					GetBodyExtents(m_controller->GetCoverNormal(), m_controller->GetCoverFacing(), front, back);
					m_leanOutDistance = m_leanDistance + front - m_playerRadius;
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
					m_controller->GetCoverFacing() * (m_leanOutDistance * m_leanBlend);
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

		void PlayerCover::DrawDebugUI()
		{
			// 実行中の状態確認と仮調整だけを行い、企画書の正式値は変更しない。
			if (!Engine::DebugUI::BeginDebugPanel("主人公", "カバー")) {
				return;
			}
			const bool inCover = IsInCover();
			static constexpr const char* AimStateNames[] = { "なし", "端から体を出す", "立ち上がる" };
			ImGui::Text("カバー: %s%s / 構え: %s / 端: %s",
				inCover ? "中" : "外",
				inCover && m_isLowCover ? "（低い物陰）" : "",
				AimStateNames[static_cast<int>(m_aimState)],
				inCover && IsAtEdge() ? "はい" : "いいえ");
			if (inCover) {
				float front = 0.0f;
				float back = 0.0f;
				GetBodyExtents(m_controller->GetCoverNormal(), m_controller->GetCoverFacing(), front, back);
				ImGui::Text("体の前 %.1f / 後ろ %.1f（当たり判定の半径 %.1f）", front, back, m_playerRadius);
			}
			ImGui::Separator();
			ImGui::SliderFloat("壁に沿う速さ", &m_sideSpeed, 0.0f, 200.0f, "%.1f");
			ImGui::SliderFloat("端から出す距離", &m_leanDistance, 0.0f, 80.0f, "%.1f");
			ImGui::SliderFloat("出す・戻す秒数", &m_leanSeconds, 0.02f, 1.0f, "%.2f");
			ImGui::SliderFloat("壁へ届く距離", &m_reach, 0.0f, 60.0f, "%.1f");
			ImGui::SliderFloat("押し続ける秒数", &m_pushSeconds, 0.0f, 1.0f, "%.2f");
			ImGui::SliderAngle("壁へ向かう向きのずれ", &m_maxAngle, 1.0f, 89.0f);
			Engine::DebugUI::EndDebugPanel();
		}
	} // namespace Component
} // namespace Game
