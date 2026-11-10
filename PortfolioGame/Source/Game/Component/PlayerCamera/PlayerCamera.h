#pragma once

#include <cstdint>

#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/CameraController/CameraController.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		// Playerの位置へ追従し、Playerの旋回から独立して世界空間を周回するカメラ。
		// Updateで入力を先に反映し、LateUpdateで衝突解決後のPlayer位置へ追従し直す。
		// 壁との間にレイを飛ばし、遮蔽があれば手前へ寄って壁の向こう側を映さない。
		// 麻酔銃を構えている間は、主人公の右肩の後ろへ寄る（注視点を画面の右へずらし、距離を縮める）。
		class PlayerCamera final : public Engine::Component::CameraController {
		public:
			// targetは追従先の非所有Transform。シーン終了前にnullptrへ切り離す。
			explicit PlayerCamera(
				Engine::Component::Transform* target) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Draw() override;
			void Uninit() override;

			// 追従するターゲットを設定する。
			void SetTarget(Engine::Component::Transform* target) noexcept;
			Engine::Component::Transform* GetTarget() const noexcept {
				return m_target;
			}

			// Playerのローカル座標で、初期のカメラ位置を設定する。
			// 設定後の水平旋回角は世界空間で維持する。
			void SetFollowOffset(const Engine::Vector3& offset) noexcept;
			const Engine::Vector3& GetFollowOffset() const noexcept {
				return m_followOffset;
			}

			// Playerのローカル座標で、カメラが見る位置のずれを設定する。
			void SetLookAtOffset(const Engine::Vector3& offset) noexcept;
			const Engine::Vector3& GetLookAtOffset() const noexcept {
				return m_lookAtOffset;
			}

			// マウス移動量1カウントあたりの回転量をラジアンで設定する。
			void SetMouseSensitivity(float radiansPerCount) noexcept;
			float GetMouseSensitivity() const noexcept {
				return m_mouseSensitivity;
			}

			// 上下角の可動範囲をラジアンで設定する。
			// 「-90度 < 最小値 < 最大値 < 90度」でなければfalseを返す。
			bool SetPitchLimits(float minPitchRadians, float maxPitchRadians) noexcept;
			float GetMinPitch() const noexcept { return m_minPitch; }
			float GetMaxPitch() const noexcept { return m_maxPitch; }

			// falseにすると壁の遮蔽を無視し、希望距離のまま追従する。
			void SetOcclusionAvoidanceEnabled(bool enabled) noexcept;
			bool IsOcclusionAvoidanceEnabled() const noexcept {
				return m_isOcclusionAvoidanceEnabled;
			}

			// 実際にカメラを置いている距離。遮蔽がなければ希望距離と一致する。
			float GetCurrentDistance() const noexcept {
				return m_currentDistance;
			}
			// 構えの肩越し視点へ寄るか。切り替えは一定の秒数をかけて滑らかに行う。
			void SetAiming(bool aiming) noexcept { m_isAiming = aiming; }
			bool IsAiming() const noexcept { return m_isAiming; }
			// 肩越し視点への寄り具合（0＝通常、1＝構え）。
			float GetAimBlend() const noexcept { return m_aimBlend; }
			// 構えの時の、注視点からの距離・注視点を右へずらす量・切り替えの秒数。
			void SetAimView(float distance, float shoulderOffset, float blendSeconds) noexcept;
			// 世界空間の軌道角を直接決める。yawはカメラの向き（+Zを0、+Xへ回すと正）、pitchは見下ろす角度。
			// 自己検証で向きをそろえる時に使う。pitchは上下角の可動範囲に収める。
			void SetViewAngles(float yaw, float pitch) noexcept;
			// このカメラのLateUpdateより後に、同じフレームで追従対象を動かした時（カバーで位置を直した時など）に呼ぶ。
			// 動かした後の位置へ追従し直し、壁の遮蔽も解き直す（壁から離れる向きへは、このフレームでは進めない）。
			void RefollowTarget();
			// カメラの位置（直前の追従後）。
			Engine::Vector3 GetViewPosition() const noexcept;

			// 追従の位置・マウス感度・上下角・構えの視点を、カメラの調整値として出す（画角と描画距離は基底が出す）。
			const char* GetTypeName() const noexcept override { return "PlayerCamera"; }
			void Reflect(Engine::Editor::PropertyVisitor& visitor) override;

		private:
			void ResolveCameraTransform();
			void RecalculateOrbitFromOffsets() noexcept;

			// 壁の手前へ収めた追従距離を求める。遮蔽がなければ希望距離を返す。
			float CalculateUnoccludedDistance(
				const Engine::Vector3& worldLookAt,
				const Engine::Vector3& orbitDirection,
				float desiredDistance);
			// 構えの寄り具合を反映した希望距離。
			float GetDesiredDistance() const noexcept;
			// 肩越しに注視点を右へずらす量。壁が近ければ壁の手前までにする。
			float CalculateShoulderOffset(
				const Engine::Vector3& baseLookAt,
				const Engine::Vector3& right);
			// 壁へ寄る方向は即座に、離れる方向はdeltaTimeぶんだけ戻す。
			void AdvanceCurrentDistance(
				float allowedDistance,
				float deltaTime) noexcept;
			// resolveOcclusionがfalseなら追従距離を変えず、角度の変更だけを反映する。
			// allowExtendがfalseなら、壁を避けた距離を詰めるだけで、離れる向きへは進めない（同じフレームの2回目の追従用）。
			bool ApplyFollowTransform(float deltaTime, bool resolveOcclusion, bool allowExtend = true);
			void ReportMissingTarget();
			// 実行中の状態を、インスペクターの「状態」の欄へ表示だけする。
			void ReflectStatus(Engine::Editor::PropertyVisitor& visitor);

			Engine::Component::Transform* m_target = nullptr; // PlayerのTransform。所有権は持たない。
			Engine::Component::Transform* m_cameraTransform = nullptr; // 自身のGameObjectが所有する。
			Engine::Vector3 m_followOffset = Engine::Vector3(0.0f, 50.0f, -100.0f);
			Engine::Vector3 m_lookAtOffset = Engine::Vector3::Zero;
			float m_orbitYaw = 0.0f; // 世界空間でのカメラ左右角。
			float m_orbitPitch = 0.0f; // 世界の水平面を基準にしたカメラ上下角。
			float m_orbitDistance = 0.0f; // 注視点からカメラまでの希望距離。
			float m_currentDistance = 0.0f; // 壁を避けた結果、実際にカメラを置く距離。
			float m_mouseSensitivity = DirectX::XMConvertToRadians(0.1f);
			float m_minPitch = DirectX::XMConvertToRadians(-80.0f);
			float m_maxPitch = DirectX::XMConvertToRadians(80.0f);
			bool m_hasReportedMissingTarget = false;
			bool m_isOcclusionAvoidanceEnabled = true;
			// 構えの肩越し視点。
			bool m_isAiming = false;
			float m_aimBlend = 0.0f;
			float m_aimDistance = 60.0f;
			float m_aimShoulderOffset = 30.0f;
			float m_aimBlendSeconds = 0.15f;

			// インスペクターの状態の欄は、レイを飛ばし直さず、LateUpdateで確定した結果だけを表示する。
			float m_allowedDistance = 0.0f;
			Engine::Collision::RaycastHit m_lastOcclusionHit;
			bool m_hasOcclusionHit = false;

			// InputとRendererへ接続するPlayerCameraを1つに限定する非所有参照。
			static PlayerCamera* s_activeCamera;
			bool m_isRegistered = false;	// 現在のシーンで有効なPlayerCameraとして登録済みかどうか。

		public:
			// 現在有効なPlayerCamera。
			static PlayerCamera* GetActive() noexcept {
				return s_activeCamera;
			}
		};
	} // namespace Component
} // namespace Game
