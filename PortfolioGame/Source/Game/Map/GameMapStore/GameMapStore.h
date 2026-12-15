//! @file GameMapStore.h
//! @brief 読んだマップをゲームの終わりまで持つGameMapStore

#pragma once

#include <map>
#include <memory>
#include <string>

#include "../GameMap/GameMap.h"
#include "../../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Map {
		//! 読んだマップを、パスごとにゲームの終わりまで持つ。
		//! @detail Sceneはマップを持たずにここから借りるので、F1やリトライでSceneを作り直しても、まだ保存していない編集が残る。
		class GameMapStore final : public Engine::NonCopyable {
		public:
			//! ただ1つのGameMapStoreを返す。
			//! @return ただ1つのGameMapStore
			static GameMapStore& Instance()
			{
				static GameMapStore instance;
				return instance;
			}

			//  pathのマップを返す。初めて頼まれた時に作る（読み込みはGameMap::EnsureLoadedで行う）。
			//! @param [in] path マップのファイルの場所
			//! @return pathのマップ。ゲームの終わりまで有効
			GameMap& Get(const std::string& path);

		private:
			GameMapStore() = default;

			std::map<std::string, std::unique_ptr<GameMap>> m_maps;	//!< パスごとのマップ
		};
	} // namespace Map
} // namespace Game
