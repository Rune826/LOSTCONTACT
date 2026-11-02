#include "Debug.h"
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

	// 絶対Pathをそのまま出さず、読みやすいファイル名と行番号へ整形する。
    static std::string MakeLocation(const char* file, int line)
    {
        return " -> " + std::filesystem::path(file).filename().string() + ":" + std::to_string(line);
    }

	// 各Log種別は見出しと色だけを変え、呼び出し位置の出力形式は共通にする。
    void Debug::LogProcessImpl(int message, const char* file, int line)
    {
        SetColor(9);
        std::cout << "[PROCESS] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    void Debug::LogProcessImpl(const std::string_view& message, const char* file, int line)
    {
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
        SetColor(7);
        std::cout << "[INFO] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    void Debug::LogInfoImpl(const std::string_view& message, const char* file, int line)
    {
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
        SetColor(10);
        std::cout << "[SUCCESS] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    void Debug::LogSuccessImpl(const std::string_view& message, const char* file, int line)
    {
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
        SetColor(14);
        std::cout << "[WARNING] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    void Debug::LogWarningImpl(const std::string_view& message, const char* file, int line)
    {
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
        SetColor(12);
        std::cout << "[ERROR] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }

    void Debug::LogErrorImpl(const std::string_view& message, const char* file, int line)
    {
        SetColor(12);
        std::cout << "[ERROR] " << message;
        SetColor(8);
        std::cout << MakeLocation(file, line) << std::endl;
        SetColor(7);
    }
} // namespace Engine
