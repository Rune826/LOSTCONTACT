//! @file PlayerCamera.cpp
//! @brief PlayerCameraコンポーネントの実装

#include "PlayerCamera.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "../CharacterFigure/CharacterFigure.h"
#include "../PlayerController/PlayerController.h"
#include "../../Core/UserSettings/UserSettings.h"
#include "../../../Engine/Component/Collider/Collider.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../../Engine/Utility/DebugUI/DebugUI.h"
#include "../../../Engine/Utility/ImGuiSystem/ImGuiSystem.h"
#include "../../../Engine/Utility/Easing.h"

namespace Game {
	namespace Component {
		// 現在のシーンで有効なPlayerCamera。複数同時に有効化できない。
		PlayerCamera* PlayerCamera::s_activeCamera = nullptr;
		bool PlayerCamera::s_shouldRelockMouse = false;

		namespace {
			//! 長さ・距離を0とみなす値（2乗の比較にも使う）。
			constexpr float OrbitDistanceEpsilon = 1.0e-6f;
			//! 上下角の可動範囲を、真上・真下（±90度）から離しておく量（ラジアン）。
			constexpr float PitchLimitMargin = 1.0e-4f;

			//! 壁面から残す余白。
			//! @detail 壁パネルの厚み（FBX20×KitScale0.75＝15）と同じ値にし、角をかすめる場合でも板1枚ぶんの猶予を確保する。
			constexpr float OcclusionMargin = 15.0f;
			//! 通常はこれより寄らない。通路幅150の中でPlayerモデル全体が映る距離。
			constexpr float PreferredMinDistance = 20.0f;
			//! 余白を取れないほど壁が近いとき、ヒット距離のうちカメラを置ける割合。
			constexpr float OccludedDistanceRatio = 0.8f;
			//! 追従距離の下限。
			//! @detail 距離0ではGetForwardが既定方向へ退避して視線が壊れるため。
			constexpr float MinFollowDistance = 2.0f;
			//! 壁を避けて寄る時に、距離や横のずれを滑らかに移す秒数（だいたい追いつくまで）。
			//! @detail 寄る方は素早く（壁の手前の余白の中で収まるように）。
			constexpr float WallCloseSmoothSeconds = 0.06f;
			//! 壁から離れる時に、距離や横のずれを滑らかに移す秒数（だいたい追いつくまで）。
			//! @detail 離れる方はゆっくり（急に引いて酔わないように）。
			constexpr float WallExtendSmoothSeconds = 0.22f;
			//! 滑らかに寄っている途中でも、壁の手前に必ず残す余白（これより壁へ近づけない＝壁の向こうは映さない）。
			constexpr float WallHardMargin = 4.0f;
			//! 追う位置が、Playerからこれより離れたら（置き直し・隠れ場所の出入り）、滑らかに追わずに一瞬で合わせる。
			//! @detail 走り（毎秒240）で追従が遅れる量（240 × 均す秒数）より、十分に大きい値。
			constexpr float FollowSnapDistance = 120.0f;
			//! 実際の値が希望の値に「着いている」とみなす差。
			constexpr float AtDesiredEpsilon = 0.01f;
			//! 実際の角度が目標の角度に着いたとみなす差（ラジアン）。これより近ければ、ぴったり合わせる。
			constexpr float ViewAngleEpsilon = 1.0e-5f;
			//! ゆっくり移している寄せる側（-1〜+1）が、向かう先に着いたとみなす差。これより近ければ、ぴったり合わせる。
			constexpr float ShoulderSideEpsilon = 0.005f;

			//! 遮蔽として扱うレイヤー。壁・柱・門に加え、床と天井も対象にする。
			constexpr Engine::LayerMask OcclusionQueryMask =
				Engine::LayerMask::FromLayers({
					Engine::CollisionLayer::Wall,
					Engine::CollisionLayer::Ground });

			//----------------------------------------------------------------------------
			//! ベクトルの成分が全部有限かを調べる。
			//! @param [in] value 調べるベクトル
			//! @retval true  x・y・zが全部有限
			//! @retval false どれかが無限大かNaN
			//----------------------------------------------------------------------------
			bool IsFiniteVector(const Engine::Vector3& value) noexcept
			{
				return std::isfinite(value.x) &&
					std::isfinite(value.y) &&
					std::isfinite(value.z);
			}

			//----------------------------------------------------------------------------
			//! Transformの論理的な正面（+Z）から、水平面上のYawを求める。
			//! @param [in] target 向きを読むTransform
			//! @return 水平面上のYaw（ラジアン。+Zを0、+Xへ回すと正）。targetが無い・正面が真上か真下の時は0
			//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 追従先のTransformを受け取って作る。
		//! @detail 初期のオフセットから、軌道角と希望距離をすぐに求めておく。
		//----------------------------------------------------------------------------
		PlayerCamera::PlayerCamera(
			Engine::Component::Transform* target) noexcept
			: m_target(target)
		{
			RecalculateOrbitFromOffsets();
		}

		//----------------------------------------------------------------------------
		//! 有効なPlayerCameraとして登録し、Playerの位置へ追従した状態から始める。
		//! @detail PlayerCameraは同時に1つだけ有効にできる。2つ目はエラーを出して止める（GameObjectには残る）。
		//! 前のカメラがマウスを捕まえていた時・RequestMouseLockOnNextInitを呼ばれた時は、マウスを捕まえ直す。
		//----------------------------------------------------------------------------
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
			// 作り直しの前にマウスを捕まえていた時（リトライ）と、タイトル画面から始めた時は、クリックしなくても視点を回せるよう捕まえる。
			// エディタを出している間（Debug）は、カーソルをエディタに使うので捕まえない。
			if (s_shouldRelockMouse) {
				s_shouldRelockMouse = false;
				if (!Engine::DebugUI::IsEditing()) {
					Engine::Manager::InputManager::Instance().SetMouseLocked(true);
				}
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

		//----------------------------------------------------------------------------
		//! 構えの寄り・寄せる側を進め、マウスの入力で目標の角度を動かし、Playerの更新より先に新しい角度で追従する。
		//! @detail 壁の判定はここでは行わず、押し戻し後のLateUpdateで1度だけ行う。
		//! 有効なPlayerCameraでなければ何もしない。
		//----------------------------------------------------------------------------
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
				if (m_isShoulderSwitchSoft) {
					// カバーが替えた時：ばねで引くように、ゆっくり移る。移る途中で向かう先がまた変わっても（左右へ続けて向きを変えた時）、
					// 速さがつながるので、視点が急に折り返さない。
					m_shoulderSide = Engine::Easing::SmoothDamp(
						m_shoulderSide, m_shoulderSideTarget, m_shoulderSideVelocity, m_autoShoulderSwitchSeconds, deltaTime);
					if (std::abs(m_shoulderSideTarget - m_shoulderSide) <= ShoulderSideEpsilon) {
						m_shoulderSide = m_shoulderSideTarget;
						m_shoulderSideVelocity = 0.0f;
						m_isShoulderSwitchSoft = false;
					}
				}
				else {
					// Fキーで替えた時：右から左（-1〜+1）までを、決めた秒数で移る。0秒なら一瞬で替える。
					const float sideStep = m_shoulderSwitchSeconds > 0.0f ? 2.0f * deltaTime / m_shoulderSwitchSeconds : 2.0f;
					m_shoulderSide = m_shoulderSide < m_shoulderSideTarget
						? (std::min)(m_shoulderSideTarget, m_shoulderSide + sideStep)
						: (std::max)(m_shoulderSideTarget, m_shoulderSide - sideStep);
				}
				m_aimBlend = m_isAiming
					? (std::min)(1.0f, m_aimBlend + step)
					: (std::max)(0.0f, m_aimBlend - step);
			}

