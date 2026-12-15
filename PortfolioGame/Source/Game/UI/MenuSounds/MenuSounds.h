//! @file MenuSounds.h
//! @brief メニューの音（タイトル・一時停止・ゲームオーバー・クリア・設定画面で共通）を鳴らす関数
//! @detail 鳴らす時にAudioManagerから音を受け取る（同じファイルは一度だけ読まれる）。音が無ければ鳴らさない。

#pragma once

namespace Game {
	namespace UI {
		namespace MenuSounds {
			//  選んでいる項目を動かした時の音を鳴らす。
			void PlayMove();
			//  項目を決めた時の音（選択音と同じ音）を鳴らす。
			void PlayConfirm();
			//  設定画面で値（高・中・低、入り切り、スライダーの刻み）を切り替えた時の音を鳴らす。
			void PlayChange();
		} // namespace MenuSounds
	} // namespace UI
} // namespace Game
