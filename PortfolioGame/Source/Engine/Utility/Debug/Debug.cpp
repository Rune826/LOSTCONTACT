//! @file Debug.cpp
//! @brief Debugの実装

#include "Debug.h"
#include <deque>
#include <iostream>
#include <Windows.h>
#include <filesystem>

namespace Engine {

    // =======================
    // 色変更
    // =======================
    //----------------------------------------------------------------------------
    //! Windows Consoleの文字色を変更する内部補助関数。
    //----------------------------------------------------------------------------
    void SetColor(int color)
    {
        HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
        SetConsoleTextAttribute(hConsole, color);
    }

    namespace {
		//! エディタのコンソールに残すログの件数。古い物から捨てる。
        constexpr std::size_t MaximumLogEntries = 1000;
        std::deque<Debug::LogEntry> s_logEntries;	//!< 覚えているログ（古い順）
        std::uint64_t s_logSerial = 0;				//!< ログが増えた・消えたたびに増える番号
    }

	//----------------------------------------------------------------------------
	//! 呼び出し位置を、Consoleへ出す形へ整形する。
	//! @detail 絶対Pathをそのまま出さず、読みやすいファイル名と行番号へ整形する。
	//! @param [in] file 出したファイル（`__FILE__`）
	//! @param [in] line 出した行
	//! @return 「` -> ファイル名:行`」の文字列
	//----------------------------------------------------------------------------
    static std::string MakeLocation(const char* file, int line)
    {
        return " -> " + std::filesystem::path(file).filename().string() + ":" + std::to_string(line);
    }

	// 各Log種別は見出しと色だけを変え、呼び出し位置の出力形式は共通にする。
	//----------------------------------------------------------------------------
	//! 処理の進み具合のログ（数値）を出す。
	//----------------------------------------------------------------------------
    void Debug::LogProcessImpl(int message, const char* file, int line)
    {
        Record(LogLevel::Process, std::to_string(message), file, line);
        SetColor(9);
        std::cout << "[PROCESS] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    //----------------------------------------------------------------------------
    //! 処理の進み具合のログ（文字列）を出す。
    //----------------------------------------------------------------------------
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
    //----------------------------------------------------------------------------
    //! 情報のログ（数値）を出す。
    //----------------------------------------------------------------------------
    void Debug::LogInfoImpl(int message, const char* file, int line)
    {
        Record(LogLevel::Info, std::to_string(message), file, line);
        SetColor(7);
        std::cout << "[INFO] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    //----------------------------------------------------------------------------
    //! 情報のログ（文字列）を出す。
    //----------------------------------------------------------------------------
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
    //----------------------------------------------------------------------------
    //! 成功のログ（数値）を出す。
    //----------------------------------------------------------------------------
    void Debug::LogSuccessImpl(int message, const char* file, int line)
    {
        Record(LogLevel::Success, std::to_string(message), file, line);
        SetColor(10);
        std::cout << "[SUCCESS] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    //----------------------------------------------------------------------------
    //! 成功のログ（文字列）を出す。
    //----------------------------------------------------------------------------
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
    //----------------------------------------------------------------------------
    //! 警告のログ（数値）を出す。
    //----------------------------------------------------------------------------
    void Debug::LogWarningImpl(int message, const char* file, int line)
    {
        Record(LogLevel::Warning, std::to_string(message), file, line);
        SetColor(14);
        std::cout << "[WARNING] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    //----------------------------------------------------------------------------
    //! 警告のログ（文字列）を出す。
    //----------------------------------------------------------------------------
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
    //----------------------------------------------------------------------------
    //! エラーのログ（数値）を出す。
    //----------------------------------------------------------------------------
    void Debug::LogErrorImpl(int message, const char* file, int line)
    {
        Record(LogLevel::Error, std::to_string(message), file, line);
        SetColor(12);
        std::cout << "[ERROR] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    //----------------------------------------------------------------------------
    //! エラーのログ（文字列）を出す。
    //----------------------------------------------------------------------------
    void Debug::LogErrorImpl(const std::string_view& message, const char* file, int line)
    {
        Record(LogLevel::Error, std::string(message), file, line);
        SetColor(12);
        std::cout << "[ERROR] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }
    //----------------------------------------------------------------------------
    //! ログを1件、エディタのコンソール窓のために覚える。
    //! @detail 覚えるのは最近の1000件まで。古い物から捨てる。覚えるたびに、ログの番号を増やす。
    //----------------------------------------------------------------------------
    void Debug::Record(LogLevel level, std::string message, const char* file, int line)
    {
		// 同じ所から同じ内容が続いた時は、件数だけ増やす（毎フレーム出るエラーで一覧が流れないように）。
        const std::string location = std::filesystem::path(file).filename().string() + ":" + std::to_string(line);
        ++s_logSerial;
        if (!s_logEntries.empty()) {
            LogEntry& last = s_logEntries.back();
            if (last.Level == level && last.Message == message && last.Location == location) {
                ++last.Count;
                return;
            }
        }
        s_logEntries.push_back({ level, std::move(message), location, 1 });
        if (s_logEntries.size() > MaximumLogEntries) {
            s_logEntries.pop_front();
        }
    }

    //----------------------------------------------------------------------------
    //! 覚えているログを返す。
    //----------------------------------------------------------------------------
    const std::deque<Debug::LogEntry>& Debug::GetLogEntries() noexcept
    {
        return s_logEntries;
    }

    //----------------------------------------------------------------------------
    //! ログが増えるたびに増える番号を返す（コンソールが新しいログに気づくため）。
    //----------------------------------------------------------------------------
    std::uint64_t Debug::GetLogSerial() noexcept
    {
        return s_logSerial;
    }

    //----------------------------------------------------------------------------
    //! 覚えているログを全部消す。
    //! @detail 消した事にコンソールが気づけるよう、ログの番号を増やす。
    //----------------------------------------------------------------------------
    void Debug::ClearLog() noexcept
    {
        s_logEntries.clear();
        ++s_logSerial;
    }
} // namespace Engine