			auto& input = Engine::Manager::InputManager::Instance();

			// Escはゲーム中の設定画面（PauseMenu）が受け持つ。開くとマウスの取り込みを解き、閉じると戻す。
			if (!m_isLookEnabled) {
				// 見回しを止めている間（結果のメニューを出している間）は、マウスを取り込まず、角度の目標も動かさない。
			}
			else if (!input.IsMouseLocked()) {
				// デバッグUIを操作するクリックでは、ゲーム側へマウスを取り込まない。
				if (input.IsMouseTriggered(
					Engine::Manager::InputManager::MouseButton::LEFT) &&
					!Engine::ImGuiSystem::WantsMouseInput()) {
					input.SetMouseLocked(true);
				}
			}
			else {
				// F：肩越しに寄せる側を、左右で替える。
				if (input.IsKeyTriggered(DIK_F)) {
					ToggleShoulderSide();
				}
				// 遊ぶ人の設定（マウス感度の倍率・上下反転）は、調整値の感度に重ねる。調整値そのものは変えない。
				const UserSettingsData& userSettings = UserSettings::Instance().Get();
				const float userSensitivity = userSettings.MouseSensitivity;
				const float deltaX = static_cast<float>(input.GetMouseDeltaX()) * userSensitivity;
				const float deltaY = static_cast<float>(input.GetMouseDeltaY()) * userSensitivity *
					(userSettings.InvertMouseY ? -1.0f : 1.0f);

				// マウスは「目標の角度」を動かす。実際の角度は、下で滑らかに追わせる。
				// カメラは注視点の反対側へ動くため、右入力では軌道角を減らす。
				m_targetYaw = DirectX::XMScalarModAngle(
					m_targetYaw - deltaX * m_mouseSensitivity);

				// マウスを上へ動かすとカメラが注視点より下へ回り、視線は上を向く。
				m_targetPitch += deltaY * m_mouseSensitivity;
			}
			// 構え中は、構えた上半身が曲がる範囲までに止める（企画書「麻酔銃（初版の値）」の「上下」）。
			// 範囲の外で構え始めた時も、ここで目標を範囲へ戻すので、実際の角度は滑らかに範囲へ入る。
			float minPitch = m_minPitch;
			float maxPitch = m_maxPitch;
			GetPitchRange(minPitch, maxPitch);
			m_targetPitch = std::clamp(m_targetPitch, minPitch, maxPitch);
			AdvanceViewAngles(deltaTime);

			if (!m_cameraTransform) {
				ResolveCameraTransform();
			}

			// Player更新より先に最新の旋回角を反映し、移動方向の1フレーム遅れを防ぐ。
			// 壁の判定は押し戻し後のLateUpdateで一度だけ行い、同じフレームで二重に詰めない。
			if (!ApplyFollowTransform(deltaTime, false)) {
				ReportMissingTarget();
			}

			Engine::Component::CameraController::Update(deltaTime);
		}

		//----------------------------------------------------------------------------
		//! 押し戻し後のPlayerの位置へ追従し直し、壁の遮蔽を解いて、同じフレームのカメラ行列を作り直す。
		//! @detail 有効なPlayerCameraでなければ何もしない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 同じフレームで追従対象を動かした後の位置へ追従し直し、壁の遮蔽も解き直す。
		//! @detail このカメラのLateUpdateより後に、同じフレームで追従対象を動かした時（カバーで位置を直した時など）に呼ぶ。
		//! 壁から離れる向きへは、このフレームでは進めない。有効なPlayerCameraでなければ何もしない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 有効なPlayerCameraの時だけ、基底のDrawでカメラを描画先へ渡す。
		//----------------------------------------------------------------------------
		void PlayerCamera::Draw()
		{
			// 現在のシーンで有効なPlayerCameraでなければ、描画処理を行わない。
			if (s_activeCamera != this) {
				return;
			}
			Engine::Component::CameraController::Draw();
		}

		//----------------------------------------------------------------------------
		//! 有効なPlayerCameraの登録を外し、マウスの捕まえを解いて、参照と途中の状態を捨てる。
		//! @detail マウスを捕まえていたかは覚えておき、次に作られたカメラが捕まえ直す。
		//! 重複して止めたカメラ（登録していない物）は何もしない。
		//----------------------------------------------------------------------------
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
			m_posture = nullptr;
			m_aimPitchSource = nullptr;
			m_hasPostureLevel = false;
			m_cameraTransform = nullptr;
			m_hasReportedMissingTarget = false;
			ResetDistance(m_orbitDistance);
			m_isAiming = false;
			m_aimBlend = 0.0f;
			m_isLookEnabled = true;
			m_hasFollowPosition = false;
			m_lateralOffset = 0.0f;
			m_lateralVelocity = 0.0f;
			m_previousLateralDesired = 0.0f;
			m_isShoulderSwitchSoft = false;
			m_shoulderSideVelocity = 0.0f;
			SetFieldOfViewOverride(0.0f);
			Engine::Component::CameraController::Uninit();
		}

