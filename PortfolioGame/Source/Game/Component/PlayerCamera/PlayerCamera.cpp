#include "PlayerCamera.h"

#include <algorithm>
#include <cmath>

#include "../../../Engine/Component/Collider/Collider.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/DebugUI.h"

namespace Game {
	namespace Component {
		// 現在のシーンで有効なPlayerCamera。複数同時に有効化できない。
		PlayerCamera* PlayerCamera::s_activeCamera = nullptr;
		bool PlayerCamera::s_shouldRelockMouse = false;

		namespace {
			constexpr float OrbitDistanceEpsilon = 1.0e-6f;
			constexpr float PitchLimitMargin = 1.0e-4f;

			// 壁面から残す余白。壁パネルの厚み（FBX20×KitScale0.75＝15）と同じ値にし、
			// 角をかすめる場合でも板1枚ぶんの猶予を確保する。
			constexpr float OcclusionMargin = 15.0f;
			// 通常はこれより寄らない。通路幅150の中で主人公モデル全体が映る距離。
			constexpr float PreferredMinDistance = 20.0f;
			// 余白を取れないほど壁が近いとき、ヒット距離のうちカメラを置ける割合。
			constexpr float OccludedDistanceRatio = 0.8f;
			// 距離0ではGetForwardが既定方向へ退避して視線が壊れるため、その下限。
			constexpr float MinFollowDistance = 2.0f;
			// 離れる方向へ戻す速さ。Playerの移動速度より速くし、壁際を離れたら素早く復帰する。
			constexpr float DistanceExtendSpeed = 200.0f;

			// 遮蔽として扱うレイヤー。壁・柱・門に加え、床と天井も対象にする。
			constexpr Engine::LayerMask OcclusionQueryMask =
				Engine::LayerMask::FromLayers({
					Engine::CollisionLayer::Wall,
					Engine::CollisionLayer::Ground });

			bool IsFiniteVector(const Engine::Vector3& value) noexcept
			{
				return std::isfinite(value.x) &&
					std::isfinite(value.y) &&
					std::isfinite(value.z);
			}

			// Transformの論理的な正面（+Z）から、水平面上のYawを求める。
			float GetTargetYaw(
				const Engine::Component::Transform* target) noexcept
			{
				if (!target) {
					return 0.0f;
				}

				Engine::Vector3 forward = Engine::Vector3::Transform(
					Engine::Vector3::UnitZ,
					target->GetRotation());
				forward.y = 0.0f;
				if (forward.LengthSquared() <= OrbitDistanceEpsilon) {
					return 0.0f;
				}

				forward.Normalize();
				return std::atan2(forward.x, forward.z);
			}
		}

		PlayerCamera::PlayerCamera(
			Engine::Component::Transform* target) noexcept
			: m_target(target)
		{
			RecalculateOrbitFromOffsets();
		}

		void PlayerCamera::Init()
		{
			// グローバルな入力・描画先が競合しないよう、同時有効化を拒否する。
			if (s_activeCamera && s_activeCamera != this) {
				Engine::LogError(
					"PlayerCameraは複数同時に有効化できません。");

				// GameObjectには残るが、更新・描画されないようにする。
				SetActive(false);
				return;
			}

			s_activeCamera = this;
			m_isRegistered = true;
			// 作り直しの前にマウスを捕まえていたら（リトライ）、クリックし直さなくても視点を回せるよう捕まえ直す。
			if (s_shouldRelockMouse) {
				s_shouldRelockMouse = false;
				Engine::Manager::InputManager::Instance().SetMouseLocked(true);
			}

			// 初期オフセットを、現在のPlayerの向きに合わせた世界軌道角へ変換する。
			RecalculateOrbitFromOffsets();

			// 汎用CameraControllerにTransform解決と行列初期化を任せる。
			Engine::Component::CameraController::Init();
			ResolveCameraTransform();

			// Scene再生成時も、開始位置で壁へ埋まらない距離から始める。
			if (!ApplyFollowTransform(0.0f, true)) {
				ReportMissingTarget();
			}

			// 初期フレームから追従後のカメラ行列を利用できるようにする。
			Engine::Component::CameraController::Update(0.0f);
		}

