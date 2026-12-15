//! @file StageAmbience.cpp
//! @brief StageAmbienceコンポーネントの実装

#include "StageAmbience.h"

#include <utility>

#include "../../../Engine/Manager/AudioManager/AudioManager.h"

namespace Game {
	namespace Component {
		//----------------------------------------------------------------------------
		//! 鳴らす音のファイルと大きさを受け取って作る。
		//----------------------------------------------------------------------------
		StageAmbience::StageAmbience(std::filesystem::path soundPath, float volume) noexcept
			: m_soundPath(std::move(soundPath)),
			m_volume(volume)
		{
		}

		//----------------------------------------------------------------------------
		//! 環境音を読み込み、繰り返し鳴らし始める。
		//----------------------------------------------------------------------------
		void StageAmbience::Init()
		{
			Engine::Manager::AudioManager& audio = Engine::Manager::AudioManager::Instance();
			// 波形はAudioManagerが持ち、鳴っている間は離さないので、ここでは持たない。
			// 環境音として鳴らす（設定画面の「環境音の音量」が掛かる）。
			m_voiceId = audio.PlayLoop(audio.Load(m_soundPath), m_volume, Engine::Manager::SoundCategory::Ambience);
		}

		//----------------------------------------------------------------------------
		//! 鳴らしている環境音を止める（Sceneを抜けた時）。
		//----------------------------------------------------------------------------
		void StageAmbience::Uninit()
		{
			Engine::Manager::AudioManager::Instance().Stop(m_voiceId);
			m_voiceId = 0;
		}
	} // namespace Component
} // namespace Game
