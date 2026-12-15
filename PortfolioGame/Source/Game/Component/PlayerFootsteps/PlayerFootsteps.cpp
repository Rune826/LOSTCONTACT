#include "PlayerFootsteps.h"

#include <cmath>
#include <utility>

#include "../PlayerController/PlayerController.h"
#include "../CharacterFigure/CharacterFigure.h"
#include "../../Manager/NoiseManager/NoiseManager.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/Gizmos/Gizmos.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/AudioManager/AudioManager.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Component {
		namespace {
			// デバッグ表示の、物音が届く範囲の円。
			constexpr int NoiseCircleSegments = 32;
			constexpr float NoiseCircleHeight = 2.0f;
			constexpr ImU32 NoiseCircleColor = IM_COL32(120, 200, 255, 200);

			bool IsFinitePositive(float value) noexcept
			{
				return std::isfinite(value) && value > 0.0f;
			}
		}

		PlayerFootsteps::PlayerFootsteps(PlayerController* controller, std::vector<std::filesystem::path> walkSoundPaths,
			std::vector<std::filesystem::path> runSoundPaths) noexcept
			: m_controller(controller),
			m_walkSoundPaths(std::move(walkSoundPaths)),
			m_runSoundPaths(std::move(runSoundPaths))
		{
		}

		void PlayerFootsteps::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_controller || !m_transform) {
				Engine::LogError("PlayerFootstepsにはPlayerControllerとTransformが必要です。");
				SetActive(false);
				return;
			}
			// 音が読めなくても、鬼が聞く物音は出し続ける。
			m_walkSounds.Load(m_walkSoundPaths);
			m_runSounds.Load(m_runSoundPaths);
		}

		void PlayerFootsteps::Update(float deltaTime)
		{
			m_currentNoiseRadius = 0.0f;
			m_isStepping = false;
			if (!m_controller || !m_transform || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}

			// 止まっている間・匍匐中・カバー中（壁に沿った横移動）は足音を出さない。
			const bool isStepping = m_controller->IsMoving() && !m_controller->IsProne() && !m_controller->IsInCover();
			if (!isStepping) {
				m_wasStepping = false;
				return;
			}

			const Gait gait = m_controller->IsCrouching() ? Gait::Crouch : (m_controller->IsRunning() ? Gait::Run : Gait::Walk);
			m_isStepping = true;
			m_gait = gait;
			// しゃがみ歩きは、鬼が聞く物音を出さない（スピーカーの足音だけ小さく鳴らす）。
			if (gait != Gait::Crouch) {
				m_currentNoiseRadius = gait == Gait::Run ? m_runNoiseRadius : m_walkNoiseRadius;
				Game::Manager::NoiseManager::Instance().Emit(m_transform->GetPosition(), m_currentNoiseRadius);
			}

			// 見た目がある時は、足が床に着いた時にLateUpdateで鳴らす。
			if (FollowsFigure()) {
				m_wasStepping = true;
				return;
			}
			// 見た目が無い時は、動き出した瞬間に1歩目を鳴らし、その後は間隔ごとに鳴らす。
			const float interval = gait == Gait::Run ? m_runStepInterval : (gait == Gait::Crouch ? m_crouchStepInterval : m_walkStepInterval);
			if (!m_wasStepping) {
				m_stepTimer = interval;
				m_wasStepping = true;
			}
			else {
				m_stepTimer += deltaTime;
			}
			if (m_stepTimer >= interval) {
				m_stepTimer -= interval;
				// 歩きから走りへ切り替えた直後に、たまった時間で続けて鳴らないようにする。
				if (m_stepTimer >= interval) {
					m_stepTimer = 0.0f;
				}
				PlayStep(gait);
			}
		}

		void PlayerFootsteps::LateUpdate(float /*deltaTime*/)
		{
			if (!FollowsFigure()) {
				return;
			}
			// 見た目がこのフレームの姿勢から数えた、足が床に着いた回数。増えていれば、このフレームに足が着いた。
			// 足音を出さない動き方（匍匐・カバー・止まっている）の間に着いた分は、鳴らさずに読み捨てる。
			const std::uint32_t contactCount = m_figure->GetFootContactCount();
			const bool hasLanded = contactCount != m_lastFootContactCount;
			m_lastFootContactCount = contactCount;
			if (hasLanded && m_isStepping) {
				PlayStep(m_gait);
			}
		}

		bool PlayerFootsteps::FollowsFigure() const noexcept
		{
			return m_figure && m_figure->IsActive() && m_figure->TracksFootContacts();
		}

		void PlayerFootsteps::PlayStep(Gait gait)
		{
			++m_stepCount;
			// しゃがみ歩きは、歩きの音を小さく鳴らす。
			const float volume = gait == Gait::Run ? m_runStepVolume : (gait == Gait::Crouch ? m_crouchStepVolume : m_walkStepVolume);
			m_lastStepVolume = volume;
			// 前と違う1本を選んで鳴らす。しゃがみ歩きは、歩きの音から選ぶ。
			Engine::Manager::AudioManager::Instance().Play(gait == Gait::Run ? m_runSounds.Next() : m_walkSounds.Next(), volume);
		}

		void PlayerFootsteps::Uninit()
		{
			m_controller = nullptr;
			m_figure = nullptr;
			m_transform = nullptr;
			m_walkSounds.Reset();
			m_runSounds.Reset();
		}

		void PlayerFootsteps::SetFigure(const CharacterFigure* figure) noexcept
		{
			m_figure = figure;
			m_lastFootContactCount = figure ? figure->GetFootContactCount() : 0;
		}

		void PlayerFootsteps::SetNoiseRadii(float walking, float running) noexcept
		{
			if (std::isfinite(walking) && walking >= 0.0f && std::isfinite(running) && running >= 0.0f) {
				m_walkNoiseRadius = walking;
				m_runNoiseRadius = running;
			}
		}

		void PlayerFootsteps::SetStepIntervals(float walking, float running) noexcept
		{
			if (IsFinitePositive(walking) && IsFinitePositive(running)) {
				m_walkStepInterval = walking;
				m_runStepInterval = running;
			}
		}

		void PlayerFootsteps::SetStepVolumes(float walking, float running) noexcept
		{
			if (std::isfinite(walking) && walking >= 0.0f && std::isfinite(running) && running >= 0.0f) {
				m_walkStepVolume = walking;
				m_runStepVolume = running;
			}
		}

		void PlayerFootsteps::SetCrouchStep(float volume, float interval) noexcept
		{
			if (std::isfinite(volume) && volume >= 0.0f && IsFinitePositive(interval)) {
				m_crouchStepVolume = volume;
				m_crouchStepInterval = interval;
			}
		}

		void PlayerFootsteps::OnDrawGizmos()
		{
			// 物音を出している間だけ、届く範囲を床の上に円で示す。
			if (!m_transform || m_currentNoiseRadius <= 0.0f) {
				return;
			}
			Engine::Editor::Gizmos::CircleXZ(
				m_transform->GetPosition() + Engine::Vector3(0.0f, NoiseCircleHeight, 0.0f),
				m_currentNoiseRadius, NoiseCircleColor, NoiseCircleSegments);
		}

		void PlayerFootsteps::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			float walking = m_walkNoiseRadius;
			float running = m_runNoiseRadius;
			bool changed = visitor.Float("walkNoiseRadius", "歩きの物音の半径", walking, { 0.0f, 600.0f, "%.0f" });
			changed |= visitor.Float("runNoiseRadius", "走りの物音の半径", running, { 0.0f, 600.0f, "%.0f" });
			if (changed) {
				SetNoiseRadii(walking, running);
			}
			walking = m_walkStepInterval;
			running = m_runStepInterval;
			// 足音は、見た目の足が床に着いた時に鳴らす。この間隔は、見た目を作れなかった時だけ使う。
			changed = visitor.Float("walkStepInterval", "歩きの足音の間隔（秒。見た目が無い時だけ）", walking, { 0.05f, 2.0f, "%.2f" });
			changed |= visitor.Float("runStepInterval", "走りの足音の間隔（秒。見た目が無い時だけ）", running, { 0.05f, 2.0f, "%.2f" });
			if (changed) {
				SetStepIntervals(walking, running);
			}
			walking = m_walkStepVolume;
			running = m_runStepVolume;
			changed = visitor.Float("walkStepVolume", "歩きの足音の音量", walking, { 0.0f, 1.0f, "%.2f" });
			changed |= visitor.Float("runStepVolume", "走りの足音の音量", running, { 0.0f, 1.0f, "%.2f" });
			if (changed) {
				SetStepVolumes(walking, running);
			}
			// しゃがみ歩きの足音（物音は出さないので、鬼には届かない）。
			float crouchVolume = m_crouchStepVolume;
			float crouchInterval = m_crouchStepInterval;
			changed = visitor.Float("crouchStepVolume", "しゃがみ歩きの足音の音量（鬼には届かない）", crouchVolume, { 0.0f, 1.0f, "%.2f" });
			changed |= visitor.Float("crouchStepInterval", "しゃがみ歩きの足音の間隔（秒。見た目が無い時だけ）", crouchInterval, { 0.05f, 2.0f, "%.2f" });
			if (changed) {
				SetCrouchStep(crouchVolume, crouchInterval);
			}
		}
	} // namespace Component
} // namespace Game