		void PlayerCamera::Update(float deltaTime)
		{
			// 現在のシーンで有効なPlayerCameraでなければ、マウス入力を受け付けない。
			if (s_activeCamera != this) {
				return;
			}

			// 構えの肩越し視点へ、一定の秒数をかけて寄る・戻る。
			if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
				const float step = m_aimBlendSeconds > 0.0f ? deltaTime / m_aimBlendSeconds : 1.0f;
				// 寄せる側は、向かう先へ滑らかに移る（途中はずらす量が小さくなり、中央を通って反対側へ出る）。
				// 右から左（-1〜+1）までを、決めた秒数で移る。0秒なら一瞬で替える。
				const float sideStep = m_shoulderSwitchSeconds > 0.0f ? 2.0f * deltaTime / m_shoulderSwitchSeconds : 2.0f;
				m_shoulderSide = m_shoulderSide < m_shoulderSideTarget
					? (std::min)(m_shoulderSideTarget, m_shoulderSide + sideStep)
					: (std::max)(m_shoulderSideTarget, m_shoulderSide - sideStep);
				m_aimBlend = m_isAiming
					? (std::min)(1.0f, m_aimBlend + step)
					: (std::max)(0.0f, m_aimBlend - step);
			}

			auto& input = Engine::Manager::InputManager::Instance();

			// EscはデバッグUIの状態に関係なく、いつでもマウスロックを解除する。
			if (input.IsKeyTriggered(DIK_ESCAPE)) {
				input.SetMouseLocked(false);
			}
			else if (!input.IsMouseLocked()) {
				// デバッグUIを操作するクリックでは、ゲーム側へマウスを取り込まない。
				if (input.IsMouseTriggered(
					Engine::Manager::InputManager::MouseButton::LEFT) &&
					!Engine::DebugUI::WantsMouseInput()) {
					input.SetMouseLocked(true);
				}
			}
			else {
				// F：肩越しに寄せる側を、左右で替える。
				if (input.IsKeyTriggered(DIK_F)) {
					ToggleShoulderSide();
				}
				const float deltaX = static_cast<float>(input.GetMouseDeltaX());
				const float deltaY = static_cast<float>(input.GetMouseDeltaY());

				// カメラは注視点の反対側へ動くため、右入力では軌道角を減らす。
				m_orbitYaw = DirectX::XMScalarModAngle(
					m_orbitYaw - deltaX * m_mouseSensitivity);

				// マウスを上へ動かすとカメラが注視点より下へ回り、視線は上を向く。
				m_orbitPitch = std::clamp(
					m_orbitPitch + deltaY * m_mouseSensitivity,
					m_minPitch,
					m_maxPitch);
			}

			if (!m_cameraTransform) {
				ResolveCameraTransform();
			}

			// プレイヤー更新より先に最新の旋回角を反映し、移動方向の1フレーム遅れを防ぐ。
			// 壁の判定は押し戻し後のLateUpdateで一度だけ行い、同じフレームで二重に詰めない。
			if (!ApplyFollowTransform(deltaTime, false)) {
				ReportMissingTarget();
			}

			Engine::Component::CameraController::Update(deltaTime);
		}

		void PlayerCamera::LateUpdate(float deltaTime)
		{
			// 現在のシーンで有効なPlayerCameraでなければ、追従処理を行わない。
			if (s_activeCamera != this) {
				return;
			}

			if (!m_cameraTransform) {
				ResolveCameraTransform();
			}

			// ColliderManagerがPlayerを押し戻した最終位置へ追従し、壁の遮蔽も解消する。
			if (!ApplyFollowTransform(deltaTime, true)) {
				ReportMissingTarget();
			}

			// 追従後のTransformと注視点から、同じフレームの行列を作り直す。
			Engine::Component::CameraController::Update(deltaTime);
		}

