#pragma once

#include <cstddef>
#include <cstdint>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class CameraController;
		class Collider;
		class Transform;
	}
}

namespace Game {
	namespace Component {
		// WASDをカメラ基準の水平移動へ変換し、空中では重力で落下させる操作コンポーネント。
		// Updateで位置と上下速度を更新し、衝突解決後のLateUpdateで接地・天井状態を確定する。
		class PlayerController final : public Engine::Component::Component {
		public:
			// cameraとplayerColliderはシーン側が所有し、このComponentより長く生存させる。
			explicit PlayerController(
				Engine::Component::CameraController* camera,
				Engine::Component::Collider* playerCollider) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// falseにすると移動・旋回・落下を止め、保持中の上下速度も破棄する。
			void SetControlEnabled(bool enabled) noexcept;
			bool IsControlEnabled() const noexcept {
				return m_isControlEnabled;
			}

			// 接触情報を読むプレイヤーColliderを差し替える。
			void SetPlayerCollider(
				Engine::Component::Collider* collider) noexcept;

			// 接触法線のY成分がこの値以上なら、床または天井として扱う。
			void SetSurfaceNormalThreshold(float value) noexcept;
			float GetSurfaceNormalThreshold() const noexcept {
				return m_surfaceNormalThreshold;
			}

			// 接地・天井状態は直前のLateUpdateで確認した結果を返す。
			bool IsGrounded() const noexcept { return m_isGrounded; }
			bool IsCeilingBlocked() const noexcept {
				return m_isCeilingBlocked;
			}

			// 上下運動の加速度はunits/s^2、速度はunits/sで指定する。
			void SetGravityAcceleration(float value) noexcept;
			float GetGravityAcceleration() const noexcept {
				return m_gravityAcceleration;
			}

			void SetMaxFallSpeed(float value) noexcept;
			float GetMaxFallSpeed() const noexcept {
				return m_maxFallSpeed;
			}

			// 上下運動だけに適用する1フレームの最大経過秒数。
			// フレーム停止時の大移動を抑え、薄い床を飛び越えにくくする。
			void SetMaxVerticalDeltaTime(float value) noexcept;
			float GetMaxVerticalDeltaTime() const noexcept {
				return m_maxVerticalDeltaTime;
			}

			float GetVerticalVelocity() const noexcept {
				return m_verticalVelocity;
			}
			// 1秒あたりの移動距離を設定・取得する。
			void SetMoveSpeed(float moveSpeed) noexcept;
			float GetMoveSpeed() const noexcept { return m_moveSpeed; }

			// 1秒あたりの最大旋回角をラジアンで設定・取得する。
			void SetTurnSpeed(float radiansPerSecond) noexcept;
			float GetTurnSpeed() const noexcept { return m_turnSpeed; }

		private:
			// Transformと外部Componentはいずれも非所有参照。
			void ResolveTransform() noexcept;
			void DrawDebugUI();

			Engine::Component::Transform* m_transform = nullptr;
			Engine::Component::CameraController* m_camera = nullptr;
			Engine::Component::Collider* m_playerCollider = nullptr;
			float m_moveSpeed = 60.0f;
			float m_turnSpeed = Engine::PI * 3.0f; // 1秒あたり540度。
			float m_surfaceNormalThreshold = 0.7f;
			float m_gravityAcceleration = 70.0f;
			float m_maxFallSpeed = 60.0f;
			float m_maxVerticalDeltaTime = 1.0f / 30.0f;
			float m_verticalVelocity = 0.0f;
			// 接触情報はLateUpdateで更新し、次フレームのUpdateで移動制御へ使う。
			Engine::Vector3 m_groundNormal = Engine::Vector3::Zero;
			Engine::Vector3 m_ceilingNormal = Engine::Vector3::Zero;
			std::size_t m_contactCount = 0;
			bool m_isGrounded = false;
			bool m_isCeilingBlocked = false;
			bool m_isControlEnabled = true;
			std::uint64_t m_debugFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
