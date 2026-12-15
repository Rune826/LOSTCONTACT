//! @file SoundVariations.h
//! @brief 同じ種類の音を何本か持ち、鳴らすたびに前と違う1本を選ぶSoundVariations

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

namespace Engine {
	namespace Resource {
		class SoundResource;
	}
}

namespace Game {
	namespace Utility {
		//! 同じ種類の音を何本か持ち、鳴らすたびに前と違う1本を選ぶ。
		//! @detail 足音のように続けて鳴らす音が、同じ音の繰り返しに聞こえないようにする。
		//! 選び方は決まった種から作る疑似乱数なので、同じ順に呼べば同じ順に選ぶ（自己検証の結果が変わらない）。
		class SoundVariations final {
		public:
			//  「stem_1.wav」「stem_2.wav」…と、番号の続く限りあるファイルを集める。
			//! @param [in] stem 番号と拡張子の前までのパス
			//! @return 見つかったファイルのパス（番号の順）。1が無ければ空
			static std::vector<std::filesystem::path> FindNumbered(const std::filesystem::path& stem);

			//  pathsの音をAudioManagerで読む。
			//! @param [in] paths 読む音のパス。読めなかった音は飛ばす
			void Load(const std::vector<std::filesystem::path>& paths);
			//  読んだ音を手放す。
			void Reset() noexcept;

			//  次に鳴らす1本を返す。
			//! @return 次に鳴らす音。読めた音が無ければnullptr
			std::shared_ptr<Engine::Resource::SoundResource> Next() noexcept;

			//! 読めた音の本数を返す。
			//! @return 読めた音の本数
			std::size_t GetCount() const noexcept { return m_sounds.size(); }

		private:
			std::vector<std::shared_ptr<Engine::Resource::SoundResource>> m_sounds;	//!< 読めた音
			//! 直前に選んだ番号。まだ選んでいなければ、本数以上の値。
			std::size_t m_lastIndex = static_cast<std::size_t>(-1);
			//! 疑似乱数（xorshift32）の状態。0にはしない。
			std::uint32_t m_state = 0x9E3779B9u;
		};
	} // namespace Utility
} // namespace Game