		void PlayerCamera::RefollowTarget()
		{
			if (s_activeCamera != this) {
				return;
			}
			if (!m_cameraTransform) {
				ResolveCameraTransform();
			}
			// 同じフレームの2回目なので、離れる向きの距離は進めない（LateUpdateで進めた分を二重に足さない）。
			if (!ApplyFollowTransform(0.0f, true, false)) {
				ReportMissingTarget();
				return;
			}
			Engine::Component::CameraController::Update(0.0f);
		}

		void PlayerCamera::Draw()
		{
			// 現在のシーンで有効なPlayerCameraでなければ、描画処理を行わない。
			if (s_activeCamera != this) {
				return;
			}
			Engine::Component::CameraController::Draw();
		}

		void PlayerCamera::Uninit()
		{
			// 重複して無効化されたカメラは、
			// 有効なカメラやマウスロックへ触らない。
			if (!m_isRegistered || s_activeCamera != this) {
				return;
			}

			// シーン遷移やアプリ終了後にカーソルが閉じ込められないよう解除する。
			// 捕まえていたかは覚えておき、次に作られたカメラが捕まえ直す（エディタへ入る時は先に解除されているので捕まえない）。
			s_shouldRelockMouse = Engine::Manager::InputManager::Instance().IsMouseLocked();
			Engine::Manager::InputManager::Instance().SetMouseLocked(false);
			s_activeCamera = nullptr;
			m_isRegistered = false;
			m_target = nullptr;
			m_cameraTransform = nullptr;
			m_hasReportedMissingTarget = false;
			m_currentDistance = m_orbitDistance;
			m_allowedDistance = m_orbitDistance;
			m_isAiming = false;
			m_aimBlend = 0.0f;
			Engine::Component::CameraController::Uninit();
		}

		void PlayerCamera::SetTarget(
			Engine::Component::Transform* target) noexcept
		{
			m_target = target;
			RecalculateOrbitFromOffsets();
			m_hasReportedMissingTarget = false;
		}

		void PlayerCamera::SetFollowOffset(
			const Engine::Vector3& offset) noexcept
		{
			m_followOffset = offset;
			RecalculateOrbitFromOffsets();
		}

		void PlayerCamera::SetLookAtOffset(
			const Engine::Vector3& offset) noexcept
		{
			m_lookAtOffset = offset;
			RecalculateOrbitFromOffsets();
		}

		void PlayerCamera::SetMouseSensitivity(float radiansPerCount) noexcept
		{
			if (std::isfinite(radiansPerCount) && radiansPerCount >= 0.0f) {
				m_mouseSensitivity = radiansPerCount;
			}
		}

		bool PlayerCamera::SetPitchLimits(
			float minPitchRadians,
			float maxPitchRadians) noexcept
		{
			const float verticalLimit = Engine::PI * 0.5f - PitchLimitMargin;
			if (!std::isfinite(minPitchRadians) ||
				!std::isfinite(maxPitchRadians) ||
				minPitchRadians <= -verticalLimit ||
				maxPitchRadians >= verticalLimit ||
				minPitchRadians >= maxPitchRadians) {
				return false;
			}

			m_minPitch = minPitchRadians;
			m_maxPitch = maxPitchRadians;
			m_orbitPitch = std::clamp(
				m_orbitPitch,
				m_minPitch,
				m_maxPitch);
			return true;
		}

		void PlayerCamera::SetOcclusionAvoidanceEnabled(bool enabled) noexcept
		{
			m_isOcclusionAvoidanceEnabled = enabled;
			if (!enabled) {
				// 無効化した時点で希望距離へ戻し、寄ったままにしない。
				m_currentDistance = GetDesiredDistance();
				m_allowedDistance = m_currentDistance;
			}
		}

		void PlayerCamera::SetAimView(float distance, float shoulderOffset, float blendSeconds) noexcept
		{
			if (std::isfinite(distance) && distance > MinFollowDistance &&
				std::isfinite(shoulderOffset) && shoulderOffset >= 0.0f &&
				std::isfinite(blendSeconds) && blendSeconds >= 0.0f) {
				m_aimDistance = distance;
				m_aimShoulderOffset = shoulderOffset;
				m_aimBlendSeconds = blendSeconds;
			}
		}

