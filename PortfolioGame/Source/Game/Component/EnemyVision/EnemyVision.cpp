#include "EnemyVision.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "../PlayerController/PlayerController.h"
#include "../PlayerHiding/PlayerHiding.h"
#include "../../Utility/ScreenProjection.h"
#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Utility/DebugUI.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr float DirectionEpsilon = 1.0e-6f;

			// 視線を遮るレイヤー。カメラの壁回避と同じく、壁・柱と床を遮蔽物にする。
			constexpr Engine::LayerMask SightBlockMask =
				Engine::LayerMask::FromLayers({
					Engine::CollisionLayer::Wall,
					Engine::CollisionLayer::Ground });

			// デバッグ表示の扇形。床から少し浮かせ、床面と重なって見えなくならないようにする。
			constexpr float FanHeight = 2.0f;
			constexpr int FanSegments = 16;
			constexpr ImU32 FanIdleColor = IM_COL32(80, 220, 120, 200);
			constexpr ImU32 FanNoticeColor = IM_COL32(255, 210, 60, 230);
			constexpr ImU32 FanFoundColor = IM_COL32(235, 60, 50, 255);

			bool IsFinitePositive(float value) noexcept
			{
				return std::isfinite(value) && value > 0.0f;
			}
		}

		EnemyVision::EnemyVision(Engine::Component::Transform* target) noexcept
			: m_target(target)
		{
		}

		void EnemyVision::Init()
		{
			ResolveTransform();
			// UI側にthisを残さないよう、登録IDはUninitまで保持する。
			m_debugFunctionId = Engine::DebugUI::RegisterDebugFunction(
				[this]() {
					DrawDebugUI();
				});
		}

		void EnemyVision::LateUpdate(float deltaTime)
		{
			if (!m_transform) {
				ResolveTransform();
			}
			if (!m_transform || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}

			// 眠っている間は何も見ず、ゲージは空のまま。
			if (m_isBlinded) {
				m_canSeeTarget = false;
				m_awareness = 0.0f;
				return;
			}

			float distance = 0.0f;
			m_canSeeTarget = CheckSight(distance);
			if (m_canSeeTarget) {
				m_lastDistance = distance;
				m_lastSeenPosition = m_target->GetPosition();
				m_hasLastSeenPosition = true;
				// 近いほど短い秒数で満タンになり、しゃがむと遅く、走ると速く溜まる。
				m_awareness += deltaTime / GetFillSeconds(distance) * GetPostureFillMultiplier();
			}
			else {
				m_awareness -= deltaTime / m_drainSeconds;
			}
			m_awareness = std::clamp(m_awareness, 0.0f, 1.0f);
		}

		void EnemyVision::Uninit()
		{
			// DebugUIが先に終了していても、解除APIは安全に何もしない。
			Engine::DebugUI::UnregisterDebugFunction(m_debugFunctionId);
			m_debugFunctionId = Engine::InvalidDebugFunctionId;
			m_transform = nullptr;
			m_target = nullptr;
			m_targetPosture = nullptr;
			m_targetHiding = nullptr;
			m_awareness = 0.0f;
			m_canSeeTarget = false;
			m_hasLastSeenPosition = false;
		}

		bool EnemyVision::CanSeeTargetNow()
		{
			if (!m_transform) {
				ResolveTransform();
			}
			if (m_isBlinded) {
				return false;
			}
			float distance = 0.0f;
			return CheckSight(distance);
		}

		void EnemyVision::ResetAwareness() noexcept
		{
			m_awareness = 0.0f;
			m_canSeeTarget = false;
			m_hasLastSeenPosition = false;
			m_lastDistance = 0.0f;
		}

		void EnemyVision::ForceFullAwareness(const Engine::Vector3& lastSeenPosition) noexcept
		{
			m_awareness = 1.0f;
			m_lastSeenPosition = lastSeenPosition;
			m_hasLastSeenPosition = true;
		}

		void EnemyVision::SetSuspicion(float level, const Engine::Vector3& lookPosition) noexcept
		{
			if (!std::isfinite(level)) {
				return;
			}
			m_awareness = std::clamp((std::max)(m_awareness, level), 0.0f, 1.0f);
			m_lastSeenPosition = lookPosition;
			m_hasLastSeenPosition = true;
		}

		void EnemyVision::SetBlinded(bool blinded) noexcept
		{
			m_isBlinded = blinded;
			if (blinded) {
				m_awareness = 0.0f;
				m_canSeeTarget = false;
			}
		}

		bool EnemyVision::CanSeePoint(const Engine::Vector3& point)
		{
			if (!m_transform) {
				ResolveTransform();
			}
			float distance = 0.0f;
			if (!m_transform || m_isBlinded || !IsInViewFan(point, distance)) {
				return false;
			}
			const Engine::Vector3 eye = m_transform->GetPosition() + Engine::Vector3(0.0f, m_eyeHeight, 0.0f);
			return IsLineClear(eye, point);
		}

		void EnemyVision::SetTarget(Engine::Component::Transform* target) noexcept
		{
			m_target = target;
			if (!m_target) {
				m_canSeeTarget = false;
			}
		}

		void EnemyVision::SetViewDistance(float distance) noexcept
		{
			if (IsFinitePositive(distance)) {
				m_viewDistance = distance;
			}
		}

		void EnemyVision::SetHalfAngle(float radians) noexcept
		{
			// 真後ろまで含めると扇形の判定にならないため、180度未満に限る。
			if (IsFinitePositive(radians) && radians < Engine::PI) {
				m_halfAngle = radians;
			}
		}

		void EnemyVision::SetEyeHeight(float height) noexcept
		{
			if (std::isfinite(height)) {
				m_eyeHeight = height;
			}
		}

		void EnemyVision::SetTargetSightHeights(float headHeight, float chestHeight) noexcept
		{
			if (std::isfinite(headHeight) && std::isfinite(chestHeight)) {
				m_targetHeadHeight = headHeight;
				m_targetChestHeight = chestHeight;
			}
		}

		void EnemyVision::SetTargetCrouchSightHeights(float headHeight, float chestHeight) noexcept
		{
			if (std::isfinite(headHeight) && std::isfinite(chestHeight)) {
				m_targetCrouchHeadHeight = headHeight;
				m_targetCrouchChestHeight = chestHeight;
			}
		}

		void EnemyVision::SetPostureFillMultipliers(float crouching, float running) noexcept
		{
			if (std::isfinite(crouching) && crouching >= 0.0f &&
				std::isfinite(running) && running >= 0.0f) {
				m_crouchingFillMultiplier = crouching;
				m_runningFillMultiplier = running;
			}
		}

		void EnemyVision::SetFillSeconds(
			float nearDistance, float nearFillSeconds, float farFillSeconds) noexcept
		{
			if (std::isfinite(nearDistance) && nearDistance >= 0.0f &&
				IsFinitePositive(nearFillSeconds) && IsFinitePositive(farFillSeconds)) {
				m_nearDistance = nearDistance;
				m_nearFillSeconds = nearFillSeconds;
				m_farFillSeconds = farFillSeconds;
			}
		}

		void EnemyVision::SetDrainSeconds(float seconds) noexcept
		{
			if (IsFinitePositive(seconds)) {
				m_drainSeconds = seconds;
			}
		}

		void EnemyVision::SetDebugLabel(std::string label)
		{
			m_debugLabel = std::move(label);
		}

		void EnemyVision::ResolveTransform() noexcept
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner
				? owner->GetComponent<Engine::Component::Transform>()
				: nullptr;
		}

		bool EnemyVision::CheckSight(float& outDistance)
		{
			if (!m_transform || !m_target) {
				return false;
			}
			// 隠れ場所に隠れている主人公は見えない。
			if (m_targetHiding && m_targetHiding->IsHidden()) {
				return false;
			}

			const Engine::Vector3 position = m_transform->GetPosition();
			const Engine::Vector3 targetPosition = m_target->GetPosition();
			float distance = 0.0f;
			if (!IsInViewFan(targetPosition, distance)) {
				return false;
			}

			// 頭と胴のどちらかへ視線が通れば見えている。物陰から頭だけ出ていても見つかる。
			const Engine::Vector3 eye = position + Engine::Vector3(0.0f, m_eyeHeight, 0.0f);
			// しゃがんでいれば低い位置へ視線を通すので、低い物陰に隠れられる。
			const bool isCrouching = IsTargetCrouching();
			const std::array<float, 2> sightHeights = {
				isCrouching ? m_targetCrouchHeadHeight : m_targetHeadHeight,
				isCrouching ? m_targetCrouchChestHeight : m_targetChestHeight };
			for (const float height : sightHeights) {
				if (IsLineClear(eye, targetPosition + Engine::Vector3(0.0f, height, 0.0f))) {
					outDistance = distance;
					return true;
				}
			}
			return false;
		}

		bool EnemyVision::IsInViewFan(const Engine::Vector3& point, float& outDistance) const noexcept
		{
			if (!m_transform) {
				return false;
			}
			// 扇形は水平面で判定し、高さの差は視線のレイだけで扱う。
			Engine::Vector3 toPoint = point - m_transform->GetPosition();
			toPoint.y = 0.0f;
			const float distance = toPoint.Length();
			if (!std::isfinite(distance) || distance > m_viewDistance) {
				return false;
			}
			// 重なるほど近ければ向きに関係なく見えているものとし、正規化の失敗も避ける。
			if (distance > DirectionEpsilon) {
				const Engine::Vector3 forward = GetForward();
				const float cosine = forward.Dot(toPoint / distance);
				if (cosine < std::cos(m_halfAngle)) {
					return false;
				}
			}
			outDistance = distance;
			return true;
		}

		bool EnemyVision::IsLineClear(const Engine::Vector3& from, const Engine::Vector3& to)
		{
			Engine::Vector3 direction = to - from;
			const float length = direction.Length();
			if (!std::isfinite(length)) {
				return false;
			}
			if (length <= DirectionEpsilon) {
				return true;
			}
			direction /= length;

			// 主人公と鬼は遮蔽レイヤーに含まれないので、自身や相手のColliderを除外する指定は不要。
			Engine::Collision::RaycastHit hit;
			const bool blocked = Engine::Manager::ColliderManager::Instance().Raycast(
				from,
				direction,
				length,
				SightBlockMask,
				hit);
			return !blocked;
		}

		float EnemyVision::GetFillSeconds(float distance) const noexcept
		{
			const float range = m_viewDistance - m_nearDistance;
			if (range <= DirectionEpsilon) {
				return m_nearFillSeconds;
			}
			const float ratio = std::clamp((distance - m_nearDistance) / range, 0.0f, 1.0f);
			return m_nearFillSeconds + (m_farFillSeconds - m_nearFillSeconds) * ratio;
		}

		float EnemyVision::GetPostureFillMultiplier() const noexcept
		{
			if (!m_targetPosture) {
				return 1.0f;
			}
			if (m_targetPosture->IsRunning()) {
				return m_runningFillMultiplier;
			}
			return m_targetPosture->IsCrouching() ? m_crouchingFillMultiplier : 1.0f;
		}

		bool EnemyVision::IsTargetCrouching() const noexcept
		{
			return m_targetPosture && m_targetPosture->IsCrouching();
		}

		Engine::Vector3 EnemyVision::GetForward() const noexcept
		{
			if (!m_transform) {
				return Engine::Vector3::UnitZ;
			}
			Engine::Vector3 forward = Engine::Vector3::Transform(
				Engine::Vector3::UnitZ, m_transform->GetRotation());
			forward.y = 0.0f;
			if (forward.LengthSquared() <= DirectionEpsilon) {
				return Engine::Vector3::UnitZ;
			}
			forward.Normalize();
			return forward;
		}

		void EnemyVision::DrawDebugUI()
		{
			// 実行中の状態を表示するだけ。視界の広さなどの調整値は、シーンエディタのインスペクターから変える（Reflect）。
			// EnemyControllerと同じグループ（鬼の名前）のタブへ、1体ぶんの情報をまとめる。
			if (Engine::DebugUI::BeginDebugPanel(m_debugLabel.c_str(), "視界")) {
				ImGui::Text("気づき: %.2f", m_awareness);
				ImGui::Text("見えている: %s", m_canSeeTarget ? "はい" : "いいえ");
				ImGui::Text("最後に見えた距離: %.1f", m_lastDistance);
				ImGui::Text("主人公の姿勢の倍率: %.2f", GetPostureFillMultiplier());
				ImGui::Checkbox("視界の扇形を表示", &m_isFanVisible);
				Engine::DebugUI::EndDebugPanel();
			}

			if (m_isFanVisible) {
				DrawViewFan();
			}
		}

		void EnemyVision::DrawViewFan()
		{
			ImDrawList* drawList = ImGui::GetBackgroundDrawList();
			if (!drawList || !m_transform) {
				return;
			}

			const ImU32 color = m_awareness >= 1.0f
				? FanFoundColor
				: (m_awareness > 0.0f ? FanNoticeColor : FanIdleColor);
			const float thickness = 2.0f * Utility::GetUiScale();
			const Engine::Vector3 center =
				m_transform->GetPosition() + Engine::Vector3(0.0f, FanHeight, 0.0f);
			const Engine::Vector3 forward = GetForward();
			const float forwardYaw = std::atan2(forward.x, forward.z);

			// 扇形の外周を線分でつなぎ、両端から中心へ戻す。カメラの後ろにかかる線分は描かない。
			const auto pointAt = [&](float yaw) {
				return center + Engine::Vector3(std::sin(yaw), 0.0f, std::cos(yaw)) * m_viewDistance;
			};
			const auto drawSegment = [&](const Engine::Vector3& from, const Engine::Vector3& to) {
				ImVec2 screenFrom;
				ImVec2 screenTo;
				if (Utility::ProjectToScreen(from, screenFrom) &&
					Utility::ProjectToScreen(to, screenTo)) {
					drawList->AddLine(screenFrom, screenTo, color, thickness);
				}
			};

			Engine::Vector3 previous = pointAt(forwardYaw - m_halfAngle);
			drawSegment(center, previous);
			for (int index = 1; index <= FanSegments; ++index) {
				const float ratio = static_cast<float>(index) / static_cast<float>(FanSegments);
				const Engine::Vector3 current =
					pointAt(forwardYaw - m_halfAngle + m_halfAngle * 2.0f * ratio);
				drawSegment(previous, current);
				previous = current;
			}
			drawSegment(previous, center);
		}

		void EnemyVision::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			using Engine::Editor::ReflectFloat;
			ReflectFloat(visitor, "viewDistance", "見える距離", m_viewDistance, { 10.0f, 1500.0f, "%.0f" }, [this](float value) { SetViewDistance(value); });
			Engine::Editor::ReflectAngle(visitor, "halfAngle", "正面から左右の角度", m_halfAngle, 1.0f, 179.0f, [this](float value) { SetHalfAngle(value); });
			ReflectFloat(visitor, "eyeHeight", "目の高さ", m_eyeHeight, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetEyeHeight(value); });
			float head = m_targetHeadHeight;
			float chest = m_targetChestHeight;
			bool changed = visitor.Float("targetHeadHeight", "視線を通す頭の高さ（立ち）", head, { 0.0f, 200.0f, "%.1f" });
			changed |= visitor.Float("targetChestHeight", "視線を通す胴の高さ（立ち）", chest, { 0.0f, 200.0f, "%.1f" });
			if (changed) {
				SetTargetSightHeights(head, chest);
			}
			head = m_targetCrouchHeadHeight;
			chest = m_targetCrouchChestHeight;
			changed = visitor.Float("targetCrouchHeadHeight", "視線を通す頭の高さ（しゃがみ）", head, { 0.0f, 200.0f, "%.1f" });
			changed |= visitor.Float("targetCrouchChestHeight", "視線を通す胴の高さ（しゃがみ）", chest, { 0.0f, 200.0f, "%.1f" });
			if (changed) {
				SetTargetCrouchSightHeights(head, chest);
			}
			float crouching = m_crouchingFillMultiplier;
			float running = m_runningFillMultiplier;
			changed = visitor.Float("crouchingFillMultiplier", "ゲージの速さの倍率（しゃがみ）", crouching, { 0.0f, 3.0f, "%.2f" });
			changed |= visitor.Float("runningFillMultiplier", "ゲージの速さの倍率（走り）", running, { 0.0f, 3.0f, "%.2f" });
			if (changed) {
				SetPostureFillMultipliers(crouching, running);
			}
			float nearDistance = m_nearDistance;
			float nearFillSeconds = m_nearFillSeconds;
			float farFillSeconds = m_farFillSeconds;
			changed = visitor.Float("nearDistance", "近いとみなす距離", nearDistance, { 0.0f, 1500.0f, "%.0f" });
			changed |= visitor.Float("nearFillSeconds", "近い時に満タンになる秒数", nearFillSeconds, { 0.05f, 10.0f, "%.2f" });
			changed |= visitor.Float("farFillSeconds", "遠い時に満タンになる秒数", farFillSeconds, { 0.05f, 10.0f, "%.2f" });
			if (changed) {
				SetFillSeconds(nearDistance, nearFillSeconds, farFillSeconds);
			}
			ReflectFloat(visitor, "drainSeconds", "満タンから空になる秒数", m_drainSeconds, { 0.05f, 10.0f, "%.2f" }, [this](float value) { SetDrainSeconds(value); });
		}
	} // namespace Component
} // namespace Game
