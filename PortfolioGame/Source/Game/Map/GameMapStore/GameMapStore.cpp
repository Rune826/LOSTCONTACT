//! @file GameMapStore.cpp
//! @brief GameMapStoreの実装

#include "GameMapStore.h"

namespace Game {
	namespace Map {
		//----------------------------------------------------------------------------
		//! pathのマップを返す。初めて頼まれた時に作る（読み込みはGameMap::EnsureLoadedで行う）。
		//----------------------------------------------------------------------------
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