		void PlayerCamera::SetViewAngles(float yaw, float pitch) noexcept
		{
			if (!std::isfinite(yaw) || !std::isfinite(pitch)) {
				return;
			}
			// 視線のYawがyawになるよう、カメラを反対側（軌道角）へ置く。
			m_orbitYaw = DirectX::XMScalarModAngle(-yaw);
			m_orbitPitch = std::clamp(pitch, m_minPitch, m_maxPitch);
		}

		Engine::Vector3 PlayerCamera::GetViewPosition() const noexcept
		{
			return m_cameraTransform ? m_cameraTransform->GetPosition() : Engine::Vector3::Zero;
		}

		void PlayerCamera::SetShoulderSide(float side) noexcept
		{
			m_shoulderSideTarget = side < 0.0f ? -1.0f : 1.0f;
		}

		void PlayerCamera::ToggleShoulderSide() noexcept
		{
			m_shoulderSideTarget = -m_shoulderSideTarget;
			m_preferredShoulderSide = m_shoulderSideTarget;
		}

		void PlayerCamera::SetShoulderSwitchSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds >= 0.0f) {
				m_shoulderSwitchSeconds = seconds;
			}
		}

		void PlayerCamera::SetShoulderOffset(float offset) noexcept
		{
			if (std::isfinite(offset) && offset >= 0.0f) {
				m_shoulderOffset = offset;
			}
		}

		float PlayerCamera::GetDesiredDistance() const noexcept
		{
			return m_orbitDistance + (m_aimDistance - m_orbitDistance) * m_aimBlend;
		}

		float PlayerCamera::CalculateShoulderOffset(
			const Engine::Vector3& baseLookAt,
			const Engine::Vector3& right)
		{
			// ふだんの量から、構えの寄り具合で構えの量へ増やし、寄せる側（右は正、左は負）へずらす。
			// 側を移っている途中は、その分だけ小さくなる。
			const float amount = m_shoulderOffset + (m_aimShoulderOffset - m_shoulderOffset) * m_aimBlend;
			const float offset = amount * std::abs(m_shoulderSide);
			if (offset <= 0.0f || !IsFiniteVector(baseLookAt)) {
				return 0.0f;
			}
			const float sign = m_shoulderSide < 0.0f ? -1.0f : 1.0f;
			// ずらす側に壁が近ければ、注視点が壁へ入らないよう手前で止める。
			Engine::Collision::RaycastHit hit;
			if (Engine::Manager::ColliderManager::Instance().Raycast(
				baseLookAt, right * sign, offset + OcclusionMargin, OcclusionQueryMask, hit)) {
				return sign * std::clamp(hit.Distance - OcclusionMargin, 0.0f, offset);
			}
			return sign * offset;
		}

		void PlayerCamera::ResolveCameraTransform()
		{
			Engine::GameObject* owner = GetOwner();
			m_cameraTransform = owner
				? owner->GetComponent<Engine::Component::Transform>()
				: nullptr;
		}

		void PlayerCamera::RecalculateOrbitFromOffsets() noexcept
		{
			// Playerローカルの初期オフセットを、世界空間の球面座標へ変換する。
			const Engine::Vector3 orbitOffset =
				m_followOffset - m_lookAtOffset;
			const float distanceSquared = orbitOffset.LengthSquared();
			if (distanceSquared <= OrbitDistanceEpsilon * OrbitDistanceEpsilon) {
				m_orbitYaw = 0.0f;
				m_orbitPitch = 0.0f;
				m_orbitDistance = 0.0f;
				m_currentDistance = 0.0f;
				m_allowedDistance = 0.0f;
				return;
			}

			m_orbitDistance = std::sqrt(distanceSquared);
			// 希望距離が変わった時点では遮蔽が不明なため、まず希望距離から始める。
			m_currentDistance = m_orbitDistance;
			m_allowedDistance = m_orbitDistance;
			const float horizontalDistance = std::sqrt(
				orbitOffset.x * orbitOffset.x +
				orbitOffset.z * orbitOffset.z);

			// yaw=0ではカメラを-Z側へ配置する。
			// カメラ位置の軌道角は視線Yawと符号が逆になる。
			const float localOrbitYaw =
				std::atan2(orbitOffset.x, -orbitOffset.z);
			m_orbitYaw = DirectX::XMScalarModAngle(
				localOrbitYaw - GetTargetYaw(m_target));
			m_orbitPitch = std::clamp(
				std::atan2(orbitOffset.y, horizontalDistance),
				m_minPitch,
				m_maxPitch);
		}

		bool PlayerCamera::ApplyFollowTransform(
			float deltaTime,
			bool resolveOcclusion,
			bool allowExtend)
		{
			if (!m_target || !m_cameraTransform ||
				m_target == m_cameraTransform) {
				return false;
			}

			// 距離を掛ける前の単位方向にしておき、壁で距離を詰めても向きを変えない。
			const float cosPitch = std::cos(m_orbitPitch);
			const Engine::Vector3 orbitDirection(
				cosPitch * std::sin(m_orbitYaw),
				std::sin(m_orbitPitch),
				-cosPitch * std::cos(m_orbitYaw));
			const Engine::Quaternion targetRotation = m_target->GetRotation();
			const Engine::Vector3 rotatedLookAtOffset =
				Engine::Vector3::Transform(m_lookAtOffset, targetRotation);
			Engine::Vector3 worldLookAt =
				m_target->GetPosition() + rotatedLookAtOffset;
			// 注視点を画面の横（カメラの右方向。左の時は逆）へずらし、主人公を画面の反対の側へ寄せる。構え中は、ずらす量が増える。
			{
				const Engine::Vector3 right(std::cos(m_orbitYaw), 0.0f, std::sin(m_orbitYaw));
				worldLookAt += right * CalculateShoulderOffset(worldLookAt, right);
			}

			if (resolveOcclusion) {
				m_allowedDistance = CalculateUnoccludedDistance(
					worldLookAt,
					orbitDirection,
					GetDesiredDistance());
				if (allowExtend) {
					AdvanceCurrentDistance(m_allowedDistance, deltaTime);
				}
				else if (std::isfinite(m_allowedDistance)) {
					m_currentDistance = (std::min)(m_currentDistance, m_allowedDistance);
				}
			}

			// Playerが旋回しても、世界基準の軌道ベクトルには回転を重ねない。
			m_cameraTransform->SetPosition(
				worldLookAt + orbitDirection * m_currentDistance);
			SetLookAt(worldLookAt);
			m_hasReportedMissingTarget = false;
			return true;
		}

		float PlayerCamera::CalculateUnoccludedDistance(
			const Engine::Vector3& worldLookAt,
			const Engine::Vector3& orbitDirection,
			float desiredDistance)
		{
			// 距離がほぼ0の設定では詰める余地がなく、clampの下限が上限を超えてしまう。
			if (!m_isOcclusionAvoidanceEnabled ||
				desiredDistance <= MinFollowDistance ||
				!IsFiniteVector(worldLookAt) ||
				!IsFiniteVector(orbitDirection)) {
				return desiredDistance;
			}

			// 希望距離より余白ぶん先まで調べ、すぐ後ろに壁がある場合も余白を確保する。
			// Playerは対象レイヤーに含めないため、自身のColliderを除外する指定は不要。
			Engine::Collision::RaycastHit hit;
			if (!Engine::Manager::ColliderManager::Instance().Raycast(
				worldLookAt,
				orbitDirection,
				desiredDistance + OcclusionMargin,
				OcclusionQueryMask,
				hit)) {
				return desiredDistance;
			}

			// 余白を引いた距離を基本にしつつ、壁が近すぎて余白を取れない場合は
			// ヒット距離自体を上限にして、カメラが壁の向こう側へ出ないようにする。
			const float marginDistance =
				hit.Distance - OcclusionMargin;
			const float closeDistance = (std::min)(
				PreferredMinDistance,
				hit.Distance * OccludedDistanceRatio);
			return std::clamp(
				(std::max)(marginDistance, closeDistance),
				MinFollowDistance,
				desiredDistance);
		}

		void PlayerCamera::AdvanceCurrentDistance(
			float allowedDistance,
			float deltaTime) noexcept
		{
			if (!std::isfinite(allowedDistance)) {
				return;
			}

			// 寄る方向を補間すると、その数フレームだけ壁の向こう側が見えてしまう。
			if (allowedDistance <= m_currentDistance ||
				!std::isfinite(deltaTime) ||
				deltaTime <= 0.0f) {
				m_currentDistance = allowedDistance;
				return;
			}

			// 離れる方向だけ速度を制限し、壁際を離れた瞬間のカメラの飛び出しを抑える。
			m_currentDistance = (std::min)(
				allowedDistance,
				m_currentDistance + DistanceExtendSpeed * deltaTime);
		}

		void PlayerCamera::ReportMissingTarget()
		{
			if (m_hasReportedMissingTarget) {
				return;
			}

			Engine::LogError("PlayerCameraに有効な追従対象Transformが設定されていません。");
			m_hasReportedMissingTarget = true;
		}

		void PlayerCamera::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			Engine::Component::CameraController::Reflect(visitor);
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			Engine::Vector3 followOffset = m_followOffset;
			if (visitor.Vec3("followOffset", "カメラの位置（主人公から）", followOffset)) {
				SetFollowOffset(followOffset);
			}
			Engine::Vector3 lookAtOffset = m_lookAtOffset;
			if (visitor.Vec3("lookAtOffset", "見る位置（主人公から）", lookAtOffset)) {
				SetLookAtOffset(lookAtOffset);
			}
			Engine::Editor::ReflectAngle(visitor, "mouseSensitivity", "マウス感度（度/カウント）", m_mouseSensitivity, 0.01f, 1.0f, [this](float value) { SetMouseSensitivity(value); });
			float minPitch = m_minPitch;
			float maxPitch = m_maxPitch;
			bool pitchChanged = visitor.Angle("minPitch", "上下角の下限", minPitch, -89.0f, 0.0f);
			pitchChanged |= visitor.Angle("maxPitch", "上下角の上限", maxPitch, 0.0f, 89.0f);
			if (pitchChanged) {
				SetPitchLimits(minPitch, maxPitch);
			}
			bool isAvoidanceEnabled = m_isOcclusionAvoidanceEnabled;
			if (visitor.Bool("occlusionAvoidance", "壁回避を有効", isAvoidanceEnabled)) {
				SetOcclusionAvoidanceEnabled(isAvoidanceEnabled);
			}
			// 構えていない時の、肩越しの寄せ方。0で主人公が画面の中央に来る。
			Engine::Editor::ReflectFloat(visitor, "shoulderOffset", "ふだん横へずらす量", m_shoulderOffset, { 0.0f, 60.0f, "%.1f" }, [this](float value) { SetShoulderOffset(value); });
			Engine::Editor::ReflectFloat(visitor, "shoulderSwitchSeconds", "寄せる側を替える秒数", m_shoulderSwitchSeconds, { 0.0f, 1.0f, "%.2f" }, [this](float value) { SetShoulderSwitchSeconds(value); });
			float aimDistance = m_aimDistance;
			float aimShoulderOffset = m_aimShoulderOffset;
			float aimBlendSeconds = m_aimBlendSeconds;
			bool aimChanged = visitor.Float("aimDistance", "構えの距離", aimDistance, { 10.0f, 200.0f, "%.1f" });
			aimChanged |= visitor.Float("aimShoulderOffset", "構えで横へずらす量", aimShoulderOffset, { 0.0f, 100.0f, "%.1f" });
			aimChanged |= visitor.Float("aimBlendSeconds", "構えの切り替え秒数", aimBlendSeconds, { 0.0f, 1.0f, "%.2f" });
			if (aimChanged) {
				SetAimView(aimDistance, aimShoulderOffset, aimBlendSeconds);
			}
		}
	} // namespace Component
} // namespace Game
