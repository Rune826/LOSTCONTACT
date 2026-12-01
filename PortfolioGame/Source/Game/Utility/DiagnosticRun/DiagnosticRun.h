#pragma once

#include <string>

namespace Game {
	namespace Utility {
		// 起動引数で頼まれた診断（--selftest 自己検証 / --stagecheck ステージの検査 / --perf 性能の計測）の、
		// 始まりと「始められない」時の後始末をまとめる。結果ファイルと終了のしかたを、3つの診断で揃えるため。
		namespace DiagnosticRun {
			// 頼まれた診断の結果ファイルの名前。頼まれていなければnullptr（複数あれば --selftest → --stagecheck → --perf の順）。
			const char* GetRequestedResultFile() noexcept;
			// 前回の結果ファイルを消す（Game::Initで1回）。始められずに閉じた時に、前回の「合格」を読み違えないように。
			void ClearPreviousResult();
			// 診断を始められない時に、結果ファイルへ「不合格：始められない」と理由を書き、通常の終了と同じ経路で閉じる。
			// 診断を頼まれていなければ何もしない。
			void Abort(const std::string& reason);
		} // namespace DiagnosticRun
	} // namespace Utility
} // namespace Game
