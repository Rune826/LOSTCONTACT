#pragma once

namespace Game {
	// ゲームを一時停止しているか（ゲーム中の設定画面を開いている間）。
	// 止めている間、Game::UpdateはSceneの更新（Sceneの切り替えと一時停止メニューのため）だけを回し、
	// 粒子・衝突・LateUpdateを飛ばす。GameSceneは一時停止メニューだけを動かし、ほかの物を更新しない。
	class GamePause {
	public:
		static bool IsPaused() noexcept { return s_isPaused; }
		static void SetPaused(bool paused) noexcept { s_isPaused = paused; }

	private:
		static inline bool s_isPaused = false;
	};
} // namespace Game
