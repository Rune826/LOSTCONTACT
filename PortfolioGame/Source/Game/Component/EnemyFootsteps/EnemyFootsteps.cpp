//! @file EnemyFootsteps.cpp
//! @brief EnemyFootstepsコンポーネントの実装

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
			//! PlayerとEnemyの水平距離がこれ以下の時は、左右を決めない（真ん中で鳴らす）。
			//! @detail ほぼ重なっている時に、左右が大きく振れないようにする。
			constexpr float CenterPanDistance = 1.0f;

			//----------------------------------------------------------------------------
			//! 2点の水平距離（高さを見ない）の2乗を返す。
			//! @param [in] a 1つ目の点
			//! @param [in] b 2つ目の点
			//! @return XZ平面での距離の2乗
			//----------------------------------------------------------------------------
			float HorizontalDistanceSquared(const Engine::Vector3& a, const Engine::Vector3& b) noexcept
			{
				const float dx = a.x - b.x;
				const float dz = a.z - b.z;
				return dx * dx + dz * dz;
			}
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのEnemyControllerと見た目、歩きと走りの音を受け取って作る。
		//----------------------------------------------------------------------------
		EnemyFootsteps::EnemyFootsteps(const EnemyController* controller, const CharacterFigure* figure,
			std::vector<std::filesystem::path> walkSoundPaths, std::vector<std::filesystem::path> runSoundPaths) noexcept
			: m_controller(controller),
			m_figure(figure),
			m_walkSoundPaths(std::move(walkSoundPaths)),
			m_runSoundPaths(std::move(runSoundPaths))
		{
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのTransformを探し、足が床に着いた回数の数え始めと、足音の読み込みをする。
		//! @detail EnemyControllerかTransformが無ければ、エラーを出してこのコンポーネントを止める。
		//----------------------------------------------------------------------------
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
			m_walkSounds.Load(m_walkSoundPaths);
			m_runSounds.Load(m_runSoundPaths);
		}

		//----------------------------------------------------------------------------
		//! 見た目がこのフレームに足を床へ着けていたら、1歩ぶん鳴らす。
		//! @detail 見た目の後に動くよう、LateUpdateで行う。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 聞く人からの距離と向きで、大きさと左右を決めて1歩ぶん鳴らす。
		//! @detail 聞く人が無い時と、聞こえる距離の外の時は鳴らさず、回数も数えない。
		//----------------------------------------------------------------------------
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

			// 左右：カメラの右向き（水平）と、PlayerからEnemyへの向きの内積。カメラが無ければ真ん中。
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
			// 前と違う1本を選んで鳴らす。
			Engine::Manager::AudioManager::Instance().PlayPanned(isRunning ? m_runSounds.Next() : m_walkSounds.Next(), volume, pan);
		}

		//----------------------------------------------------------------------------
		//! ほかのComponentへの参照を手放し、読み込んだ足音を捨てる。
		//----------------------------------------------------------------------------
		void EnemyFootsteps::Uninit()
		{
			m_controller = nullptr;
			m_figure = nullptr;
			m_transform = nullptr;
			m_listener = nullptr;
			m_camera = nullptr;
			m_walkSounds.Reset();
			m_runSounds.Reset();
		}

		//----------------------------------------------------------------------------
		//! 足音を聞く人と、左右を決めるカメラを設定する。
		//----------------------------------------------------------------------------
		void EnemyFootsteps::SetListener(const Engine::Component::Transform* listener, const PlayerCamera* camera) noexcept
		{
			m_listener = listener;
			m_camera = camera;
		}

		//----------------------------------------------------------------------------
		//! 聞こえる距離を設定する。
		//! @detail 負か有限でない値は受け付けない。
		//----------------------------------------------------------------------------
		void EnemyFootsteps::SetAudibleDistance(float distance) noexcept
		{
			if (std::isfinite(distance) && distance >= 0.0f) {
				m_audibleDistance = distance;
			}
		}

		//----------------------------------------------------------------------------
		//! 歩きと走りの足音の大きさを設定する。
		//! @detail どちらかが負か有限でなければ、どちらも変えない。
		//----------------------------------------------------------------------------
		void EnemyFootsteps::SetStepVolumes(float walking, float running) noexcept
		{
			if (std::isfinite(walking) && walking >= 0.0f && std::isfinite(running) && running >= 0.0f) {
				m_walkStepVolume = walking;
				m_runStepVolume = running;
			}
		}

		//----------------------------------------------------------------------------
		//! 起きていて、positionから聞こえる距離の内にいるかを返す。
		//! @detail ミニマップが、点を出すEnemyを選ぶのに使う。高さは見ない。
		//----------------------------------------------------------------------------
		bool EnemyFootsteps::IsAudibleFrom(const Engine::Vector3& position) const noexcept
		{
			if (!m_transform || !m_controller || m_controller->IsSleeping() || !(m_audibleDistance > 0.0f)) {
				return false;
			}
			return HorizontalDistanceSquared(m_transform->GetPosition(), position) < m_audibleDistance * m_audibleDistance;
		}

		//----------------------------------------------------------------------------
		//! 足音の聞こえる距離と大きさを、Enemyの調整値としてvisitorへ渡す。
		//! @detail 値はPropertyScope::Kind（種類ごとの値）で渡す。受け取った値はSetterを通して確かめる。
		//----------------------------------------------------------------------------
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
