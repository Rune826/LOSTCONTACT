//! @file Debug.h
//! @brief 見出しと色を付けてConsoleへログを出すDebugと、呼び出し位置を補うマクロ

#pragma once
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>

namespace Engine {
    // 呼び出し位置をマクロで補い、Log本文とファイル名・行番号をConsoleへ出力する。
    //! 処理の進み具合のログを出す（呼び出し位置を補う）。
    #define LogProcess(msg) Debug::LogProcessImpl(msg, __FILE__, __LINE__)
    //! 情報のログを出す（呼び出し位置を補う）。
    #define LogInfo(msg)    Debug::LogInfoImpl(msg, __FILE__, __LINE__)
    //! 成功のログを出す（呼び出し位置を補う）。
    #define LogSuccess(msg) Debug::LogSuccessImpl(msg, __FILE__, __LINE__)
    //! 警告のログを出す（呼び出し位置を補う）。
    #define LogWarning(msg) Debug::LogWarningImpl(msg, __FILE__, __LINE__)
    //! エラーのログを出す（呼び出し位置を補う）。
    #define LogError(msg)   Debug::LogErrorImpl(msg, __FILE__, __LINE__)

    //  Windows Consoleの文字色を変更する内部補助関数。
    //! @param [in] color Consoleの文字の属性（色の番号）
    void SetColor(int color);

    //! 用途別の見出しと色を付けるLogger。intと文字列の両方を受け付ける。
    //! @detail Consoleへ出すのと同じ内容を、エディタのコンソール窓のために最近の1000件だけ覚えておく。
    class Debug
    {
    public:
        //! ログの種類。
        enum class LogLevel {
            Process,	//!< 処理の進み具合
            Info,		//!< 情報
            Success,	//!< 成功
            Warning,	//!< 警告
            Error,		//!< エラー
        };

        //! 覚えておくログ1件。
        //! @detail 同じ所から同じ内容が続いた時は1件にまとめ、Countを増やす。
        struct LogEntry {
            LogLevel Level = LogLevel::Info;	//!< ログの種類
            std::string Message;				//!< 本文
            std::string Location;	//!< 出した所（"ファイル名:行"）
            int Count = 1;						//!< 続けて同じ内容が出た回数
        };

        //  覚えているログを返す。
        //! @return 覚えているログ（古い順）
        static const std::deque<LogEntry>& GetLogEntries() noexcept;
        //  ログが増えるたびに増える番号を返す（コンソールが新しいログに気づくため）。
        //! @return ログの番号。消した時も増える
        static std::uint64_t GetLogSerial() noexcept;
        //  覚えているログを全部消す。
        static void ClearLog() noexcept;

        //--------------------------------------------------------------
        //! @name ログを出す
        //! @detail 利用側は上の`Log*`マクロを使い、以下は記録処理だけを担当する。
        //--------------------------------------------------------------
        //!@{

        //  処理の進み具合のログ（数値）を出す。
        //! @param [in] message 本文
        //! @param [in] file    出したファイル
        //! @param [in] line    出した行
        static void LogProcessImpl(int message, const char* file, int line);
        //  処理の進み具合のログ（文字列）を出す。
        //! @param [in] message 本文
        //! @param [in] file    出したファイル
        //! @param [in] line    出した行
        static void LogProcessImpl(const std::string_view& message, const char* file, int line);

        //  情報のログ（数値）を出す。
        //! @param [in] message 本文
        //! @param [in] file    出したファイル
        //! @param [in] line    出した行
        static void LogInfoImpl(int message, const char* file, int line);
        //  情報のログ（文字列）を出す。
        //! @param [in] message 本文
        //! @param [in] file    出したファイル
        //! @param [in] line    出した行
        static void LogInfoImpl(const std::string_view& message, const char* file, int line);

        //  成功のログ（数値）を出す。
        //! @param [in] message 本文
        //! @param [in] file    出したファイル
        //! @param [in] line    出した行
        static void LogSuccessImpl(int message, const char* file, int line);
        //  成功のログ（文字列）を出す。
        //! @param [in] message 本文
        //! @param [in] file    出したファイル
        //! @param [in] line    出した行
        static void LogSuccessImpl(const std::string_view& message, const char* file, int line);

        //  警告のログ（数値）を出す。
        //! @param [in] message 本文
        //! @param [in] file    出したファイル
        //! @param [in] line    出した行
        static void LogWarningImpl(int message, const char* file, int line);
        //  警告のログ（文字列）を出す。
        //! @param [in] message 本文
        //! @param [in] file    出したファイル
        //! @param [in] line    出した行
        static void LogWarningImpl(const std::string_view& message, const char* file, int line);

        //  エラーのログ（数値）を出す。
        //! @param [in] message 本文
        //! @param [in] file    出したファイル
        //! @param [in] line    出した行
        static void LogErrorImpl(int message, const char* file, int line);
        //  エラーのログ（文字列）を出す。
        //! @param [in] message 本文
        //! @param [in] file    出したファイル
        //! @param [in] line    出した行
        static void LogErrorImpl(const std::string_view& message, const char* file, int line);

        //!@}

    private:
        //  ログを1件、エディタのコンソール窓のために覚える。
        //! @param [in] level   ログの種類
        //! @param [in] message 本文
        //! @param [in] file    出したファイル
        //! @param [in] line    出した行
        static void Record(LogLevel level, std::string message, const char* file, int line);
    };
} // namespace Engine
