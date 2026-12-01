#pragma once

#include <Windows.h>
#include <cstdint>
#include "DisplayMode.h"
#include "IApplicationClient.h"

namespace Engine {
	// Win32 Windowの生成とメッセージループを管理し、渡されたClientを初期化・実行・終了する。
	// 画面サイズとHandleはRenderer・Input・ImGuiSystemが参照できるようstaticで共有する。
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

		// 窓の形を、画面への出し方に合わせる。窓：枠ありの窓（前に窓だった時の位置と大きさへ戻す）。
		// 仮想フルスクリーンとフルスクリーン：枠の無い窓で、乗っている画面全体を覆う（フルスクリーンの画面の独占は Renderer が行う）。
		// 大きさが変わればWM_SIZEが届き、次のフレームでBackBufferが作り直される。
		static void SetDisplayMode(DisplayMode mode);
		static DisplayMode GetDisplayMode() noexcept { return m_displayMode; }
		// 窓の大きさを、表示倍率に合わせて広げるか（既定はtrue）。自己検証・ステージの検査・性能の計測は、
		// 前の結果と比べられるよう false にして、倍率に関係なく基準の大きさ（1280×720）で描く。窓の時は、すぐその大きさへ変える。
		static void SetWindowedSizeScaledByDpi(bool scaled);
		// 窓の時のクライアント領域の大きさ（画面の画素）。0×0なら自動（基準の大きさ × 表示倍率）。
		// 窓の時は、すぐその大きさで画面の真ん中へ置く（作業領域に入らなければ、縦横比を保って縮める）。窓でない時は、次に窓へ戻した時に使う。
		static void SetWindowedClientSize(uint32_t width, uint32_t height);
		// 窓が乗っている画面で、窓のクライアント領域にできる一番大きな大きさ（作業領域から、その画面の倍率での枠の太さを除いた分）。
		static bool GetMaxWindowedClientSize(uint32_t& width, uint32_t& height);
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
		static DisplayMode m_displayMode;			// 今の窓の形
		static bool m_scalesWindowedSizeByDpi;
		static uint32_t m_windowedClientWidth;		// 窓の時のクライアント領域の大きさ（0なら自動）
		static uint32_t m_windowedClientHeight;
		static WINDOWPLACEMENT m_windowedPlacement;	// 窓をやめる直前の、位置・大きさ・最大化の状態（窓へ戻す時に使う）
		static bool m_hasWindowedPlacement;

		// 枠の無い窓で、乗っている画面全体を覆う（仮想フルスクリーンとフルスクリーン）。
		static void FitToMonitor();
		// 枠ありの窓を、基準の大きさで画面の真ん中へ置く。
		static void PlaceDefaultWindow();

		// Win32 Window Classの登録・Window生成と、対応する登録解除を行う。
		static bool InitApp();
		static void UninitApp();

		// OSから届くWindowイベントをImGuiと終了処理へ振り分ける。
		static LRESULT CALLBACK WindowProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
	};
} // namespace Engine
