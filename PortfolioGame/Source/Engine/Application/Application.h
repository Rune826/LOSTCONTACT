//! @file Application.h
//! @brief Win32の窓とメッセージループを受け持つApplication

#pragma once

#include <Windows.h>
#include <cstdint>
#include "DisplayMode.h"
#include "IApplicationClient.h"

namespace Engine {
	//! Win32 Windowの生成とメッセージループを管理し、渡されたClientを初期化・実行・終了する。
	//! @detail 画面サイズとHandleはRenderer・Input・ImGuiSystemが参照できるようstaticで共有する。
	class Application {
	public:
		//  窓で表示する時の、表示倍率100%でのClient領域の幅・高さを設定する。
		//! @param [in] width  表示倍率100%でのクライアント領域の幅（実際は倍率の分だけ広げる）
		//! @param [in] height 表示倍率100%でのクライアント領域の高さ（実際は倍率の分だけ広げる）
		Application(uint32_t width, uint32_t height);
		~Application();

		//  Windowを生成し、WM_QUITを受け取るまでClientのフレーム処理を実行する。
		//! @param [in,out] client 初期化・実行・終了するClient。所有権はApplicationへ移さず、呼び出し中だけ参照する
		void Run(IApplicationClient& client);

		//! 画面の幅を返す。
		//! @return 画面の幅（クライアント領域の画素）
		static uint32_t GetScreenWidth() { return m_width; }
		//! 画面の高さを返す。
		//! @return 画面の高さ（クライアント領域の画素）
		static uint32_t GetScreenHeight() { return m_height; }

		//! ウィンドウハンドルを返す。
		//! @return ウィンドウハンドル。窓を作る前・壊した後はnullptr
		static HWND GetWindowHandle() { return m_hWnd; }

		//  ウィンドウの大きさが変わっていれば、新しいクライアント領域の大きさを返して画面サイズを更新する。
		//! @param [out] width  新しいクライアント領域の幅。trueの時だけ書く
		//! @param [out] height 新しいクライアント領域の高さ。trueの時だけ書く
		//! @retval true  大きさが変わった。RendererのBackBufferも同じ大きさへ作り直す
		//! @retval false 変わっていない・最小化中
		static bool ConsumeResize(uint32_t& width, uint32_t& height) noexcept;
		//! 最小化されているかを返す。
		//! @retval true  最小化されている（描画を飛ばす）
		//! @retval false 最小化されていない
		static bool IsMinimized() noexcept { return m_isMinimized; }

		//  窓の形を、画面への出し方に合わせる。
		//! @param [in] mode 画面への出し方
		static void SetDisplayMode(DisplayMode mode);
		//! 今の窓の形を返す。
		//! @return 今の画面への出し方
		static DisplayMode GetDisplayMode() noexcept { return m_displayMode; }
		//  窓の大きさを、表示倍率に合わせて広げるかを決める。
		//! @param [in] scaled trueで倍率に合わせて広げる（既定）。falseで倍率に関係なく基準の大きさで描く
		static void SetWindowedSizeScaledByDpi(bool scaled);
		//  窓の時のクライアント領域の大きさ（画面の画素）を決める。
		//! @param [in] width  クライアント領域の幅。0なら自動（基準の大きさ × 表示倍率）
		//! @param [in] height クライアント領域の高さ。0なら自動
		static void SetWindowedClientSize(uint32_t width, uint32_t height);
		//  窓が乗っている画面で、窓のクライアント領域にできる一番大きな大きさを返す。
		//! @param [out] width  一番大きな幅。trueの時だけ書く
		//! @param [out] height 一番大きな高さ。trueの時だけ書く
		//! @retval true  求めた
		//! @retval false 窓がまだ無い・作業領域が枠より狭い
		static bool GetMaxWindowedClientSize(uint32_t& width, uint32_t& height);
		//! インスタンスハンドルを返す。
		//! @return インスタンスハンドル
		static HINSTANCE GetInstanceHandle() { return m_hInstance; }
	private:
		// デフォルトコンストラクタ
		Application() = default;

		// コピーコンストラクタ・コピー代入演算子を削除
		Application(const Application&) = delete;
		Application& operator=(const Application&) = delete;

		static IApplicationClient* m_client;	//!< Run の間だけ参照するClient（窓を閉じる前の確認に使う）
		static uint32_t m_width;		//!< 画面幅（クライアント領域の画素）
		static uint32_t m_height;		//!< 画面高さ（クライアント領域の画素）
		static uint32_t m_baseWidth;	//!< 窓で表示する時の、表示倍率100%でのクライアント領域の幅
		static uint32_t m_baseHeight;	//!< 窓で表示する時の、表示倍率100%でのクライアント領域の高さ
		static HWND m_hWnd;				//!< ウィンドウハンドル
		static HINSTANCE m_hInstance;	//!< インスタンスハンドル
		static uint32_t m_pendingWidth;		//!< WM_SIZEで届いた、まだ反映していない幅
		static uint32_t m_pendingHeight;	//!< WM_SIZEで届いた、まだ反映していない高さ
		static bool m_hasPendingResize;		//!< まだ反映していない大きさの変更があるか
		static bool m_isMinimized;			//!< 最小化されているか
		static DisplayMode m_displayMode;			//!< 今の窓の形
		static bool m_scalesWindowedSizeByDpi;		//!< 窓の大きさを表示倍率に合わせて広げるか
		static uint32_t m_windowedClientWidth;		//!< 窓の時のクライアント領域の幅（0なら自動）
		static uint32_t m_windowedClientHeight;		//!< 窓の時のクライアント領域の高さ（0なら自動）
		static WINDOWPLACEMENT m_windowedPlacement;	//!< 窓をやめる直前の、位置・大きさ・最大化の状態（窓へ戻す時に使う）
		static bool m_hasWindowedPlacement;			//!< m_windowedPlacementを覚えているか

		//  枠の無い窓で、乗っている画面全体を覆う（仮想フルスクリーンとフルスクリーン）。
		static void FitToMonitor();
		//  枠ありの窓を、基準の大きさで画面の真ん中へ置く。
		static void PlaceDefaultWindow();

		//  Win32 Window Classを登録し、Windowを生成する。
		//! @retval true  生成した
		//! @retval false 登録か生成に失敗した
		static bool InitApp();
		//  Win32 Window Classの登録を解除する。
		static void UninitApp();

		//  OSから届くWindowイベントをImGuiと終了処理へ振り分ける。
		//! @param [in] hWnd    届いた窓
		//! @param [in] message メッセージ
		//! @param [in] wParam  メッセージの引数（WPARAM）
		//! @param [in] lParam  メッセージの引数（LPARAM）
		//! @return メッセージを処理した結果
		static LRESULT CALLBACK WindowProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
	};
} // namespace Engine
