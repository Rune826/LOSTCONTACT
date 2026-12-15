//! @file DiagnosticRun.h
//! @brief 起動引数で頼まれた診断の、始まりと「始められない」時の後始末をまとめる関数
//! @detail 診断は `--selftest`（自己検証）・`--stagecheck`（ステージの検査）・`--perf`（性能の計測）の3つ。
//! 結果ファイルと終了のしかたを、3つの診断で揃えるためにまとめている。

#pragma once

#include <string>

namespace Game {
	namespace Utility {
		namespace DiagnosticRun {
			//  頼まれた診断の結果ファイルの名前を返す。
			//! @return 結果ファイルの名前。頼まれていなければnullptr（複数あれば `--selftest` → `--stagecheck` → `--perf` の順）
			const char* GetRequestedResultFile() noexcept;
			//  前回の結果ファイルを消す（Game::Initで1回）。
			void ClearPreviousResult();
			//  診断を始められない時に、結果ファイルへ理由を書き、通常の終了と同じ経路で閉じる。
			//! @param [in] reason 始められない理由（結果ファイルとログに出す）
			void Abort(const std::string& reason);
		} // namespace DiagnosticRun
	} // namespace Utility
} // namespace Game
