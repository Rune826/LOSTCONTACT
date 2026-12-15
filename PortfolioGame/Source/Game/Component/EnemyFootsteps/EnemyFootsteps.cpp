#include "EnemyFootsteps.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../CharacterFigure/CharacterFigure.h"
#include "../EnemyController/EnemyController.h"
#include "../PlayerCamera/PlayerCamera.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/AudioManager/AudioManager.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Component {
		namespace {
			// 主人公と警備兵がほぼ重なっている時は、左右を決めない（真ん中で鳴らす）。
			constexpr float CenterPanDistance = 1.0f;

			float HorizontalDistanceSquared(const Engine::Vector3& a, const Engine::Vector3& b) noexcept
			{
				const float dx = a.x - b.x;
				const float dz = a.z - b.z;
				return dx * dx + dz * dz;
			}
		}

		EnemyFootsteps::EnemyFootsteps(const EnemyController* controller, const CharacterFigure* figure,
			std::filesystem::path walkSoundPath, std::filesystem::path runSoundPath) noexcept
			: m_controller(controller),
			m_figure(figure),
			m_walkSoundPath(std::move(walkSoundPath)),
			m_runSoundPath(std::move(runSoundPath))
		{
		}

		void EnemyFootsteps::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_controller || !m_transform) {
				Engine::LogError("EnemyFootstepsにはEnemyControllerとTransformが必要です。");
				SetActive(false);
				return;
			}
			m_lastFootContactCount = m_figure ? m_figure->GetFootContactCount() : 0;
			// 音が読めなくても、ミニマップに出すための距離の判定は続ける。
			m_walkSound = Engine::Manager::AudioManager::Instance().Load(m_walkSoundPath);
			m_runSound = Engine::Manager::AudioManager::Instance().Load(m_runSoundPath);
		}

		void EnemyFootsteps::LateUpdate(float /*deltaTime*/)
		{
			// 見た目が無い・足の骨を追えない時は、足音を鳴らさない（足の運びと合わない音は出さない）。
			if (!m_controller || !m_figure || !m_figure->IsActive() || !m_figure->TracksFootContacts()) {
				return;
			}
			// 見た目がこのフレームの姿勢から数えた、足が床に着いた回数。増えていれば、このフレームに足が着いた。
			// 眠っている間（倒れる途中の膝や手）に増えた分は、鳴らさずに読み捨てる。
			const std::uint32_t contactCount = m_figure->GetFootContactCount();
			const bool hasLanded = contactCount != m_lastFootContactCount;
			m_lastFootContactCount = contactCount;
			if (hasLanded && !m_controller->IsSleeping()) {
				PlayStep();
			}
		}

		void EnemyFootsteps::PlayStep()
		{
			if (!m_listener || !m_transform) {
				return;
			}
			const Engine::Vector3 position = m_transform->GetPosition();
			const Engine::Vector3 listener = m_listener->GetPosition();
			const float distanceSquared = HorizontalDistanceSquared(position, listener);
			if (!(m_audibleDistance > 0.0f) || distanceSquared >= m_audibleDistance * m_audibleDistance) {
				return;
			}
			// 遠いほど小さく。聞こえる距離で0になるよう、残りの割合の2乗で下げる（近くでは大きく、遠くではなだらかに消える）。
			const float distance = std::sqrt(distanceSquared);
			const float remaining = 1.0f - distance / m_audibleDistance;
			const bool isRunning = m_controller->IsRunningPace();
			const float volume = (isRunning ? m_runStepVolume : m_walkStepVolume) * remaining * remaining;

			// 左右：カメラの右向き（水平）と、主人公から警備兵への向きの内積。カメラが無ければ真ん中。
			float pan = 0.0f;
			if (m_camera && distance > CenterPanDistance) {
				const float viewYaw = m_camera->GetViewYaw();
				const float rightX = std::cos(viewYaw);
				const float rightZ = -std::sin(viewYaw);
				pan = ((position.x - listener.x) * rightX + (position.z - listener.z) * rightZ) / distance;
				pan = std::clamp(pan, -1.0f, 1.0f);
			}

			++m_stepCount;
			m_lastStepVolume = volume;
			m_lastStepPan = pan;
			Engine::Manager::AudioManager::Instance().PlayPanned(isRunning ? m_runSound : m_walkSound, volume, pan);
		}

		void EnemyFootsteps::Uninit()
		{
			m_controller = nullptr;
			m_figure = nullptr;
			m_transform = nullptr;
			m_listener = nullptr;
			m_camera = nullptr;
			m_walkSound.reset();
			m_runSound.reset();
		}

		void EnemyFootsteps::SetListener(const Engine::Component::Transform* listener, const PlayerCamera* camera) noexcept
		{
			m_listener = listener;
			m_camera = camera;
		}

		void EnemyFootsteps::SetAudibleDistance(float distance) noexcept
		{
			if (std::isfinite(distance) && distance >= 0.0f) {
				m_audibleDistance = distance;
			}
		}

		void EnemyFootsteps::SetStepVolumes(float walking, float running) noexcept
		{
			if (std::isfinite(walking) && walking >= 0.0f && std::isfinite(running) && running >= 0.0f) {
				m_walkStepVolume = walking;
				m_runStepVolume = running;
			}
		}

		bool EnemyFootsteps::IsAudibleFrom(const Engine::Vector3& position) const noexcept
		{
			if (!m_transform || !m_controller || m_controller->IsSleeping() || !(m_audibleDistance > 0.0f)) {
				return false;
			}
			return HorizontalDistanceSquared(m_transform->GetPosition(), position) < m_audibleDistance * m_audibleDistance;
		}

		void EnemyFootsteps::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			float distance = m_audibleDistance;
			if (visitor.Float("audibleDistance", "足音の聞こえる距離（ミニマップに点を出す距離も）", distance, { 0.0f, 2000.0f, "%.0f" })) {
				SetAudibleDistance(distance);
			}
			float walking = m_walkStepVolume;
			float running = m_runStepVolume;
			bool changed = visitor.Float("walkStepVolume", "歩きの足音の音量（すぐ隣で）", walking, { 0.0f, 1.0f, "%.2f" });
			changed |= visitor.Float("runStepVolume", "走りの足音の音量（すぐ隣で）", running, { 0.0f, 1.0f, "%.2f" });
			if (changed) {
				SetStepVolumes(walking, running);
			}
		}
	} // namespace Component
} // namespace Game
