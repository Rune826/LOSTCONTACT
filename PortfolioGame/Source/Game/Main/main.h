#pragma once
#include <Windows.h>
#include <cstdint>

#define _CRTDBG_MAP_ALLOC
#include <stdlib.h>
#include <crtdbg.h>

// 窓で表示する時の、表示倍率100%でのクライアント領域の大きさ。実際の窓は、表示倍率の分だけ広げる（125%なら1600×900）。
constexpr uint32_t SCREEN_WIDTH = 1280;
constexpr uint32_t SCREEN_HEIGHT = 720;