		//----------------------------------------------------------------------------
		//! 追従するターゲットを設定する。
		//! @detail 新しいターゲットの向きから軌道角を求め直し、追従先が無いエラーを出し直せるようにする。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetTarget(
			Engine::Component::Transform* target) noexcept
		{
			m_target = target;
			RecalculateOrbitFromOffsets();
			m_hasReportedMissingTarget = false;
		}

		//----------------------------------------------------------------------------
		//! Playerのローカル座標で、初期のカメラ位置を設定する。
		//! @detail 軌道角と希望距離を、今のPlayerの向きから求め直す。設定後の水平旋回角は世界空間で維持する。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetFollowOffset(
			const Engine::Vector3& offset) noexcept
		{
			m_followOffset = offset;
			RecalculateOrbitFromOffsets();
		}

		//----------------------------------------------------------------------------
		//! Playerのローカル座標で、カメラが見る位置のずれを設定する。
		//! @detail 軌道角と希望距離を、今のPlayerの向きから求め直す。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetLookAtOffset(
			const Engine::Vector3& offset) noexcept
		{
			m_lookAtOffset = offset;
			RecalculateOrbitFromOffsets();
		}

		//----------------------------------------------------------------------------
		//! マウス移動量1カウントあたりの回転量をラジアンで設定する。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetMouseSensitivity(float radiansPerCount) noexcept
		{
			if (std::isfinite(radiansPerCount) && radiansPerCount >= 0.0f) {
				m_mouseSensitivity = radiansPerCount;
			}
		}

		//----------------------------------------------------------------------------
		//! 上下角の可動範囲をラジアンで設定する。
		//! @detail 範囲は真上・真下から少し離す（PitchLimitMargin）。設定したら、今の角度と目標の角度も範囲へ収める。
		//----------------------------------------------------------------------------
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
			m_targetPitch = std::clamp(m_targetPitch, m_minPitch, m_maxPitch);
			return true;
		}

		//----------------------------------------------------------------------------
		//! 壁の遮蔽を避けるかを設定する。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetOcclusionAvoidanceEnabled(bool enabled) noexcept
		{
			m_isOcclusionAvoidanceEnabled = enabled;
			if (!enabled) {
				// 無効化した時点で希望距離へ戻し、寄ったままにしない。
				ResetDistance(GetDesiredDistance());
			}
		}

		//----------------------------------------------------------------------------
		//! カメラの距離を決め直す（滑らかに移している途中の状態も捨てる）。
		//! @detail 実際の距離・壁を避けて置ける距離・直前の希望距離を、どれもdistanceにそろえる。
		//----------------------------------------------------------------------------
		void PlayerCamera::ResetDistance(float distance) noexcept
		{
			m_currentDistance = distance;
			m_allowedDistance = distance;
			m_distanceVelocity = 0.0f;
			m_previousDesiredDistance = distance;
		}

		//----------------------------------------------------------------------------
		//! 視点の回転を均す秒数を設定する。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetLookSmoothSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds >= 0.0f) {
				m_lookSmoothSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! Playerの位置を追うのを均す秒数を設定する。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetFollowSmoothSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds >= 0.0f) {
				m_followSmoothSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! マウスの代わりに、視点を回す量を目標の角度へ足す。実際の角度は滑らかに追う。
		//! @detail 上下は、今の上下角の範囲（構え中は構えた上半身が曲がる範囲との重なり）へ収める。有限でない量は無視する。
		//----------------------------------------------------------------------------
		void PlayerCamera::AddLookInput(float yaw, float pitch) noexcept
		{
			if (!std::isfinite(yaw) || !std::isfinite(pitch)) {
				return;
			}
			// マウスと同じ向き：右へ回すと、軌道角は減る。上を向くと、軌道の上下角は増える。
			m_targetYaw = DirectX::XMScalarModAngle(m_targetYaw - yaw);
			float minPitch = m_minPitch;
			float maxPitch = m_maxPitch;
			GetPitchRange(minPitch, maxPitch);
			m_targetPitch = std::clamp(m_targetPitch + pitch, minPitch, maxPitch);
		}

		//----------------------------------------------------------------------------
		//! 今の上下角の範囲（軌道の角度）を求める。
		//! @detail ふだんはm_minPitch〜m_maxPitch。構え中は、構えた上半身が曲がる範囲との重なり。
		//! 構えた上半身の見た目が無い・範囲が正しくない時は、ふだんの範囲のまま。
		//----------------------------------------------------------------------------
		void PlayerCamera::GetPitchRange(float& outMin, float& outMax) const noexcept
		{
			outMin = m_minPitch;
			outMax = m_maxPitch;
			if (!m_isAiming || !m_aimPitchSource) {
				return;
			}
			const float limit = m_aimPitchSource->GetAimViewPitchLimit();
			if (!(limit >= 0.0f) || !std::isfinite(limit)) {
				return;
			}
			// 軌道の上下角は、視線の上下と逆向き（カメラが上へ回ると、視線は下を向く）だが、範囲は上下で同じなので、そのまま重ねる。
			outMin = std::clamp(-limit, m_minPitch, m_maxPitch);
			outMax = std::clamp(limit, m_minPitch, m_maxPitch);
		}

		//----------------------------------------------------------------------------
		//! 実際の角度を、目標の角度へ滑らかに近づける。
		//! @detail 均す秒数が0の時・差が十分に小さい時は、目標の角度へぴったり合わせる。
		//----------------------------------------------------------------------------
		void PlayerCamera::AdvanceViewAngles(float deltaTime) noexcept
		{
			// 残りの差の、一定の割合ずつ近づける（動かし始めは緩やかに速くなり、止めると緩やかに止まる）。
			const float ratio = Engine::Easing::ApproachRatio(std::isfinite(deltaTime) ? deltaTime : 0.0f, m_lookSmoothSeconds);
			// 左右は一周してつながるので、近い方の回り方で差を取る。
			const float yawDifference = DirectX::XMScalarModAngle(m_targetYaw - m_orbitYaw);
			const float pitchDifference = m_targetPitch - m_orbitPitch;
			if (ratio >= 1.0f || (std::abs(yawDifference) <= ViewAngleEpsilon && std::abs(pitchDifference) <= ViewAngleEpsilon)) {
				m_orbitYaw = m_targetYaw;
				m_orbitPitch = m_targetPitch;
				return;
			}
			m_orbitYaw = DirectX::XMScalarModAngle(m_orbitYaw + yawDifference * ratio);
			m_orbitPitch = std::clamp(m_orbitPitch + pitchDifference * ratio, m_minPitch, m_maxPitch);
		}

		//----------------------------------------------------------------------------
		//! 構えの時の、見る高さと画角を設定する。
		//! @detail 有限でない値と、画角が0以下か180度以上の時は何もしない。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetAimFraming(float lookAtHeight, float fieldOfView) noexcept
		{
			if (std::isfinite(lookAtHeight) && std::isfinite(fieldOfView) &&
				fieldOfView > 0.0f && fieldOfView < Engine::PI) {
				m_aimLookAtHeight = lookAtHeight;
				m_aimFieldOfView = fieldOfView;
			}
		}

		//----------------------------------------------------------------------------
		//! 姿勢ごとの見る高さ（Playerの足元から）を設定する。
		//! @detail どれかが有限でなければ何もしない。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetPostureLookAtHeights(float crouch, float prone, float crouchAim) noexcept
		{
			if (std::isfinite(crouch) && std::isfinite(prone) && std::isfinite(crouchAim)) {
				m_crouchLookAtHeight = crouch;
				m_proneLookAtHeight = prone;
				m_crouchAimLookAtHeight = crouchAim;
			}
		}

		//----------------------------------------------------------------------------
		//! 立ちからしゃがむ・しゃがみから立つ時に、見る高さを移す秒数を設定する。
		//! @detail 負か有限でなければ何もしない。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetCrouchHeightSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds >= 0.0f) {
				m_crouchHeightSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! しゃがんで構えたまま歩く間の見る高さと、その上げ下げの秒数を設定する。
		//! @detail 構えていない時のしゃがみ歩きの高さは変えない（しゃがみの高さのまま）。照準は画面の真ん中のまま。
		//! どれかが有限でない・秒数が負の時は何もしない。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetCrouchAimMoveLookAt(float height, float seconds, float lowerDelaySeconds) noexcept
		{
			if (std::isfinite(height) && std::isfinite(seconds) && seconds >= 0.0f &&
				std::isfinite(lowerDelaySeconds) && lowerDelaySeconds >= 0.0f) {
				m_crouchAimMoveLookAtHeight = height;
				m_crouchMoveHeightSeconds = seconds;
				m_crouchMoveLowerDelaySeconds = lowerDelaySeconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 姿勢の段階（立ち0・しゃがみ1・匍匐2）を、今の姿勢から1フレームぶん進める。
		//! @detail 立ち⇔しゃがみは、しゃがむ・立つ時に視点が上下する秒数で、始めと終わりを緩やかに移す（見た目のモーションと同じ曲線）。
		//! 伏せる・起きる途中は、移り始めた時の段階から行き先の段階へ、その進み具合で移す（体の動きに合わせる）。
		//! 姿勢を読むPlayerControllerが無ければ、立ちのままにする。
		//----------------------------------------------------------------------------
		void PlayerCamera::AdvancePostureLevel(float deltaTime) noexcept
		{
			if (!m_posture) {
				m_postureLevel = 0.0f;
				m_crouchMoveLevel = 0.0f;
				m_crouchMoveVelocity = 0.0f;
				m_hasPostureLevel = true;
				return;
			}
			const bool hasTime = std::isfinite(deltaTime) && deltaTime > 0.0f;
			AdvanceCrouchMoveLevel(hasTime ? deltaTime : 0.0f);
			using Transition = PlayerController::PostureTransition;
			const Transition transition = m_posture->GetPostureTransition();
			const int kind = static_cast<int>(transition);
			if (transition != Transition::None) {
				// 移り始めたフレームの段階から、行き先の段階へ、体の動き（操作側が決めた秒数）の進み具合で移す。
				// 立ちから長押しで伏せた時は、しゃがみかけの途中の高さから、そのまま下がる。
				if (kind != m_postureTransitionKind || !m_hasPostureLevel) {
					m_postureTransitionFromLevel = m_hasPostureLevel ? m_postureLevel : (transition == Transition::ToProne ? 1.0f : 2.0f);
				}
				const float toLevel = transition == Transition::ToProne ? 2.0f : (transition == Transition::ProneToCrouch ? 1.0f : 0.0f);
				const float progress = Engine::Easing::SmoothStep(m_posture->GetPostureTransitionProgress());
				m_postureLevel = m_postureTransitionFromLevel + (toLevel - m_postureTransitionFromLevel) * progress;
				// 起き終えた時に、しゃがみ具合が行き先から続くよう、そろえておく（立ち上がるなら0、それ以外は1）。
				const float crouch = transition == Transition::ProneToStand ? 0.0f : 1.0f;
				m_crouchLevel = m_crouchLevelFrom = m_crouchLevelTarget = crouch;
				m_crouchLevelElapsed = 0.0f;
			}
			else if (m_posture->IsProne()) {
				m_postureLevel = 2.0f;
				m_crouchLevel = m_crouchLevelFrom = m_crouchLevelTarget = 1.0f;
				m_crouchLevelElapsed = 0.0f;
			}
			else {
				// 立ち⇔しゃがみは、向かう先が変わったら今の値から移り始め、しゃがむ・立つ時に視点が上下する秒数で、始めと終わりを緩やかに移す
				// （見た目のモーションの切り替えと同じ曲線。途中で切り替え直しても、その時の高さから移る）。
				const float target = m_posture->IsCrouching() ? 1.0f : 0.0f;
				if (!m_hasPostureLevel || !hasTime) {
					if (!m_hasPostureLevel) {
						m_crouchLevel = m_crouchLevelFrom = m_crouchLevelTarget = target;
						m_crouchLevelElapsed = 0.0f;
					}
				}
				else {
					if (target != m_crouchLevelTarget) {
						m_crouchLevelFrom = m_crouchLevel;
						m_crouchLevelTarget = target;
						m_crouchLevelElapsed = 0.0f;
					}
					m_crouchLevelElapsed += deltaTime;
					const float ratio = m_crouchHeightSeconds > 0.0f ? (std::min)(m_crouchLevelElapsed / m_crouchHeightSeconds, 1.0f) : 1.0f;
					m_crouchLevel = m_crouchLevelFrom + (m_crouchLevelTarget - m_crouchLevelFrom) * Engine::Easing::SmoothStep(ratio);
				}
				m_postureLevel = m_crouchLevel;
			}
			m_postureTransitionKind = kind;
			m_hasPostureLevel = true;
		}

		//----------------------------------------------------------------------------
		//! しゃがんで歩く間に、構えの視点を上げる具合を、1フレームぶん進める。
		//! @detail AdvancePostureLevelから、姿勢を読むPlayerControllerがある時だけ呼ぶ。
		//! 作った直後（段階がまだ無い時）は、向かう先へすぐ合わせる。
		//----------------------------------------------------------------------------
		void PlayerCamera::AdvanceCrouchMoveLevel(float deltaTime) noexcept
		{
			// しゃがんで歩いている間（伏せる・起きる途中を除く）は上げる。止まっても、少し待ってから下げ始める。
			using Transition = PlayerController::PostureTransition;
			const bool canRaise = m_posture->IsCrouching() && !m_posture->IsProne() &&
				m_posture->GetPostureTransition() == Transition::None;
			if (canRaise && m_posture->IsMoving()) {
				m_crouchMoveHold = m_crouchMoveLowerDelaySeconds;
			}
			else if (!canRaise) {
				m_crouchMoveHold = 0.0f;
			}
			else {
				m_crouchMoveHold = (std::max)(0.0f, m_crouchMoveHold - deltaTime);
			}
			const float target = canRaise && m_crouchMoveHold > 0.0f ? 1.0f : 0.0f;
			if (!m_hasPostureLevel || !(deltaTime > 0.0f)) {
				if (!m_hasPostureLevel) {
					m_crouchMoveLevel = target;
					m_crouchMoveVelocity = 0.0f;
				}
				return;
			}
			// ばねで移す（速さが途中で跳ばないので、上げ始め・下げ始め・向かう先が変わった時も、視点が急に動かない）。
			// ばねは秒数の約2倍で9割がた着くので、半分の秒数を渡す。
			m_crouchMoveLevel = std::clamp(Engine::Easing::SmoothDamp(
				m_crouchMoveLevel, target, m_crouchMoveVelocity, m_crouchMoveHeightSeconds * 0.5f, deltaTime), 0.0f, 1.0f);
		}

		//----------------------------------------------------------------------------
		//! 今の姿勢の段階と構えの寄り具合から、見る高さ（足元から）を求める。
		//! @detail 姿勢で決まるふだんの高さと、構えの高さを、aimEaseで混ぜる。
		//----------------------------------------------------------------------------
		float PlayerCamera::CalculateLookAtHeight(float aimEase) const noexcept
		{
			// 段階の間は、隣り合う姿勢の高さを直線でつなぐ（立ち0〜しゃがみ1〜匍匐2）。
			const float level = std::clamp(m_postureLevel, 0.0f, 2.0f);
			const float normal = level <= 1.0f
				? m_lookAtOffset.y + (m_crouchLookAtHeight - m_lookAtOffset.y) * level
				: m_crouchLookAtHeight + (m_proneLookAtHeight - m_crouchLookAtHeight) * (level - 1.0f);
			// 構えの高さは立ちとしゃがみの間だけで変わる（伏せている間は構えられない）。
			// しゃがんで構えたまま歩く間は、しゃがんで構えた高さを、歩く時の高さへ上げる（しゃがみ具合が深いほど効かせる。立って構えた時は効かない）。
			const float crouchWeight = (std::min)(level, 1.0f);
			const float aim = m_aimLookAtHeight + (m_crouchAimLookAtHeight - m_aimLookAtHeight) * crouchWeight +
				(m_crouchAimMoveLookAtHeight - m_crouchAimLookAtHeight) * m_crouchMoveLevel * crouchWeight;
			return normal + (aim - normal) * aimEase;
		}

		//----------------------------------------------------------------------------
		//! 構えの時の、注視点からの距離・注視点を横へずらす量・切り替えの秒数を設定する。
		//! @detail 距離が追従距離の下限（MinFollowDistance）以下・ずらす量か秒数が負・どれかが有限でない時は何もしない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 世界空間の軌道角を直接決める。
		//! @detail 自己検証で向きをそろえる時に使う。目標の角度も同じにするので、滑らかに追う途中を挟まない。
		//! 有限でない角度は無視する。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetViewAngles(float yaw, float pitch) noexcept
		{
			if (!std::isfinite(yaw) || !std::isfinite(pitch)) {
				return;
			}
			// 視線のYawがyawになるよう、カメラを反対側（軌道角）へ置く。目標の角度も同じにして、滑らかに追う途中を挟まない。
			m_orbitYaw = DirectX::XMScalarModAngle(-yaw);
			m_orbitPitch = std::clamp(pitch, m_minPitch, m_maxPitch);
			m_targetYaw = m_orbitYaw;
			m_targetPitch = m_orbitPitch;
		}

		//----------------------------------------------------------------------------
		//! カメラの位置（直前の追従後）を返す。
		//----------------------------------------------------------------------------
		Engine::Vector3 PlayerCamera::GetViewPosition() const noexcept
		{
			return m_cameraTransform ? m_cameraTransform->GetPosition() : Engine::Vector3::Zero;
		}

		//----------------------------------------------------------------------------
		//! 肩越しに寄せる側の、向かう先を変える。今の側からは、ゆっくり滑らかに移る。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetShoulderSide(float side) noexcept
		{
			const float target = side < 0.0f ? -1.0f : 1.0f;
			if (target != m_shoulderSideTarget) {
				// 向かう先が変わった時だけ、ゆっくりの移り方にする。同じ側を渡し直しただけなら、Fキーで移っている途中を遅くしない。
				m_shoulderSideTarget = target;
				m_isShoulderSwitchSoft = true;
			}
		}

		//----------------------------------------------------------------------------
		//! 寄せる側を反対へ替え、それをPlayerが選んだ側として覚える（Fキー）。
		//! @detail こちらは自分で押した切り替えなので、きびきび移る（秒数はSetShoulderSwitchSeconds）。
		//----------------------------------------------------------------------------
		void PlayerCamera::ToggleShoulderSide() noexcept
		{
			m_shoulderSideTarget = -m_shoulderSideTarget;
			m_preferredShoulderSide = m_shoulderSideTarget;
			m_isShoulderSwitchSoft = false;
			m_shoulderSideVelocity = 0.0f;
		}

		//----------------------------------------------------------------------------
		//! カバーが寄せる側を替えた時（SetShoulderSide）に、だいたい移り終えるまでの秒数を設定する。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetAutoShoulderSwitchSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds >= 0.0f) {
				m_autoShoulderSwitchSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 寄せる側を替えた時（Fキー）に、右から左までを移る秒数を設定する。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetShoulderSwitchSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds >= 0.0f) {
				m_shoulderSwitchSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 構えていない時に、注視点を横へずらす量を設定する。
		//----------------------------------------------------------------------------
		void PlayerCamera::SetShoulderOffset(float offset) noexcept
		{
			if (std::isfinite(offset) && offset >= 0.0f) {
				m_shoulderOffset = offset;
			}
		}

		//----------------------------------------------------------------------------
		//! 構えの寄り具合（0〜1）に、イーズイン・アウトを掛けた値を返す。
		//----------------------------------------------------------------------------
		float PlayerCamera::GetAimEase() const noexcept
		{
			return Engine::Easing::SmoothStep(m_aimBlend);
		}

		//----------------------------------------------------------------------------
		//! 構えの寄り具合を反映した希望距離を返す。
		//! @detail ふだんの希望距離から構えの距離へ、GetAimEaseの値で混ぜる。
		//----------------------------------------------------------------------------
		float PlayerCamera::GetDesiredDistance() const noexcept
		{
			return m_orbitDistance + (m_aimDistance - m_orbitDistance) * GetAimEase();
		}

		//----------------------------------------------------------------------------
		//! 壁に制限される値（カメラの距離・横へずらす量）を1フレームぶん進める。
		//! @detail 希望の値そのものの変化はそのまま写し、壁を避けた値へは、寄る向きは素早く、離れる向きはゆっくり、滑らかに移す。
		//! desiredかallowedが有限でなければ何もしない。
		//----------------------------------------------------------------------------
		void PlayerCamera::AdvanceWallLimited(
			float& current, float& velocity, float& previousDesired,
			float desired, float allowed, float hardLimit,
			float deltaTime, bool allowExtend) noexcept
		{
			if (!std::isfinite(desired) || !std::isfinite(allowed)) {
				return;
			}
			if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				// 時間が進まない呼び出し。作った直後は一瞬で合わせ、同じフレームの2回目は詰めるだけ（離れる向きへは進めない）。
				current = allowExtend ? allowed : (std::min)(current, allowed);
				velocity = 0.0f;
				previousDesired = desired;
				return;
			}
			// 希望の値そのものの変化は、そのまま写す（二重に遅らせない）。壁に制限されていた時は、希望が下回った分だけ下げる。
			const bool wasAtDesired = current >= previousDesired - AtDesiredEpsilon;
			current = wasAtDesired ? desired : (std::min)(current, desired);
			previousDesired = desired;
			if (allowed < current) {
				// 壁へ寄る向き：素早く滑らかに。寄るのを滑らかにする数フレームの間も、壁の手前は越えない。
				current = Engine::Easing::SmoothDamp(current, allowed, velocity, WallCloseSmoothSeconds, deltaTime);
				const float limit = (std::max)(allowed, hardLimit);
				if (current > limit) {
					current = limit;
					velocity = (std::min)(velocity, 0.0f);
				}
			}
			else if (allowed > current) {
				// 壁から離れる向き：ゆっくり滑らかに。
				if (allowExtend) {
					current = Engine::Easing::SmoothDamp(current, allowed, velocity, WallExtendSmoothSeconds, deltaTime);
				}
			}
			else {
				velocity = 0.0f;
			}
		}

		//----------------------------------------------------------------------------
		//! 肩越しに注視点を横へずらす量を求める。
		//! @detail 構えの寄り具合で、ふだんの量から構えの量へ増やす。
		//! ずらす側に壁が近ければ壁の手前までにする（壁の判定と、滑らかに移すのは、1フレームに1回＝advanceがtrueの時だけ）。
		//! 注視点が有限でなければ0を返す。
		//----------------------------------------------------------------------------
		float PlayerCamera::CalculateShoulderOffset(
			const Engine::Vector3& baseLookAt,
			const Engine::Vector3& right,
			float deltaTime,
			bool advance,
			bool allowExtend)
		{
			// ふだんの量から、構えの寄り具合で構えの量へ増やし、寄せる側（右は正、左は負）へずらす。
			// 側を移っている途中は、その分だけ小さくなる。寄り具合にも、側の移り方にも、イーズイン・アウトを掛ける。
			const float amount = m_shoulderOffset + (m_aimShoulderOffset - m_shoulderOffset) * GetAimEase();
			const float side = 2.0f * Engine::Easing::SmoothStep((m_shoulderSide + 1.0f) * 0.5f) - 1.0f;
			const float desired = amount * std::abs(side);
			if (!IsFiniteVector(baseLookAt)) {
				return 0.0f;
			}
			const float sign = side < 0.0f ? -1.0f : 1.0f;
			if (advance) {
				// ずらす側に壁が近ければ、注視点が壁へ入らないよう手前で止める。
				float allowed = desired;
				float hardLimit = (std::numeric_limits<float>::infinity)();
				Engine::Collision::RaycastHit hit;
				if (desired > 0.0f && Engine::Manager::ColliderManager::Instance().Raycast(
					baseLookAt, right * sign, desired + OcclusionMargin, OcclusionQueryMask, hit)) {
					allowed = std::clamp(hit.Distance - OcclusionMargin, 0.0f, desired);
					hardLimit = (std::max)(0.0f, hit.Distance - WallHardMargin);
				}
				AdvanceWallLimited(m_lateralOffset, m_lateralVelocity, m_previousLateralDesired,
					desired, allowed, hardLimit, deltaTime, allowExtend);
			}
			return sign * std::clamp(m_lateralOffset, 0.0f, desired);
		}

		//----------------------------------------------------------------------------
		//! 自身のGameObjectのTransform（カメラの位置）を探して覚える。
		//----------------------------------------------------------------------------
		void PlayerCamera::ResolveCameraTransform()
		{
			Engine::GameObject* owner = GetOwner();
			m_cameraTransform = owner
				? owner->GetComponent<Engine::Component::Transform>()
				: nullptr;
		}

		//----------------------------------------------------------------------------
		//! Playerローカルの初期オフセットから、世界空間の軌道角と希望距離を求め直す。
		//! @detail 目標の角度も同じにし、カメラの距離は希望距離から始め直す。
		//! カメラ位置と見る位置が重なっている時は、角度も距離も0にする。
		//----------------------------------------------------------------------------
		void PlayerCamera::RecalculateOrbitFromOffsets() noexcept
		{
			// Playerローカルの初期オフセットを、世界空間の球面座標へ変換する。
			const Engine::Vector3 orbitOffset =
				m_followOffset - m_lookAtOffset;
			const float distanceSquared = orbitOffset.LengthSquared();
			if (distanceSquared <= OrbitDistanceEpsilon * OrbitDistanceEpsilon) {
				m_orbitYaw = 0.0f;
				m_orbitPitch = 0.0f;
				m_targetYaw = 0.0f;
				m_targetPitch = 0.0f;
				m_orbitDistance = 0.0f;
				ResetDistance(0.0f);
				return;
			}

			m_orbitDistance = std::sqrt(distanceSquared);
			// 希望距離が変わった時点では遮蔽が不明なため、まず希望距離から始める。
			ResetDistance(m_orbitDistance);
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
			m_targetYaw = m_orbitYaw;
			m_targetPitch = m_orbitPitch;
		}

		//----------------------------------------------------------------------------
		//! Playerの位置へカメラを追従させ、カメラの位置と注視点を決める。
		//! @detail 追う位置・姿勢の段階を進め、見る高さ・肩越しのずれ・壁を避けた距離・構えの画角を反映する。
		//! 追う位置と姿勢の段階を進めるのは、1フレームに1回（押し戻しの後のLateUpdate）。
		//----------------------------------------------------------------------------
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
			// 追う位置：Playerの位置を滑らかに追う。進めるのは1フレームに1回（押し戻しの後のLateUpdate）。
			// 作った直後と、大きく離れた時（置き直し）は、一瞬で合わせる。
			{
				const Engine::Vector3 targetPosition = m_target->GetPosition();
				const bool hasTime = std::isfinite(deltaTime) && deltaTime > 0.0f;
				if (!m_hasFollowPosition || !IsFiniteVector(m_followPosition)) {
					m_followPosition = targetPosition;
					m_followPositionBefore = targetPosition;
					m_followDeltaTime = 0.0f;
					m_hasFollowPosition = true;
				}
				else if (resolveOcclusion) {
					if (allowExtend) {
						// このフレームで進める前の位置と、進める時間を覚える。
						m_followPositionBefore = m_followPosition;
						m_followDeltaTime = hasTime ? deltaTime : 0.0f;
					}
					// 同じフレームの2回目（allowExtendがfalse。カバーがPlayerの位置を直した後）は、
					// 進める前の位置から、直した後の位置へ向けて進め直す。
					// 進め直さないと、直す前の位置へ寄ったままになり、押し続けている間ずっと、直した分だけずれて映る。
					if (!(m_followDeltaTime > 0.0f) ||
						Engine::Vector3::DistanceSquared(m_followPositionBefore, targetPosition) > FollowSnapDistance * FollowSnapDistance) {
						m_followPosition = targetPosition;
					}
					else {
						m_followPosition = m_followPositionBefore + (targetPosition - m_followPositionBefore) *
							Engine::Easing::ApproachRatio(m_followDeltaTime, m_followSmoothSeconds);
					}
				}
			}
			// 見る高さは、姿勢（立ち・しゃがみ・匍匐）で決まるふだんの高さから、構えの寄り具合で構えの高さへ移す。
			// 姿勢の段階を進めるのは、追従と同じく1フレームに1回（押し戻しの後のLateUpdate）。作った直後は目標へすぐ合わせる。
			if ((resolveOcclusion && allowExtend) || !m_hasPostureLevel) {
				AdvancePostureLevel(deltaTime);
			}
			const float aimEase = GetAimEase();
			Engine::Vector3 lookAtOffset = m_lookAtOffset;
			lookAtOffset.y = CalculateLookAtHeight(aimEase);
			const Engine::Quaternion targetRotation = m_target->GetRotation();
			const Engine::Vector3 rotatedLookAtOffset =
				Engine::Vector3::Transform(lookAtOffset, targetRotation);
			Engine::Vector3 worldLookAt =
				m_followPosition + rotatedLookAtOffset;
			// 注視点を画面の横（カメラの右方向。左の時は逆）へずらし、Playerを画面の反対の側へ寄せる。構え中は、ずらす量が増える。
			{
				const Engine::Vector3 right(std::cos(m_orbitYaw), 0.0f, std::sin(m_orbitYaw));
				worldLookAt += right * CalculateShoulderOffset(worldLookAt, right, deltaTime, resolveOcclusion, allowExtend);
			}

			if (resolveOcclusion) {
				const float desiredDistance = GetDesiredDistance();
				float hitDistance = (std::numeric_limits<float>::infinity)();
				m_allowedDistance = CalculateUnoccludedDistance(
					worldLookAt,
					orbitDirection,
					desiredDistance,
					hitDistance);
				AdvanceWallLimited(m_currentDistance, m_distanceVelocity, m_previousDesiredDistance,
					desiredDistance, m_allowedDistance, hitDistance - WallHardMargin, deltaTime, allowExtend);
			}
			// 画角も、構えの寄り具合で、ふだんの画角から構えの画角へ移す（ズーム）。構えていない時は、ふだんの画角へ戻す。
			// 遊ぶ人の視野角は、既定（60度）からの割合で、ふだんの画角と構えの画角の両方へ掛ける（構えの寄り方の割合は保つ）。
			const float userFieldOfViewScale = UserSettings::Instance().Get().FieldOfView / UserSettingsData{}.FieldOfView;
			const float normalFieldOfView = GetFieldOfView() * userFieldOfViewScale;
			const float aimFieldOfView = m_aimFieldOfView * userFieldOfViewScale;
			const bool usesOverride = aimEase > 0.0f || userFieldOfViewScale != 1.0f;
			SetFieldOfViewOverride(usesOverride
				? normalFieldOfView + (aimFieldOfView - normalFieldOfView) * aimEase
				: 0.0f);

			// Playerが旋回しても、世界基準の軌道ベクトルには回転を重ねない。
			m_cameraTransform->SetPosition(
				worldLookAt + orbitDirection * m_currentDistance);
			SetLookAt(worldLookAt);
			m_hasReportedMissingTarget = false;
			return true;
		}

		//----------------------------------------------------------------------------
		//! 壁の手前へ収めた追従距離を求める。
		//! @detail 遮蔽を避けない設定・希望距離が下限以下・方向や注視点が有限でない時は、希望距離をそのまま返す。
		//----------------------------------------------------------------------------
		float PlayerCamera::CalculateUnoccludedDistance(
			const Engine::Vector3& worldLookAt,
			const Engine::Vector3& orbitDirection,
			float desiredDistance,
			float& hitDistance)
		{
			hitDistance = (std::numeric_limits<float>::infinity)();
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

			hitDistance = hit.Distance;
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

		//----------------------------------------------------------------------------
		//! 追従先が無い事を、1度だけエラーとして出す。
		//! @detail 追従できた時・SetTargetで設定し直した時に、もう1度出せるように戻す。
		//----------------------------------------------------------------------------
		void PlayerCamera::ReportMissingTarget()
		{
			if (m_hasReportedMissingTarget) {
				return;
			}

			Engine::LogError("PlayerCameraに有効な追従対象Transformが設定されていません。");
			m_hasReportedMissingTarget = true;
		}

		//----------------------------------------------------------------------------
		//! 追従の位置・マウス感度・上下角・構えの視点を、カメラの調整値としてvisitorへ渡す。
		//! @detail 画角と描画距離は基底が出す。ここの値はPropertyScope::Kind（種類ごとの値）で渡し、
		//! 変わった値は各Setterを通して、正しくない値をはじく。
		//----------------------------------------------------------------------------
		void PlayerCamera::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			Engine::Component::CameraController::Reflect(visitor);
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			Engine::Vector3 followOffset = m_followOffset;
			if (visitor.Vec3("followOffset", "カメラの位置（主人公から）", followOffset)) {
				SetFollowOffset(followOffset);
			}
			Engine::Vector3 lookAtOffset = m_lookAtOffset;
			if (visitor.Vec3("lookAtOffset", "見る位置（主人公から）", lookAtOffset)) {
				SetLookAtOffset(lookAtOffset);
			}
			Engine::Reflection::ReflectAngle(visitor, "mouseSensitivity", "マウス感度（度/カウント）", m_mouseSensitivity, 0.01f, 1.0f, [this](float value) { SetMouseSensitivity(value); });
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
			// 構えていない時の、肩越しの寄せ方。0でPlayerが画面の中央に来る。
			Engine::Reflection::ReflectFloat(visitor, "shoulderOffset", "ふだん横へずらす量", m_shoulderOffset, { 0.0f, 60.0f, "%.1f" }, [this](float value) { SetShoulderOffset(value); });
			Engine::Reflection::ReflectFloat(visitor, "shoulderSwitchSeconds", "寄せる側を替える秒数", m_shoulderSwitchSeconds, { 0.0f, 1.0f, "%.2f" }, [this](float value) { SetShoulderSwitchSeconds(value); });
			// カバー中に向きを変えて、寄せる側が自動で替わる時の秒数（だいたい移り終えるまで）。Fキーの切り替えより、ゆっくりにしてある。
			Engine::Reflection::ReflectFloat(visitor, "autoShoulderSwitchSeconds", "カバーで寄せる側が替わる秒数", m_autoShoulderSwitchSeconds, { 0.0f, 1.5f, "%.2f" }, [this](float value) { SetAutoShoulderSwitchSeconds(value); });
			// 動きを均す秒数。0で、均さない（マウスやPlayerの動きが、そのまま出る）。大きくするほど滑らかだが、遅れて付いて来る。
			Engine::Reflection::ReflectFloat(visitor, "lookSmoothSeconds", "視点の回転を均す秒数", m_lookSmoothSeconds, { 0.0f, 0.3f, "%.3f" }, [this](float value) { SetLookSmoothSeconds(value); });
			Engine::Reflection::ReflectFloat(visitor, "followSmoothSeconds", "追従を均す秒数", m_followSmoothSeconds, { 0.0f, 0.5f, "%.3f" }, [this](float value) { SetFollowSmoothSeconds(value); });
			float aimDistance = m_aimDistance;
			float aimShoulderOffset = m_aimShoulderOffset;
			float aimBlendSeconds = m_aimBlendSeconds;
			bool aimChanged = visitor.Float("aimDistance", "構えの距離", aimDistance, { 10.0f, 200.0f, "%.1f" });
			aimChanged |= visitor.Float("aimShoulderOffset", "構えで横へずらす量", aimShoulderOffset, { 0.0f, 100.0f, "%.1f" });
			aimChanged |= visitor.Float("aimBlendSeconds", "構えの切り替え秒数", aimBlendSeconds, { 0.0f, 1.0f, "%.2f" });
			if (aimChanged) {
				SetAimView(aimDistance, aimShoulderOffset, aimBlendSeconds);
			}
			float aimLookAtHeight = m_aimLookAtHeight;
			float aimFieldOfView = m_aimFieldOfView;
			bool framingChanged = visitor.Float("aimLookAtHeight", "構えの見る高さ", aimLookAtHeight, { 0.0f, 150.0f, "%.1f" });
			framingChanged |= visitor.Angle("aimFieldOfView", "構えの画角（狭いほどズーム）", aimFieldOfView, 10.0f, 120.0f);
			if (framingChanged) {
				SetAimFraming(aimLookAtHeight, aimFieldOfView);
			}
			// 姿勢ごとの見る高さ。立ちの高さは「見る位置」、立って構えた時は「構えの見る高さ」。
			float crouchHeight = m_crouchLookAtHeight;
			float proneHeight = m_proneLookAtHeight;
			float crouchAimHeight = m_crouchAimLookAtHeight;
			bool postureChanged = visitor.Float("crouchLookAtHeight", "しゃがみの見る高さ", crouchHeight, { 0.0f, 150.0f, "%.1f" });
			postureChanged |= visitor.Float("proneLookAtHeight", "匍匐の見る高さ", proneHeight, { 0.0f, 150.0f, "%.1f" });
			postureChanged |= visitor.Float("crouchAimLookAtHeight", "しゃがんで構えた時の見る高さ", crouchAimHeight, { 0.0f, 150.0f, "%.1f" });
			if (postureChanged) {
				SetPostureLookAtHeights(crouchHeight, proneHeight, crouchAimHeight);
			}
			// しゃがむ・立つ時に視点が上下する秒数（見た目のモーションの秒数とは別。伏せる・起きる時は、体の動きに合わせる）。
			Engine::Reflection::ReflectFloat(visitor, "crouchHeightSeconds", "しゃがむ・立つ時に視点が上下する秒数", m_crouchHeightSeconds,
				{ 0.0f, 1.0f, "%.2f" }, [this](float value) { SetCrouchHeightSeconds(value); });
			// しゃがんで構えたまま歩く間の見る高さと、上げ下げの秒数・止まってから下げ始めるまでの秒数。
			float crouchMoveHeight = m_crouchAimMoveLookAtHeight;
			float crouchMoveSeconds = m_crouchMoveHeightSeconds;
			float crouchMoveDelay = m_crouchMoveLowerDelaySeconds;
			bool crouchMoveChanged = visitor.Float("crouchAimMoveLookAtHeight", "しゃがんで構えたまま歩く時の見る高さ", crouchMoveHeight, { 0.0f, 150.0f, "%.1f" });
			crouchMoveChanged |= visitor.Float("crouchMoveHeightSeconds", "しゃがんで歩く時に視点を上げ下げする秒数", crouchMoveSeconds, { 0.0f, 2.0f, "%.2f" });
			crouchMoveChanged |= visitor.Float("crouchMoveLowerDelaySeconds", "止まってから視点を下げ始めるまでの秒数", crouchMoveDelay, { 0.0f, 2.0f, "%.2f" });
			if (crouchMoveChanged) {
				SetCrouchAimMoveLookAt(crouchMoveHeight, crouchMoveSeconds, crouchMoveDelay);
			}
		}
	} // namespace Component
} // namespace Game
