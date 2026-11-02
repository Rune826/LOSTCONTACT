#pragma once
#include <Windows.h>
#include <cstdint>

#define _CRTDBG_MAP_ALLOC
#include <stdlib.h>
#include <crtdbg.h>

// Window生成とRendererの初期Viewportに共通で使う固定解像度。
constexpr uint32_t SCREEN_WIDTH = 1280;
constexpr uint32_t SCREEN_HEIGHT = 720;
