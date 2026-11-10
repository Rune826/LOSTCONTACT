#pragma once
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>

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
    // Consoleへ出すのと同じ内容を、エディタのコンソール窓のために最近の1000件だけ覚えておく。
    class Debug
    {
    public:
        enum class LogLevel {
            Process,
            Info,
            Success,
            Warning,
            Error,
        };

        // 覚えておくログ1件。同じ所から同じ内容が続いた時は1件にまとめ、Countを増やす。
        struct LogEntry {
            LogLevel Level = LogLevel::Info;
            std::string Message;
            std::string Location;	// "ファイル名:行"
            int Count = 1;
            std::uint64_t Serial = 0;	// 最後に出た順番（増え続ける）
        };

        // 覚えているログ（古い順）と、ログが増えるたびに増える番号（コンソールが新しいログに気づくため）。
        static const std::deque<LogEntry>& GetLogEntries() noexcept;
        static std::uint64_t GetLogSerial() noexcept;
        static void ClearLog() noexcept;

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

    private:
        static void Record(LogLevel level, std::string message, const char* file, int line);
    };
} // namespace Engine
