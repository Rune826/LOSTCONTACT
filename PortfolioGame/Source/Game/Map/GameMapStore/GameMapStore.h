#pragma once

#include <map>
#include <memory>
#include <string>

#include "../GameMap/GameMap.h"
#include "../../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Map {
		// 読んだマップを、パスごとにゲームの終わりまで持つ。
		// Sceneはマップを持たずにここから借りるので、F1やリトライでSceneを作り直しても、まだ保存していない編集が残る。
		class GameMapStore final : public Engine::NonCopyable {
		public:
			static GameMapStore& Instance()
			{
				static GameMapStore instance;
				return instance;
			}

			// pathのマップ。初めて頼まれた時に作る（読み込みはGameMap::EnsureLoadedで行う）。
			GameMap& Get(const std::string& path);

		private:
			GameMapStore() = default;

			std::map<std::string, std::unique_ptr<GameMap>> m_maps;
		};
	} // namespace Map
} // namespace Game
