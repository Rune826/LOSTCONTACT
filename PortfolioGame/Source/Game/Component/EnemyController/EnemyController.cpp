#include "EnemyController.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../EnemyVision/EnemyVision.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Utility/Debug.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr float DirectionEpsilon = 1.0e-6f;
			// この角度以内まで向き直ってから歩き出す。歩きながら大きく曲がると巡回路から外れるため。
			constexpr float FacingTolerance = 0.1f;	// 約5.7度

			float YawOf(const Engine::Vector3& direction) noexcept
			{
				return std::atan2(direction.x, direction.z);
			}
		}

		EnemyController::EnemyController(std::vector<Engine::Vector3> waypoints) noexcept
			: m_waypoints(std::move(waypoints))
		{
		}

		void EnemyController::Init()
		{
			ResolveComponents();
			if (!m_transform || !m_vision) {
				Engine::LogError("EnemyControllerにはTransformと、先に追加したEnemyVisionが必要です。");
			}
			// 開始時は最初の地点に立ち、次の地点を向いた状態から歩き出す。
			if (m_transform && m_waypoints.size() >= 2) {
				m_transform->SetPosition(m_waypoints[0]);
				FaceDirectionImmediately(m_waypoints[1] - m_waypoints[0]);
			}
			m_targetIndex = m_waypoints.size() >= 2 ? 1 : 0;
		}

		void EnemyController::Update(float deltaTime)
		{
			if (!m_transform || !m_vision) {
				ResolveComponents();
			}
			if (!m_transform || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}

			// 状態は前フレームのLateUpdateで確定した気づきゲージから決める。
			UpdateState();
			if (m_state == State::Patrol) {
				UpdatePatrol(deltaTime);
				return;
			}

			// 不審・発見中は歩かず、主人公を最後に見た位置へ向く。
			if (m_vision && m_vision->HasLastSeenPosition()) {
				TurnTowards(m_vision->GetLastSeenPosition() - m_transform->GetPosition(), deltaTime);
			}
		}

		void EnemyController::Uninit()
		{
			m_transform = nullptr;
			m_vision = nullptr;
			m_state = State::Patrol;
			m_waitTimer = 0.0f;
		}

		void EnemyController::SetMoveSpeed(float speed) noexcept
		{
			if (std::isfinite(speed) && speed >= 0.0f) {
				m_moveSpeed = speed;
			}
		}

		void EnemyController::SetTurnSpeed(float radiansPerSecond) noexcept
		{
			if (std::isfinite(radiansPerSecond) && radiansPerSecond >= 0.0f) {
				m_turnSpeed = radiansPerSecond;
			}
		}

		void EnemyController::SetWaitSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds >= 0.0f) {
				m_waitSeconds = seconds;
			}
		}

		void EnemyController::ResolveComponents() noexcept
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner
				? owner->GetComponent<Engine::Component::Transform>()
				: nullptr;
			m_vision = owner
				? owner->GetComponent<EnemyVision>()
				: nullptr;
		}

		void EnemyController::UpdateState() noexcept
		{
			const float awareness = m_vision ? m_vision->GetAwareness() : 0.0f;
			if (awareness <= 0.0f) {
				if (m_state != State::Patrol) {
					// 中断した地点への巡回を、向き直りから再開する。
					m_waitTimer = 0.0f;
				}
				m_state = State::Patrol;
			}
			else if (awareness >= 1.0f) {
				m_state = State::Alerted;
			}
			else if (m_state != State::Alerted) {
				// 発見後はゲージが減っても、空になるまで発見のまま扱う。
				m_state = State::Suspicious;
			}
		}

		void EnemyController::UpdatePatrol(float deltaTime) noexcept
		{
			if (m_waypoints.size() < 2) {
				return;
			}

			const Engine::Vector3 position = m_transform->GetPosition();
			const Engine::Vector3 target = m_waypoints[m_targetIndex];
			Engine::Vector3 toTarget = target - position;
			toTarget.y = 0.0f;
			const float distance = toTarget.Length();

			// 地点で立ち止まっている間も、次の地点へ向き直っておく。
			const bool isFacing = TurnTowards(toTarget, deltaTime);
			if (m_waitTimer > 0.0f) {
				m_waitTimer -= deltaTime;
				return;
			}
			if (!isFacing) {
				return;
			}

			const float step = m_moveSpeed * deltaTime;
			if (distance <= step) {
				// 行き過ぎないよう地点へぴったり置き、次の地点を選んで立ち止まる。
				m_transform->SetPosition(Engine::Vector3(target.x, position.y, target.z));
				m_targetIndex = (m_targetIndex + 1) % m_waypoints.size();
				m_waitTimer = m_waitSeconds;
				return;
			}
			m_transform->SetPosition(position + toTarget / distance * step);
		}

		bool EnemyController::TurnTowards(const Engine::Vector3& direction, float deltaTime) noexcept
		{
			Engine::Vector3 flat(direction.x, 0.0f, direction.z);
			if (flat.LengthSquared() <= DirectionEpsilon) {
				return true;
			}

			Engine::Vector3 forward = Engine::Vector3::Transform(
				Engine::Vector3::UnitZ, m_transform->GetRotation());
			forward.y = 0.0f;
			const float targetYaw = YawOf(flat);
			const float currentYaw = forward.LengthSquared() > DirectionEpsilon
				? YawOf(forward)
				: targetYaw;
			const float yawDelta = DirectX::XMScalarModAngle(targetYaw - currentYaw);
			const float maxStep = m_turnSpeed * deltaTime;
			const float turnStep = std::clamp(yawDelta, -maxStep, maxStep);
			m_transform->SetRotation(Engine::Quaternion::CreateFromYawPitchRoll(
				DirectX::XMScalarModAngle(currentYaw + turnStep), 0.0f, 0.0f));
			return std::abs(yawDelta - turnStep) <= FacingTolerance;
		}

		void EnemyController::FaceDirectionImmediately(const Engine::Vector3& direction) noexcept
		{
			const Engine::Vector3 flat(direction.x, 0.0f, direction.z);
			if (flat.LengthSquared() <= DirectionEpsilon) {
				return;
			}
			m_transform->SetRotation(
				Engine::Quaternion::CreateFromYawPitchRoll(YawOf(flat), 0.0f, 0.0f));
		}
	} // namespace Component
} // namespace Game
