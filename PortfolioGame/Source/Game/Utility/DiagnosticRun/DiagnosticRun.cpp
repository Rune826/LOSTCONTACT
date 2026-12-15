//! @file DiagnosticRun.cpp
//! @brief 起動引数で頼まれた診断の、始まりと「始められない」時の後始末の実装

#include "DiagnosticRun.h"

#include <Windows.h>

#include <cwchar>
#include <filesystem>
#include <fstream>
#include <system_error>

#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../../Engine/Utility/LaunchOptions/LaunchOptions.h"

namespace Game {
	namespace Utility {
		namespace DiagnosticRun {
			namespace {
				//! 1つの診断の、起動引数と結果ファイルの名前の組。
				struct Diagnostic {
					const wchar_t* Argument;	//!< 診断を頼む起動引数
					const char* ResultFile;		//!< 結果ファイルの名前
				};

				//! 診断の一覧。並びが、複数頼まれた時に選ぶ順になる。
				//! @detail 結果ファイルの名前は、各診断（SelfTest・StageCheck・PerfProbe）が書く名前と同じ。
				constexpr Diagnostic Diagnostics[] = {
					{ L"--selftest", "selftest_result.txt" },
					{ L"--stagecheck", "stagecheck_result.txt" },
					{ L"--perf", "perf_result.txt" },
				};

				bool s_isAborted = false;	//!< この起動で、もうAbortで結果ファイルを書いたか
			}

			//----------------------------------------------------------------------------
			//! 頼まれた診断の結果ファイルの名前を返す。
			//----------------------------------------------------------------------------
			const char* GetRequestedResultFile() noexcept
			{
				for (const Diagnostic& diagnostic : Diagnostics) {
					if (Engine::LaunchOptions::Has(diagnostic.Argument)) {
						return diagnostic.ResultFile;
					}
				}
				return nullptr;
			}

			//----------------------------------------------------------------------------
			//! 前回の結果ファイルを消す（Game::Initで1回）。
			//! @detail 始められずに閉じた時に、前回の「合格」を読み違えないように。診断を頼まれていなければ何もしない。
			//----------------------------------------------------------------------------
			void ClearPreviousResult()
			{
				if (const char* file = GetRequestedResultFile()) {
					std::error_code error;
					std::filesystem::remove(file, error);
				}
			}

			//----------------------------------------------------------------------------
			//! 診断を始められない時に、結果ファイルへ理由を書き、通常の終了と同じ経路で閉じる。
			//! @detail 結果ファイルには「不合格：始められない」と理由を書く。診断を頼まれていなければ何もしない。
			//----------------------------------------------------------------------------
			void Abort(const std::string& reason)
			{
				const char* file = GetRequestedResultFile();
				// 同じ起動で2回目以降は書き直さない（最初の理由を残す）。
				if (!file || s_isAborted) {
					return;
				}
				s_isAborted = true;
				std::ofstream output(file, std::ios::binary | std::ios::trunc);
				if (output) {
					output << "[不合格] 始められない : " << reason << "\n";
					output << "結果: 始められませんでした（" << reason << "）\n";
				}
				Engine::LogError("診断を始められません: " + reason);
				// 通常の終了と同じ経路で閉じる（WM_CLOSE → WM_DESTROY → メッセージループの終了）。
				PostMessage(Engine::Application::GetWindowHandle(), WM_CLOSE, 0, 0);
			}
		} // namespace DiagnosticRun
	} // namespace Utility
} // namespace Game
