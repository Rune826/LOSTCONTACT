#include "Debug.h"
#include <deque>
#include <iostream>
#include <Windows.h>
#include <filesystem>

namespace Engine {

    // =======================
    // 色変更
    // =======================
    void SetColor(int color)
    {
        HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
        SetConsoleTextAttribute(hConsole, color);
    }

    namespace {
		// エディタのコンソールに残すログの件数。古い物から捨てる。
        constexpr std::size_t MaximumLogEntries = 1000;
        std::deque<Debug::LogEntry> s_logEntries;
        std::uint64_t s_logSerial = 0;
    }

	// 絶対Pathをそのまま出さず、読みやすいファイル名と行番号へ整形する。
    static std::string MakeLocation(const char* file, int line)
    {
        return " -> " + std::filesystem::path(file).filename().string() + ":" + std::to_string(line);
    }

	// 各Log種別は見出しと色だけを変え、呼び出し位置の出力形式は共通にする。
    void Debug::LogProcessImpl(int message, const char* file, int line)
    {
        Record(LogLevel::Process, std::to_string(message), file, line);
        SetColor(9);
        std::cout << "[PROCESS] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    void Debug::LogProcessImpl(const std::string_view& message, const char* file, int line)
    {
        Record(LogLevel::Process, std::string(message), file, line);
        SetColor(9);
        std::cout << "[PROCESS] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    // =======================
    // INFO
    // =======================
    void Debug::LogInfoImpl(int message, const char* file, int line)
    {
        Record(LogLevel::Info, std::to_string(message), file, line);
        SetColor(7);
        std::cout << "[INFO] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    void Debug::LogInfoImpl(const std::string_view& message, const char* file, int line)
    {
        Record(LogLevel::Info, std::string(message), file, line);
        SetColor(7);
        std::cout << "[INFO] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    // =======================
    // SUCCESS
    // =======================
    void Debug::LogSuccessImpl(int message, const char* file, int line)
    {
        Record(LogLevel::Success, std::to_string(message), file, line);
        SetColor(10);
        std::cout << "[SUCCESS] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    void Debug::LogSuccessImpl(const std::string_view& message, const char* file, int line)
    {
        Record(LogLevel::Success, std::string(message), file, line);
        SetColor(10);
        std::cout << "[SUCCESS] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    // =======================
    // WARNING
    // =======================
    void Debug::LogWarningImpl(int message, const char* file, int line)
    {
        Record(LogLevel::Warning, std::to_string(message), file, line);
        SetColor(14);
        std::cout << "[WARNING] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    void Debug::LogWarningImpl(const std::string_view& message, const char* file, int line)
    {
        Record(LogLevel::Warning, std::string(message), file, line);
        SetColor(14);
        std::cout << "[WARNING] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    // =======================
    // ERROR
    // =======================
    void Debug::LogErrorImpl(int message, const char* file, int line)
    {
        Record(LogLevel::Error, std::to_string(message), file, line);
        SetColor(12);
        std::cout << "[ERROR] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    void Debug::LogErrorImpl(const std::string_view& message, const char* file, int line)
    {
        Record(LogLevel::Error, std::string(message), file, line);
        SetColor(12);
        std::cout << "[ERROR] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }
    void Debug::Record(LogLevel level, std::string message, const char* file, int line)
    {
		// 同じ所から同じ内容が続いた時は、件数だけ増やす（毎フレーム出るエラーで一覧が流れないように）。
        const std::string location = std::filesystem::path(file).filename().string() + ":" + std::to_string(line);
        ++s_logSerial;
        if (!s_logEntries.empty()) {
            LogEntry& last = s_logEntries.back();
            if (last.Level == level && last.Message == message && last.Location == location) {
                ++last.Count;
                last.Serial = s_logSerial;
                return;
            }
        }
        s_logEntries.push_back({ level, std::move(message), location, 1, s_logSerial });
        if (s_logEntries.size() > MaximumLogEntries) {
            s_logEntries.pop_front();
        }
    }

    const std::deque<Debug::LogEntry>& Debug::GetLogEntries() noexcept
    {
        return s_logEntries;
    }

    std::uint64_t Debug::GetLogSerial() noexcept
    {
        return s_logSerial;
    }

    void Debug::ClearLog() noexcept
    {
        s_logEntries.clear();
        ++s_logSerial;
    }
} // namespace Engine
