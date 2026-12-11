#include "MenuSounds.h"

#include <filesystem>
#include <system_error>

#include "../../../Engine/Manager/AudioManager/AudioManager.h"

namespace Game {
	namespace UI {
		namespace MenuSounds {
			namespace {
				// 選択を動かした時の音、決めた時の音、値を切り替えた時の音。大きさは0～1（これに効果音の音量が掛かる）。
				constexpr const char* MoveSoundPath = "Assets/Sounds/UI_Move.wav";
				constexpr const char* ConfirmSoundPath = "Assets/Sounds/UI_Confirm.wav";
				constexpr const char* ChangeSoundPath = "Assets/Sounds/UI_Change.wav";
				constexpr float MoveVolume = 0.6f;
				constexpr float ConfirmVolume = 0.7f;
				constexpr float ChangeVolume = 0.6f;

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

			void PlayChange()
			{
				PlayIfExists(ChangeSoundPath, ChangeVolume);
			}
		} // namespace MenuSounds
	} // namespace UI
} // namespace Game
