#pragma once

#include <Windows.h>
#include <cstdint>
#include "IApplicationClient.h"

namespace Engine {
	// Win32 Windowの生成とメッセージループを管理し、渡されたClientを初期化・実行・終了する。
	// 画面サイズとHandleはRenderer・Input・DebugUIが参照できるようstaticで共有する。
	class Application {
	public:
		// 窓で表示する時の、表示倍率100%でのClient領域の幅・高さを設定する（実際は倍率の分だけ広げる）。
		Application(uint32_t width, uint32_t height);
		~Application();

		// Windowを生成し、WM_QUITを受け取るまでClientのフレーム処理を実行する。
		// Clientの所有権はApplicationへ移さず、呼び出し中だけ参照する。
		void Run(IApplicationClient& client);

		static uint32_t GetScreenWidth() { return m_width; }	// 画面幅取得
		static uint32_t GetScreenHeight() { return m_height; }	// 画面高さ取得

		static HWND GetWindowHandle() { return m_hWnd; }				// ウィンドウハンドル取得

		// ウィンドウの大きさが変わっていれば、新しいクライアント領域の大きさを返して画面サイズを更新する。
		// 描画の前に呼び、trueならRendererのBackBufferも同じ大きさへ作り直す。最小化中はfalse。
		static bool ConsumeResize(uint32_t& width, uint32_t& height) noexcept;
		// 最小化されているか（描画を飛ばす）。
		static bool IsMinimized() noexcept { return m_isMinimized; }
		static HINSTANCE GetInstanceHandle() { return m_hInstance; }	// インスタンスハンドル取得
	private:
		// デフォルトコンストラクタ
		Application() = default;

		// コピーコンストラクタ・コピー代入演算子を削除
		Application(const Application&) = delete;
		Application& operator=(const Application&) = delete;

		static IApplicationClient* m_client;	// Run の間だけ参照するClient（窓を閉じる前の確認に使う）
		static uint32_t m_width;		// 画面幅（クライアント領域の画素）
		static uint32_t m_height;		// 画面高さ
		static uint32_t m_baseWidth;	// 窓で表示する時の、表示倍率100%でのクライアント領域の大きさ
		static uint32_t m_baseHeight;
		static HWND m_hWnd;				// ウィンドウハンドル
		static HINSTANCE m_hInstance;	// インスタンスハンドル
		static uint32_t m_pendingWidth;		// WM_SIZEで届いた、まだ反映していない大きさ
		static uint32_t m_pendingHeight;
		static bool m_hasPendingResize;
		static bool m_isMinimized;

		// Win32 Window Classの登録・Window生成と、対応する登録解除を行う。
		static bool InitApp();
		static void UninitApp();

		// OSから届くWindowイベントをImGuiと終了処理へ振り分ける。
		static LRESULT CALLBACK WindowProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
	};
} // namespace Engine
