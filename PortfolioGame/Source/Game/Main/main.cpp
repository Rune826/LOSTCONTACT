//! @file main.cpp
//! @brief プログラムの入り口（main）の実装

#include "main.h"
#include "../../Engine/Application/Application.h"
#include "../Core/Game/Game.h"

//----------------------------------------------------------------------------
//! プログラムの入り口。Windowsの準備をして、EngineのApplicationでGameを動かす。
//! @detail 表示倍率への対応・WICのためのCOMの初期化を済ませてから、窓を作ってGameを回す。
//! Debugでは終了時にメモリリークを報告し、Releaseでは補助コンソールを隠す。
//! @return 正常に終わったら0。COMの初期化に失敗したら1
//----------------------------------------------------------------------------
int main(void)
{
#ifdef _DEBUG
	// Debug終了時に、解放されず残ったヒープメモリをVisual Studioへ報告する。
	_CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#else
	// Releaseではゲーム画面だけを見せるため、補助コンソールを隠す。
	HWND consoleWindow = GetConsoleWindow(); // コンソールウィンドウのハンドルを取得
	ShowWindow(consoleWindow, SW_HIDE);     // コンソールウィンドウを非表示にする
#endif

	// コンソールの文字コードをUTF-8に設定
	SetConsoleOutputCP(CP_UTF8);

	// 表示倍率（125%など）に対応すると、Windowsに伝える。
	// 伝えないと、Windowsは窓の中身を倍率どおりに引き伸ばして映すので、描いた絵の画素が画面の画素とずれて、全体がぼやける。
	// 対応すると、窓の大きさは画面の画素で決まり、描いた絵がそのまま映る。
	// 画面ごとに倍率が違う時（ノートPCと外付けの画面）も、窓が乗っている画面の倍率を使う（Windows 10 1703 から）。
	if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
		SetProcessDPIAware();
	}

	// PNG・JPGなどの読み込みに使うWindowsの画像機能（WIC）を初期化する。
	const HRESULT comInitializationResult =
		CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	if (FAILED(comInitializationResult) &&
		comInitializationResult != RPC_E_CHANGED_MODE) {
		return 1;
	}

	// EngineのApplicationとGameをmainで接続する。
	Engine::Application app(SCREEN_WIDTH, SCREEN_HEIGHT);
	app.Run(Game::Game::Instance());

	// このmain関数でCOMを初期化できた場合だけ、対応する終了処理を行う。
	if (SUCCEEDED(comInitializationResult)) {
		CoUninitialize();
	}

	return 0;
}
