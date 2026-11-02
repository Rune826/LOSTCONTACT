#include "main.h"
#include "../../Engine/Application/Application.h"
#include "../Core/Game.h"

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
