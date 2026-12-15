//! @file SceneType.h
//! @brief ゲーム内で切り替えるシーンの種類

#pragma once

namespace Game {
	namespace Scene {
		//! ゲーム内で切り替えるシーンの種類。
		enum class SceneType {
			None,   //!< 切り替え要求なし。
			Title,  //!< タイトル画面。
			Game,   //!< プレイ画面。
			Clear,  //!< クリア画面。
			Ending, //!< 終了画面。現在はFactory未実装。
		};
	} // namespace Scene
} // namespace Game
