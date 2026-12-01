#include "GameMapStore.h"

namespace Game {
	namespace Map {
		GameMap& GameMapStore::Get(const std::string& path)
		{
			std::unique_ptr<GameMap>& map = m_maps[path];
			if (!map) {
				map = std::make_unique<GameMap>(path);
			}
			return *map;
		}
	} // namespace Map
} // namespace Game
