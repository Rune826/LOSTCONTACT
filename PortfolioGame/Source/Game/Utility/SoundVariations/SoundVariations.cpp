//! @file SoundVariations.cpp
//! @brief SoundVariationsの実装

#include "SoundVariations.h"

#include <string>
#include <system_error>
#include <utility>

#include "../../../Engine/Manager/AudioManager/AudioManager.h"

namespace Game {
	namespace Utility {
		namespace {
			constexpr int MaxNumberedSounds = 16;	//!< FindNumberedで集める番号の最大（多くて16本）
		}

		//----------------------------------------------------------------------------
		//! 「stem_1.wav」「stem_2.wav」…と、番号の続く限りあるファイルを集める。
		//! @detail 1が無ければ空。多くて16本。
		//! 取り込みの道具（Tools/import_sounds.py）が、1歩ずつ切り出した足音をこの名前で書き出す。
		//----------------------------------------------------------------------------
		std::vector<std::filesystem::path> SoundVariations::FindNumbered(const std::filesystem::path& stem)
		{
			std::vector<std::filesystem::path> paths;
			for (int number = 1; number <= MaxNumberedSounds; ++number) {
				std::filesystem::path path = stem;
				path += "_" + std::to_string(number) + ".wav";
				std::error_code error;
				if (!std::filesystem::exists(path, error)) {
					break;
				}
				paths.push_back(std::move(path));
			}
			return paths;
		}

		//----------------------------------------------------------------------------
		//! pathsの音をAudioManagerで読む。
		//! @detail 前に読んだ音は手放してから読む。読めなかった音は飛ばす（全部読めなければ、Nextはnullptrを返す）。
		//----------------------------------------------------------------------------
		void SoundVariations::Load(const std::vector<std::filesystem::path>& paths)
		{
			Reset();
			for (const std::filesystem::path& path : paths) {
				std::shared_ptr<Engine::Resource::SoundResource> sound = Engine::Manager::AudioManager::Instance().Load(path);
				if (sound) {
					m_sounds.push_back(std::move(sound));
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 読んだ音を手放す。
		//! @detail 直前に選んだ番号も「まだ選んでいない」に戻す。疑似乱数の状態は戻さない。
		//----------------------------------------------------------------------------
		void SoundVariations::Reset() noexcept
		{
			m_sounds.clear();
			m_lastIndex = static_cast<std::size_t>(-1);
		}

		//----------------------------------------------------------------------------
		//! 次に鳴らす1本を返す。
		//! @detail 2本以上あれば、直前と同じ物は選ばない。
		//----------------------------------------------------------------------------
		std::shared_ptr<Engine::Resource::SoundResource> SoundVariations::Next() noexcept
		{
			const std::size_t count = m_sounds.size();
			if (count == 0) {
				return nullptr;
			}
			if (count == 1) {
				m_lastIndex = 0;
				return m_sounds.front();
			}
			// xorshift32。
			m_state ^= m_state << 13;
			m_state ^= m_state >> 17;
			m_state ^= m_state << 5;
			// 直前の番号を飛ばし、残りの count - 1 本から選ぶ。
			std::size_t index = m_state % count;
			if (m_lastIndex < count) {
				index = (m_lastIndex + 1 + m_state % (count - 1)) % count;
			}
			m_lastIndex = index;
			return m_sounds[index];
		}
	} // namespace Utility
} // namespace Game
