#include "StageAmbience.h"

#include <utility>

#include "../../../Engine/Manager/AudioManager/AudioManager.h"

namespace Game {
	namespace Component {
		StageAmbience::StageAmbience(std::filesystem::path soundPath, float volume) noexcept
			: m_soundPath(std::move(soundPath)),
			m_volume(volume)
		{
		}

		void StageAmbience::Init()
		{
			Engine::Manager::AudioManager& audio = Engine::Manager::AudioManager::Instance();
			// 波形はAudioManagerが持ち、鳴っている間は離さないので、ここでは持たない。
			// 環境音として鳴らす（設定画面の「環境音の音量」が掛かる）。
			m_voiceId = audio.PlayLoop(audio.Load(m_soundPath), m_volume, Engine::Manager::SoundCategory::Ambience);
		}

		void StageAmbience::Uninit()
		{
			Engine::Manager::AudioManager::Instance().Stop(m_voiceId);
			m_voiceId = 0;
		}
	} // namespace Component
} // namespace Game
