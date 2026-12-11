#include "MenuSounds.h"

#include <filesystem>
#include <system_error>

#include "../../../Engine/Manager/AudioManager/AudioManager.h"

namespace Game {
	namespace UI {
		namespace MenuSounds {
			namespace {
				// 選択を動かした時の音と、決めた時の音。大きさは0～1（これに効果音の音量が掛かる）。
				constexpr const char* MoveSoundPath = "Assets/Sounds/UI_Move.wav";
				constexpr const char* ConfirmSoundPath = "Assets/Sounds/UI_Confirm.wav";
				constexpr float MoveVolume = 0.6f;
				constexpr float ConfirmVolume = 0.7f;

				void PlayIfExists(const char* path, float volume)
				{
					// 波形は持ち続けない（AudioManagerが持つ。Uninitの後に古い物を使わないように、毎回受け取る）。
					std::error_code error;
					if (!std::filesystem::exists(path, error)) {
						return;
					}
					Engine::Manager::AudioManager& audio = Engine::Manager::AudioManager::Instance();
					audio.Play(audio.Load(path), volume);
				}
			}

			void PlayMove()
			{
				PlayIfExists(MoveSoundPath, MoveVolume);
			}

			void PlayConfirm()
			{
				PlayIfExists(ConfirmSoundPath, ConfirmVolume);
			}
		} // namespace MenuSounds
	} // namespace UI
} // namespace Game
