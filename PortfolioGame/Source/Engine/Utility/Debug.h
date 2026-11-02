#pragma once
#include <string>

namespace Engine {
    // 呼び出し位置をマクロで補い、Log本文とファイル名・行番号をConsoleへ出力する。
    #define LogProcess(msg) Debug::LogProcessImpl(msg, __FILE__, __LINE__)
    #define LogInfo(msg)    Debug::LogInfoImpl(msg, __FILE__, __LINE__)
    #define LogSuccess(msg) Debug::LogSuccessImpl(msg, __FILE__, __LINE__)
    #define LogWarning(msg) Debug::LogWarningImpl(msg, __FILE__, __LINE__)
    #define LogError(msg)   Debug::LogErrorImpl(msg, __FILE__, __LINE__)

    // Windows Consoleの文字色を変更する内部補助関数。
    void SetColor(int color);

    // 用途別の見出しと色を付けるLogger。intと文字列の両方を受け付ける。
    class Debug
    {
    public:
        // 利用側は上のLog*マクロを使い、以下は記録処理だけを担当する。
        static void LogProcessImpl(int message, const char* file, int line);
        static void LogProcessImpl(const std::string_view& message, const char* file, int line);

        static void LogInfoImpl(int message, const char* file, int line);
        static void LogInfoImpl(const std::string_view& message, const char* file, int line);

        static void LogSuccessImpl(int message, const char* file, int line);
        static void LogSuccessImpl(const std::string_view& message, const char* file, int line);

        static void LogWarningImpl(int message, const char* file, int line);
        static void LogWarningImpl(const std::string_view& message, const char* file, int line);

        static void LogErrorImpl(int message, const char* file, int line);
        static void LogErrorImpl(const std::string_view& message, const char* file, int line);
    };
} // namespace Engine
