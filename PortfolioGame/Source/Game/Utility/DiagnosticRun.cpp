#include "DiagnosticRun.h"

#include <Windows.h>

#include <cwchar>
#include <filesystem>
#include <fstream>
#include <system_error>

#include "../../Engine/Application/Application.h"
#include "../../Engine/Utility/Debug.h"

namespace Game {
	namespace Utility {
		namespace DiagnosticRun {
			namespace {
				struct Diagnostic {
					const wchar_t* Argument;
					const char* ResultFile;
				};

				// 結果ファイルの名前は、各診断（SelfTest・StageCheck・PerfProbe）が書く名前と同じ。
				constexpr Diagnostic Diagnostics[] = {
					{ L"--selftest", "selftest_result.txt" },
					{ L"--stagecheck", "stagecheck_result.txt" },
					{ L"--perf", "perf_result.txt" },
				};

				bool HasArgument(const wchar_t* argument) noexcept
				{
					const wchar_t* commandLine = GetCommandLineW();
					return commandLine && std::wcsstr(commandLine, argument) != nullptr;
				}

				bool s_isAborted = false;
			}

			const char* GetRequestedResultFile() noexcept
			{
				for (const Diagnostic& diagnostic : Diagnostics) {
					if (HasArgument(diagnostic.Argument)) {
						return diagnostic.ResultFile;
					}
				}
				return nullptr;
			}

			void ClearPreviousResult()
			{
				if (const char* file = GetRequestedResultFile()) {
					std::error_code error;
					std::filesystem::remove(file, error);
				}
			}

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
