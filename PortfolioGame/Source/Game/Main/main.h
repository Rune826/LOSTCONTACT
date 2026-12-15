//! @file main.h
//! @brief 起動時の窓の大きさと、mainが使うWindows・メモリリーク検出のヘッダーをまとめる

#pragma once
#include <Windows.h>
#include <cstdint>

//! Debugで、確保した場所（ファイルと行）をメモリリークの報告に出す。
#define _CRTDBG_MAP_ALLOC
#include <stdlib.h>
#include <crtdbg.h>

//! 窓で表示する時の、表示倍率100%でのクライアント領域の幅。
//! @detail 実際の窓は、表示倍率の分だけ広げる（125%なら1600×900）。
constexpr uint32_t SCREEN_WIDTH = 1280;
//! 窓で表示する時の、表示倍率100%でのクライアント領域の高さ。
//! @detail 実際の窓は、表示倍率の分だけ広げる（125%なら1600×900）。
constexpr uint32_t SCREEN_HEIGHT = 720;
