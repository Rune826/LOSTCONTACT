#include "PlayerFootsteps.h"

#include <cmath>
#include <utility>

#include "../PlayerController/PlayerController.h"
#include "../../Manager/NoiseManager/NoiseManager.h"
#include "../../Utility/ScreenProjection.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/AudioManager/AudioManager.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/DebugUI.h"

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

		PlayerFootsteps::PlayerFootsteps(PlayerController* controller, std::filesystem::path soundPath) noexcept
			: m_controller(controller),
			m_soundPath(std::move(soundPath))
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
			m_sound = Engine::Manager::AudioManager::Instance().Load(m_soundPath);
			m_debugFunctionId = Engine::DebugUI::RegisterDebugFunction(
				[this]() {
					DrawDebugUI();
				});
		}

		void PlayerFootsteps::Update(float deltaTime)
		{
			m_currentNoiseRadius = 0.0f;
			if (!m_controller || !m_transform || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}

			// しゃがみ歩きと、止まっている間は足音を出さない。
			// しゃがみ中とカバー中（壁に沿った横移動）は足音を出さない。
			const bool isStepping = m_controller->IsMoving() && !m_controller->IsCrouching() && !m_controller->IsInCover();
			if (!isStepping) {
				m_wasStepping = false;
				return;
			}

			const bool isRunning = m_controller->IsRunning();
			m_currentNoiseRadius = isRunning ? m_runNoiseRadius : m_walkNoiseRadius;
			Game::Manager::NoiseManager::Instance().Emit(m_transform->GetPosition(), m_currentNoiseRadius);

			// 動き出した瞬間に1歩目を鳴らし、その後は間隔ごとに鳴らす。
			const float interval = isRunning ? m_runStepInterval : m_walkStepInterval;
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
				++m_stepCount;
				Engine::Manager::AudioManager::Instance().Play(
					m_sound, isRunning ? m_runStepVolume : m_walkStepVolume);
			}
		}

		void PlayerFootsteps::Uninit()
		{
			Engine::DebugUI::UnregisterDebugFunction(m_debugFunctionId);
			m_debugFunctionId = Engine::InvalidDebugFunctionId;
			m_controller = nullptr;
			m_transform = nullptr;
			m_sound.reset();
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

		void PlayerFootsteps::DrawDebugUI()
		{
			// 物音を出している間だけ、届く範囲を床の上に円で示す。
			ImDrawList* drawList = ImGui::GetBackgroundDrawList();
			if (!drawList || !m_transform || m_currentNoiseRadius <= 0.0f) {
				return;
			}
			const Engine::Vector3 center =
				m_transform->GetPosition() + Engine::Vector3(0.0f, NoiseCircleHeight, 0.0f);
			const float thickness = 2.0f * Utility::GetUiScale();
			ImVec2 previous;
			bool hasPrevious = false;
			for (int index = 0; index <= NoiseCircleSegments; ++index) {
				const float angle = Engine::PI * 2.0f * static_cast<float>(index) / static_cast<float>(NoiseCircleSegments);
				ImVec2 current;
				const bool isValid = Utility::ProjectToScreen(
					center + Engine::Vector3(std::sin(angle), 0.0f, std::cos(angle)) * m_currentNoiseRadius, current);
				if (isValid && hasPrevious) {
					drawList->AddLine(previous, current, NoiseCircleColor, thickness);
				}
				previous = current;
				hasPrevious = isValid;
			}
		}

		void PlayerFootsteps::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			float walking = m_walkNoiseRadius;
			float running = m_runNoiseRadius;
			bool changed = visitor.Float("walkNoiseRadius", "歩きの物音の半径", walking, { 0.0f, 600.0f, "%.0f" });
			changed |= visitor.Float("runNoiseRadius", "走りの物音の半径", running, { 0.0f, 600.0f, "%.0f" });
			if (changed) {
				SetNoiseRadii(walking, running);
			}
			walking = m_walkStepInterval;
			running = m_runStepInterval;
			changed = visitor.Float("walkStepInterval", "歩きの足音の間隔（秒）", walking, { 0.05f, 2.0f, "%.2f" });
			changed |= visitor.Float("runStepInterval", "走りの足音の間隔（秒）", running, { 0.05f, 2.0f, "%.2f" });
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
		}
	} // namespace Component
} // namespace Game
