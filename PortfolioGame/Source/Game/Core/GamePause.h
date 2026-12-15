//! @file GamePause.h
//! @brief ゲームを一時停止しているかを持つGamePause

#pragma once

namespace Game {
	//! ゲームを一時停止しているか（ゲーム中の設定画面を開いている間）を持つ。
	//! @detail 止めている間、Game::UpdateはSceneの更新（Sceneの切り替えと一時停止メニューのため）だけを回し、
	//! 粒子・衝突・LateUpdateを飛ばす。GameSceneは一時停止メニューだけを動かし、ほかの物を更新しない。
	class GamePause {
	public:
		//! 一時停止しているかを返す。
		//! @retval true  一時停止している
		//! @retval false 動いている
		static bool IsPaused() noexcept { return s_isPaused; }
		//! 一時停止するかを設定する。
		//! @param [in] paused trueで一時停止する
		static void SetPaused(bool paused) noexcept { s_isPaused = paused; }

	private:
		static inline bool s_isPaused = false;	//!< 一時停止しているか
	};
} // namespace Game
