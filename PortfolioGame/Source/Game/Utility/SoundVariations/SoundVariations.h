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
		// 同じ種類の音を何本か持ち、鳴らすたびに前と違う1本を選ぶ（足音のように続けて鳴らす音が、同じ音の繰り返しに聞こえないようにする）。
		// 選び方は決まった種から作る疑似乱数なので、同じ順に呼べば同じ順に選ぶ（自己検証の結果が変わらない）。
		class SoundVariations final {
		public:
			// 「stem_1.wav」「stem_2.wav」…と、番号の続く限りあるファイルを集める（1 が無ければ空。多くて 16 本）。
			// 取り込みの道具（Tools/import_sounds.py）が、1 歩ずつ切り出した足音をこの名前で書き出す。
			static std::vector<std::filesystem::path> FindNumbered(const std::filesystem::path& stem);

			// paths の音を AudioManager で読む。読めなかった音は飛ばす（全部読めなければ、Next は nullptr を返す）。
			void Load(const std::vector<std::filesystem::path>& paths);
			// 読んだ音を手放す。
			void Reset() noexcept;

			// 次に鳴らす1本。2本以上あれば、直前と同じ物は選ばない。読めた音が無ければ nullptr。
			std::shared_ptr<Engine::Resource::SoundResource> Next() noexcept;

			// 読めた音の本数。
			std::size_t GetCount() const noexcept { return m_sounds.size(); }

		private:
			std::vector<std::shared_ptr<Engine::Resource::SoundResource>> m_sounds;
			// 直前に選んだ番号。まだ選んでいなければ、本数以上の値。
			std::size_t m_lastIndex = static_cast<std::size_t>(-1);
			// 疑似乱数（xorshift32）の状態。0にはしない。
			std::uint32_t m_state = 0x9E3779B9u;
		};
	} // namespace Utility
} // namespace Game
