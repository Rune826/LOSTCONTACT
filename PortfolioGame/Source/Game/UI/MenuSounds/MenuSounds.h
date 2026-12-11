#pragma once

namespace Game {
	namespace UI {
		// メニューの音（タイトル・一時停止・ゲームオーバー・クリア・設定画面で共通）。
		// 鳴らす時にAudioManagerから音を受け取る（同じファイルは一度だけ読まれる）。音が無ければ鳴らさない。
		namespace MenuSounds {
			// 選んでいる項目を動かした時の音。
			void PlayMove();
			// 項目を決めた時の音（選択音と同じ音）。
			void PlayConfirm();
			// 設定画面で値（高・中・低、入り切り、スライダーの刻み）を切り替えた時の音。
			void PlayChange();
		} // namespace MenuSounds
	} // namespace UI
} // namespace Game
