#include "SoundVariations.h"

#include <string>
#include <system_error>
#include <utility>

#include "../../../Engine/Manager/AudioManager/AudioManager.h"

namespace Game {
	namespace Utility {
		namespace {
			constexpr int MaxNumberedSounds = 16;
		}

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

		void SoundVariations::Reset() noexcept
		{
			m_sounds.clear();
			m_lastIndex = static_cast<std::size_t>(-1);
		}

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
