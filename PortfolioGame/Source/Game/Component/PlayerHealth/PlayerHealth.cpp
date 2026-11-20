#include "PlayerHealth.h"

#include <algorithm>
#include <cmath>
#include <cwchar>

#include <Windows.h>

#include "../PlayerController/PlayerController.h"
#include "../PlayerHiding/PlayerHiding.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Utility/Debug.h"

namespace Game {
	namespace Component {
		namespace {
			// 1フレームでこれより速く動いたら、置き直し（リトライ・隠れ場所の出入り・自己検証）とみなして速さを0として扱う（CharacterFigureと同じ）。
			constexpr float TeleportSpeed = 400.0f;
			// 実際に動いた速さを均す秒数。押し合いなどで1フレームだけ出る速さで、警備兵の狙いが揺れないようにする。
			constexpr float VelocitySmoothingSeconds = 0.1f;

			// 起動引数の --health=数値（確認用）。体力をその値に固定して、画面の血と赤みの出方を見る。無ければ負。
			float ReadFixedHealth() noexcept
			{
				constexpr const wchar_t* Option = L"--health=";
				const wchar_t* commandLine = GetCommandLineW();
				const wchar_t* found = commandLine ? std::wcsstr(commandLine, Option) : nullptr;
				if (!found) {
					return -1.0f;
				}
				const float value = static_cast<float>(std::wcstod(found + std::wcslen(Option), nullptr));
				return std::isfinite(value) && value >= 0.0f ? value : -1.0f;
			}

			bool IsFiniteNonNegative(float value) noexcept
			{
				return std::isfinite(value) && value >= 0.0f;
			}
		}

		PlayerHealth::PlayerHealth(const PlayerController* controller, const PlayerHiding* hiding) noexcept
			: m_controller(controller),
			m_hiding(hiding)
		{
		}

