//! @file MenuSounds.cpp
//! @brief メニューの音を鳴らす関数の実装

#include "MenuSounds.h"

#include <filesystem>
#include <system_error>

#include "../../../Engine/Manager/AudioManager/AudioManager.h"

namespace Game {
	namespace UI {
		namespace MenuSounds {
			namespace {
				//! 選択を動かした時・決めた時の音（同じ音）のファイル。
				constexpr const char* MoveSoundPath = "Assets/Sounds/UI_Move.wav";
				//! 値を切り替えた時の音のファイル。
				constexpr const char* ChangeSoundPath = "Assets/Sounds/UI_Change.wav";
				//! 選択を動かした時・決めた時の音の大きさ。
				//! @detail 大きさは0～1（これに効果音の音量が掛かる）。
				constexpr float MoveVolume = 0.6f;
				//! 値を切り替えた時の音の大きさ。
				//! @detail 大きさは0～1（これに効果音の音量が掛かる）。
				constexpr float ChangeVolume = 0.6f;

				//----------------------------------------------------------------------------
				//! 音のファイルがあれば、AudioManagerから受け取って鳴らす。
				//! @param [in] path   音のファイル
				//! @param [in] volume 大きさ（0～1。これに効果音の音量が掛かる）
				//----------------------------------------------------------------------------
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

			//----------------------------------------------------------------------------
			//! 選んでいる項目を動かした時の音を鳴らす。
			//----------------------------------------------------------------------------
			void PlayMove()
			{
				PlayIfExists(MoveSoundPath, MoveVolume);
			}

			//----------------------------------------------------------------------------
			//! 項目を決めた時の音（選択音と同じ音）を鳴らす。
			//----------------------------------------------------------------------------
			void PlayConfirm()
			{
				// 決めた時も、選択音と同じ音を同じ大きさで鳴らす。
				PlayIfExists(MoveSoundPath, MoveVolume);
			}

			//----------------------------------------------------------------------------
			//! 設定画面で値（高・中・低、入り切り、スライダーの刻み）を切り替えた時の音を鳴らす。
			//----------------------------------------------------------------------------
			void PlayChange()
			{
				PlayIfExists(ChangeSoundPath, ChangeVolume);
			}
		} // namespace MenuSounds
	} // namespace UI
} // namespace Game
