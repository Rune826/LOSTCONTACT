//! @file PlayerFootsteps.cpp
//! @brief PlayerFootstepsコンポーネントの実装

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
			//! デバッグ表示の、物音が届く範囲の円の分割数。
			constexpr int NoiseCircleSegments = 32;
			//! 物音が届く範囲の円を描く、足元からの高さ。
			constexpr float NoiseCircleHeight = 2.0f;
			//! 物音が届く範囲の円の色。
			constexpr ImU32 NoiseCircleColor = IM_COL32(120, 200, 255, 200);

			//----------------------------------------------------------------------------
			//! 値が有限で、0より大きいかを調べる。
			//! @param [in] value 調べる値
			//! @retval true  有限で0より大きい
			//! @retval false 0以下か、有限でない
			//----------------------------------------------------------------------------
			bool IsFinitePositive(float value) noexcept
			{
				return std::isfinite(value) && value > 0.0f;
			}
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのPlayerControllerと、歩きと走りの音を受け取って作る。
		//----------------------------------------------------------------------------
		PlayerFootsteps::PlayerFootsteps(PlayerController* controller, std::vector<std::filesystem::path> walkSoundPaths,
			std::vector<std::filesystem::path> runSoundPaths) noexcept
			: m_controller(controller),
			m_walkSoundPaths(std::move(walkSoundPaths)),
			m_runSoundPaths(std::move(runSoundPaths))
		{
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのTransformを探し、歩きと走りの音を読む。
		//! @detail PlayerControllerかTransformが無ければ、エラーを出してこのコンポーネントを止める。
		//----------------------------------------------------------------------------
		void PlayerFootsteps::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_controller || !m_transform) {
				Engine::LogError("PlayerFootstepsにはPlayerControllerとTransformが必要です。");
				SetActive(false);
				return;
			}
			// 音が読めなくても、Enemyが聞く物音は出し続ける。
			m_walkSounds.Load(m_walkSoundPaths);
			m_runSounds.Load(m_runSoundPaths);
		}

		//----------------------------------------------------------------------------
		//! Playerの動き方から歩き方を決め、Enemyが聞く物音を出す。
		//! @detail 見た目が無い時は、ここで一定の間隔ごとに足音も鳴らす（見た目がある時はLateUpdateで鳴らす）。
		//----------------------------------------------------------------------------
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
			// しゃがみ歩きは、Enemyが聞く物音を出さない（スピーカーの足音だけ小さく鳴らす）。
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

		//----------------------------------------------------------------------------
		//! 見た目がこのフレームに足が床に着いたと数えていれば、足音を1歩鳴らす。
		//! @detail 見た目の足の運びに合わせない時は何もしない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 見た目の足の運びに合わせて鳴らすかを返す。
		//----------------------------------------------------------------------------
		bool PlayerFootsteps::FollowsFigure() const noexcept
		{
			return m_figure && m_figure->IsActive() && m_figure->TracksFootContacts();
		}

		//----------------------------------------------------------------------------
		//! 1歩ぶんの足音を鳴らす（歩き方で、音と音量が違う）。
		//! @detail 鳴らそうとした回数と、その音量を記録する（消音中も数える）。
		//----------------------------------------------------------------------------
		void PlayerFootsteps::PlayStep(Gait gait)
		{
			++m_stepCount;
			// しゃがみ歩きは、歩きの音を小さく鳴らす。
			const float volume = gait == Gait::Run ? m_runStepVolume : (gait == Gait::Crouch ? m_crouchStepVolume : m_walkStepVolume);
			m_lastStepVolume = volume;
			// 前と違う1本を選んで鳴らす。しゃがみ歩きは、歩きの音から選ぶ。
			Engine::Manager::AudioManager::Instance().Play(gait == Gait::Run ? m_runSounds.Next() : m_walkSounds.Next(), volume);
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのComponentへの参照を手放し、読んだ音を外す。
		//----------------------------------------------------------------------------
		void PlayerFootsteps::Uninit()
		{
			m_controller = nullptr;
			m_figure = nullptr;
			m_transform = nullptr;
			m_walkSounds.Reset();
			m_runSounds.Reset();
		}

		//----------------------------------------------------------------------------
		//! 足が床に着いた時を教える見た目を設定する。
		//! @detail 設定するまでに見た目が数えていた回数は、鳴らさずに読み捨てる。
		//----------------------------------------------------------------------------
		void PlayerFootsteps::SetFigure(const CharacterFigure* figure) noexcept
		{
			m_figure = figure;
			m_lastFootContactCount = figure ? figure->GetFootContactCount() : 0;
		}

		//----------------------------------------------------------------------------
		//! 物音の届く半径を設定する。
		//! @detail どちらかが負か有限でなければ、何も変えない。
		//----------------------------------------------------------------------------
		void PlayerFootsteps::SetNoiseRadii(float walking, float running) noexcept
		{
			if (std::isfinite(walking) && walking >= 0.0f && std::isfinite(running) && running >= 0.0f) {
				m_walkNoiseRadius = walking;
				m_runNoiseRadius = running;
			}
		}

		//----------------------------------------------------------------------------
		//! 見た目が無い時に足音を鳴らす間隔を設定する。
		//! @detail どちらかが0以下か有限でなければ、何も変えない。
		//----------------------------------------------------------------------------
		void PlayerFootsteps::SetStepIntervals(float walking, float running) noexcept
		{
			if (IsFinitePositive(walking) && IsFinitePositive(running)) {
				m_walkStepInterval = walking;
				m_runStepInterval = running;
			}
		}

		//----------------------------------------------------------------------------
		//! 足音の音量を設定する。
		//! @detail どちらかが負か有限でなければ、何も変えない。
		//----------------------------------------------------------------------------
		void PlayerFootsteps::SetStepVolumes(float walking, float running) noexcept
		{
			if (std::isfinite(walking) && walking >= 0.0f && std::isfinite(running) && running >= 0.0f) {
				m_walkStepVolume = walking;
				m_runStepVolume = running;
			}
		}

		//----------------------------------------------------------------------------
		//! しゃがみ歩きの足音の音量と、見た目が無い時に鳴らす間隔を設定する。
		//! @detail 音量が負か有限でない・間隔が0以下か有限でない時は、どちらも変えない。
		//----------------------------------------------------------------------------
		void PlayerFootsteps::SetCrouchStep(float volume, float interval) noexcept
		{
			if (std::isfinite(volume) && volume >= 0.0f && IsFinitePositive(interval)) {
				m_crouchStepVolume = volume;
				m_crouchStepInterval = interval;
			}
		}

		//----------------------------------------------------------------------------
		//! 物音の届く範囲を、エディタのギズモとして床の上に描く。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 足音の届く半径・間隔・音量を、Playerの調整値としてvisitorへ渡す。
		//! @detail 値はPropertyScope::Kind（種類ごとの値）で渡す。
		//! 変えた値は、対になる値と一緒にSetterで確かめてから入れる（正しくない値は受け付けない）。
		//----------------------------------------------------------------------------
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
			// しゃがみ歩きの足音（物音は出さないので、Enemyには届かない）。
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