		void PlayerHealth::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_controller || !m_transform) {
				Engine::LogError("PlayerHealthにはPlayerControllerとTransformが必要です。");
				SetActive(false);
				return;
			}
			// Sceneを作り直すたびに、体力は最大から始める（リトライ）。
			ResetHealth();
			m_fixedHealth = ReadFixedHealth();
			m_hasPreviousPosition = false;
			m_velocity = Engine::Vector3::Zero;
			m_lastDamage = Damage{};
		}

		void PlayerHealth::LateUpdate(float deltaTime)
		{
			if (!m_transform || !m_controller || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			// 押し戻し後に実際に動いた水平の速さ。
			const Engine::Vector3 position = m_transform->GetPosition();
			Engine::Vector3 velocity = Engine::Vector3::Zero;
			if (m_hasPreviousPosition) {
				velocity = Engine::Vector3(position.x - m_previousPosition.x, 0.0f, position.z - m_previousPosition.z) / deltaTime;
				const float speed = velocity.Length();
				if (!std::isfinite(speed) || speed > TeleportSpeed) {
					velocity = Engine::Vector3::Zero;
				}
			}
			m_previousPosition = position;
			m_hasPreviousPosition = true;
			m_velocity += (velocity - m_velocity) * (1.0f - std::exp(-deltaTime / VelocitySmoothingSeconds));

			// 隠れ場所の中は、止まっている扱い（入る・出る時に立ち位置がそろえられるが、動いた事にはしない）。
			const bool isHidden = m_hiding && m_hiding->IsHidden();
			m_motionSpeed = isHidden ? 0.0f : (std::max)(velocity.Length(), m_controller->GetIntendedSpeed());
			m_regenRate = 0.0f;
			// 確認用に体力を固定している間は、戻りも減りもさせずに、その値へ合わせ続ける。
			if (m_fixedHealth >= 0.0f) {
				m_health = (std::min)(m_fixedHealth, m_maxHealth);
				return;
			}
			if (m_isDown) {
				return;
			}
			if (m_regenDelayTimer > 0.0f) {
				m_regenDelayTimer = (std::max)(0.0f, m_regenDelayTimer - deltaTime);
				return;
			}
			if (m_health < m_maxHealth) {
				m_regenRate = ComputeRegenRate(m_motionSpeed);
				m_health = (std::min)(m_maxHealth, m_health + m_regenRate * deltaTime);
			}
		}

		void PlayerHealth::Uninit()
		{
			m_controller = nullptr;
			m_hiding = nullptr;
			m_transform = nullptr;
			m_hasPreviousPosition = false;
			m_isDown = false;
			m_isInvulnerable = false;
		}

		bool PlayerHealth::ApplyDamage(float amount, const Engine::Vector3& sourcePosition) noexcept
		{
			if (m_isDown || m_isInvulnerable || !std::isfinite(amount) || amount <= 0.0f || m_health <= 0.0f) {
				return false;
			}
			const float before = m_health;
			m_health = (std::max)(0.0f, m_health - amount);
			m_regenDelayTimer = m_regenDelaySeconds;
			m_lastDamage.Amount = before - m_health;
			m_lastDamage.Source = sourcePosition;
			++m_lastDamage.Count;
			return true;
		}

		void PlayerHealth::SetHealth(float health) noexcept
		{
			if (!std::isfinite(health)) {
				return;
			}
			m_health = std::clamp(health, 0.0f, m_maxHealth);
			m_regenDelayTimer = 0.0f;
			m_isDown = false;
		}

		void PlayerHealth::ResetHealth() noexcept
		{
			SetHealth(m_maxHealth);
		}

		float PlayerHealth::ComputeRegenRate(float speed) const noexcept
		{
			if (!std::isfinite(speed) || speed <= 0.0f || !m_controller) {
				return m_regenStill;
			}
			// 止まる（0）→ 歩きの速さ → 走りの速さ、の3点を直線で結ぶ。しゃがみ歩き・匍匐は歩きより遅いので、止まると歩きの間になる。
			const float walkSpeed = m_controller->GetMoveSpeed();
			const float runSpeed = (std::max)(m_controller->GetRunSpeed(), walkSpeed);
			if (walkSpeed > 0.0f && speed <= walkSpeed) {
				return m_regenStill + (m_regenWalk - m_regenStill) * (speed / walkSpeed);
			}
			if (runSpeed > walkSpeed && speed < runSpeed) {
				return m_regenWalk + (m_regenRun - m_regenWalk) * ((speed - walkSpeed) / (runSpeed - walkSpeed));
			}
			return m_regenRun;
		}

		void PlayerHealth::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			float maxHealth = m_maxHealth;
			if (visitor.Float("maxHealth", "体力の最大", maxHealth, { 1.0f, 500.0f, "%.0f" }) && std::isfinite(maxHealth) && maxHealth > 0.0f) {
				// 最大を変えたら、今の体力も同じ割合で付いて行かせる（満タンなら満タンのまま）。
				const float ratio = GetRatio();
				m_maxHealth = maxHealth;
				m_health = m_maxHealth * ratio;
			}
			using Engine::Editor::ReflectFloat;
			const auto setNonNegative = [](float& target) {
				return [&target](float value) {
					if (IsFiniteNonNegative(value)) {
						target = value;
					}
				};
			};
			ReflectFloat(visitor, "regenDelaySeconds", "撃たれてから戻り始めるまでの秒数", m_regenDelaySeconds, { 0.0f, 20.0f, "%.1f" }, setNonNegative(m_regenDelaySeconds));
			ReflectFloat(visitor, "regenStill", "止まっている時に1秒で戻る体力", m_regenStill, { 0.0f, 100.0f, "%.1f" }, setNonNegative(m_regenStill));
			ReflectFloat(visitor, "regenWalk", "歩いている時に1秒で戻る体力", m_regenWalk, { 0.0f, 100.0f, "%.1f" }, setNonNegative(m_regenWalk));
			ReflectFloat(visitor, "regenRun", "走っている時に1秒で戻る体力", m_regenRun, { 0.0f, 100.0f, "%.1f" }, setNonNegative(m_regenRun));
		}
	} // namespace Component
} // namespace Game
