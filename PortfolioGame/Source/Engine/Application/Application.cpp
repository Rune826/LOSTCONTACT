//! @file Application.cpp
//! @brief Applicationの実装

#include <Windows.h>
#include <algorithm>
#include <cstdint>
#include "Application.h"
#include "../Utility/ImGuiSystem/ImGuiSystem.h"
#include "../../Library/Imgui/imgui.h"

//! ImGui Win32用のWndProcハンドラ（ImGuiのWin32の受け口が定義する）。
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace Engine {
    constexpr auto ClassName = TEXT("バージョン：0.5.0");        //!< ウィンドウクラス名
    constexpr auto WindowName = TEXT("バージョン：0.5.0");       //!< ウィンドウ名

    HINSTANCE  Application::m_hInstance;        // インスタンスハンドル
    IApplicationClient* Application::m_client = nullptr;
    HWND       Application::m_hWnd;				// ウィンドウハンドル
    uint32_t   Application::m_width;			// ウィンドウの横幅
    uint32_t   Application::m_height;			// ウィンドウの縦幅
    uint32_t   Application::m_baseWidth;
    uint32_t   Application::m_baseHeight;
    uint32_t   Application::m_pendingWidth = 0;
    uint32_t   Application::m_pendingHeight = 0;
    bool       Application::m_hasPendingResize = false;
    bool       Application::m_isMinimized = false;
    DisplayMode Application::m_displayMode = DisplayMode::Windowed;
    bool       Application::m_scalesWindowedSizeByDpi = true;
    uint32_t   Application::m_windowedClientWidth = 0;
    uint32_t   Application::m_windowedClientHeight = 0;
    WINDOWPLACEMENT Application::m_windowedPlacement{};
    bool       Application::m_hasWindowedPlacement = false;

    namespace {
		//! クライアント領域の最小の幅。これより小さくはできない（エディタの窓が並ぶ最低限の大きさ）。
        constexpr LONG MinimumClientWidth = 640;
		//! クライアント領域の最小の高さ。これより小さくはできない（エディタの窓が並ぶ最低限の大きさ）。
        constexpr LONG MinimumClientHeight = 360;
		//! サイズ変更・最大化・最小化ができる、通常のウィンドウ。
        constexpr DWORD WindowStyle = WS_OVERLAPPEDWINDOW;
		//! 表示倍率100%の時のDPI。
        constexpr UINT DefaultDpi = USER_DEFAULT_SCREEN_DPI;

		//----------------------------------------------------------------------------
		//! 画面の作業領域（タスクバーを除く所）を返す。
		//! @param [in] monitor 調べる画面
		//! @return 作業領域（画面の座標）。分からなければ主な画面全体
		//----------------------------------------------------------------------------
        RECT GetWorkArea(HMONITOR monitor) noexcept
        {
            MONITORINFO monitorInfo{};
            monitorInfo.cbSize = sizeof(monitorInfo);
            if (monitor && GetMonitorInfoW(monitor, &monitorInfo)) {
                return monitorInfo.rcWork;
            }
            return RECT{ 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
        }

		//----------------------------------------------------------------------------
		//! 窓で表示する時の外形（画面の座標）を求める。
		//! @detail クライアント領域を指定の大きさにし、作業領域の真ん中へ置く。
		//! 作業領域に入らない時は、縦横比を保って縮める。枠の太さは、その画面の倍率（frameDpi）で求める。
		//! @param [in] monitor      置く画面
		//! @param [in] clientWidth  クライアント領域の幅
		//! @param [in] clientHeight クライアント領域の高さ
		//! @param [in] frameDpi     枠の太さを求める倍率（DPI）
		//! @return 窓の外形（画面の座標）
		//----------------------------------------------------------------------------
        RECT ComputeWindowedRect(HMONITOR monitor, LONG clientWidth, LONG clientHeight, UINT frameDpi) noexcept
        {
            const RECT workArea = GetWorkArea(monitor);
			// 枠とタイトルバーの太さ（この画面の倍率での）。
            RECT frame{ 0, 0, 0, 0 };
            AdjustWindowRectExForDpi(&frame, WindowStyle, FALSE, 0, frameDpi);
            const LONG frameWidth = frame.right - frame.left;
            const LONG frameHeight = frame.bottom - frame.top;
            const LONG maxClientWidth = (workArea.right - workArea.left) - frameWidth;
            const LONG maxClientHeight = (workArea.bottom - workArea.top) - frameHeight;
            if (maxClientWidth > 0 && maxClientHeight > 0 &&
                (clientWidth > maxClientWidth || clientHeight > maxClientHeight)) {
                const double scale = (std::min)(static_cast<double>(maxClientWidth) / clientWidth,
                    static_cast<double>(maxClientHeight) / clientHeight);
                clientWidth = static_cast<LONG>(clientWidth * scale);
                clientHeight = static_cast<LONG>(clientHeight * scale);
            }
            const LONG windowWidth = clientWidth + frameWidth;
            const LONG windowHeight = clientHeight + frameHeight;
            const LONG left = workArea.left + (std::max)(0L, ((workArea.right - workArea.left) - windowWidth) / 2);
            const LONG top = workArea.top + (std::max)(0L, ((workArea.bottom - workArea.top) - windowHeight) / 2);
            return RECT{ left, top, left + windowWidth, top + windowHeight };
        }
    }

	//----------------------------------------------------------------------------
	//! 窓の形を、画面への出し方に合わせる。
	//! @detail 窓：枠ありの窓（前に窓だった時の位置と大きさへ戻す）。
	//! 仮想フルスクリーンとフルスクリーン：枠の無い窓で、乗っている画面全体を覆う（フルスクリーンの画面の独占は Renderer が行う）。
	//! 大きさが変わればWM_SIZEが届き、次のフレームでBackBufferが作り直される。窓がまだ無い・同じ形なら何もしない。
	//----------------------------------------------------------------------------
    void Application::SetDisplayMode(DisplayMode mode)
    {
        if (!m_hWnd || mode == m_displayMode) {
            return;
        }
		// 窓をやめる時は、窓の位置・大きさ・最大化の状態を覚えておき、窓へ戻す時にそのまま戻す。
        if (m_displayMode == DisplayMode::Windowed) {
            m_windowedPlacement = {};
            m_windowedPlacement.length = sizeof(m_windowedPlacement);
            m_hasWindowedPlacement = GetWindowPlacement(m_hWnd, &m_windowedPlacement) != FALSE;
        }
        m_displayMode = mode;
        if (mode == DisplayMode::Windowed) {
            SetWindowLongPtrW(m_hWnd, GWL_STYLE, static_cast<LONG_PTR>(WindowStyle | WS_VISIBLE));
            if (m_hasWindowedPlacement) {
				// 枠が付いた事を先に知らせてから、覚えた位置・大きさへ戻す。
                SetWindowPos(m_hWnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
                SetWindowPlacement(m_hWnd, &m_windowedPlacement);
            }
            else {
                PlaceDefaultWindow();
            }
            return;
        }
		// 最大化・最小化のままだと、枠を外しても「最大化」の扱いが残るので、先に元へ戻す。
        if (IsZoomed(m_hWnd) || IsIconic(m_hWnd)) {
            ShowWindow(m_hWnd, SW_RESTORE);
        }
        SetWindowLongPtrW(m_hWnd, GWL_STYLE, static_cast<LONG_PTR>(WS_POPUP | WS_VISIBLE));
        FitToMonitor();
    }

	//----------------------------------------------------------------------------
	//! 窓の大きさを、表示倍率に合わせて広げるかを決める。
	//! @detail 既定はtrue。自己検証・ステージの検査・性能の計測は、前の結果と比べられるよう false にして、
	//! 倍率に関係なく基準の大きさ（1280×720）で描く。窓の時は、すぐその大きさへ変える。
	//! 覚えていた窓の位置・大きさは使わなくなる。
	//----------------------------------------------------------------------------
    void Application::SetWindowedSizeScaledByDpi(bool scaled)
    {
        m_scalesWindowedSizeByDpi = scaled;
        m_hasWindowedPlacement = false;
        if (m_hWnd && m_displayMode == DisplayMode::Windowed) {
            if (IsZoomed(m_hWnd) || IsIconic(m_hWnd)) {
                ShowWindow(m_hWnd, SW_RESTORE);
            }
            PlaceDefaultWindow();
        }
    }

	//----------------------------------------------------------------------------
	//! 窓の時のクライアント領域の大きさ（画面の画素）を決める。
	//! @detail 幅か高さのどちらかが0なら、両方0（自動：基準の大きさ × 表示倍率）にする。
	//! 窓の時は、すぐその大きさで画面の真ん中へ置く（作業領域に入らなければ、縦横比を保って縮める）。
	//! 窓でない時は、次に窓へ戻した時に使う。
	//----------------------------------------------------------------------------
    void Application::SetWindowedClientSize(uint32_t width, uint32_t height)
    {
        if (width == 0 || height == 0) {
            width = 0;
            height = 0;
        }
        if (width == m_windowedClientWidth && height == m_windowedClientHeight) {
            return;
        }
        m_windowedClientWidth = width;
        m_windowedClientHeight = height;
		// 覚えていた窓の位置・大きさは使わず、選んだ大きさで置き直す。
        m_hasWindowedPlacement = false;
        if (m_hWnd && m_displayMode == DisplayMode::Windowed) {
            if (IsZoomed(m_hWnd) || IsIconic(m_hWnd)) {
                ShowWindow(m_hWnd, SW_RESTORE);
            }
            PlaceDefaultWindow();
        }
    }

	//----------------------------------------------------------------------------
	//! 窓が乗っている画面で、窓のクライアント領域にできる一番大きな大きさを返す。
	//! @detail 作業領域から、その画面の倍率での枠の太さを除いた分。
	//----------------------------------------------------------------------------
    bool Application::GetMaxWindowedClientSize(uint32_t& width, uint32_t& height)
    {
        if (!m_hWnd) {
            return false;
        }
        const RECT workArea = GetWorkArea(MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST));
        const UINT windowDpi = GetDpiForWindow(m_hWnd);
        RECT frame{ 0, 0, 0, 0 };
        AdjustWindowRectExForDpi(&frame, WindowStyle, FALSE, 0, windowDpi > 0 ? windowDpi : DefaultDpi);
        const LONG maxWidth = (workArea.right - workArea.left) - (frame.right - frame.left);
        const LONG maxHeight = (workArea.bottom - workArea.top) - (frame.bottom - frame.top);
        if (maxWidth <= 0 || maxHeight <= 0) {
            return false;
        }
        width = static_cast<uint32_t>(maxWidth);
        height = static_cast<uint32_t>(maxHeight);
        return true;
    }

	//----------------------------------------------------------------------------
	//! 枠の無い窓で、乗っている画面全体を覆う（仮想フルスクリーンとフルスクリーン）。
	//----------------------------------------------------------------------------
    void Application::FitToMonitor()
    {
        MONITORINFO monitorInfo{};
        monitorInfo.cbSize = sizeof(monitorInfo);
        const HMONITOR monitor = MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST);
        if (!monitor || !GetMonitorInfoW(monitor, &monitorInfo)) {
            return;
        }
		// 作業領域ではなく、タスクバーも含めた画面全体（rcMonitor）。画面全体を覆う枠の無い窓が前にある間、Windowsはタスクバーを隠す。
        const RECT& area = monitorInfo.rcMonitor;
        SetWindowPos(m_hWnd, HWND_TOP, area.left, area.top, area.right - area.left, area.bottom - area.top,
            SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }

	//----------------------------------------------------------------------------
	//! 枠ありの窓を、基準の大きさで画面の真ん中へ置く。
	//----------------------------------------------------------------------------
    void Application::PlaceDefaultWindow()
    {
        const HMONITOR monitor = MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST);
        const UINT windowDpi = GetDpiForWindow(m_hWnd);
        const UINT frameDpi = windowDpi > 0 ? windowDpi : DefaultDpi;
		// 大きさを選んでいればその大きさ。自動なら、基準の大きさ × 表示倍率（診断の時は倍率を掛けない）。
        LONG clientWidth = static_cast<LONG>(m_windowedClientWidth);
        LONG clientHeight = static_cast<LONG>(m_windowedClientHeight);
        if (clientWidth <= 0 || clientHeight <= 0) {
            const UINT sizeDpi = m_scalesWindowedSizeByDpi ? frameDpi : DefaultDpi;
            clientWidth = MulDiv(static_cast<int>(m_baseWidth), static_cast<int>(sizeDpi), static_cast<int>(DefaultDpi));
            clientHeight = MulDiv(static_cast<int>(m_baseHeight), static_cast<int>(sizeDpi), static_cast<int>(DefaultDpi));
        }
        const RECT rc = ComputeWindowedRect(monitor, clientWidth, clientHeight, frameDpi);
        SetWindowPos(m_hWnd, nullptr, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
            SWP_NOZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }

	//----------------------------------------------------------------------------
	//! ウィンドウの大きさが変わっていれば、新しいクライアント領域の大きさを返して画面サイズを更新する。
	//! @detail 描画の前に呼ぶ。WM_SIZEで届いた大きさを1回だけ返し、同じ大きさのままならfalseを返す。
	//----------------------------------------------------------------------------
    bool Application::ConsumeResize(uint32_t& width, uint32_t& height) noexcept
    {
        if (!m_hasPendingResize || m_isMinimized || m_pendingWidth == 0 || m_pendingHeight == 0) {
            return false;
        }
        m_hasPendingResize = false;
        if (m_pendingWidth == m_width && m_pendingHeight == m_height) {
            return false;
        }
        m_width = m_pendingWidth;
        m_height = m_pendingHeight;
        width = m_width;
        height = m_height;
        return true;
    }

	//----------------------------------------------------------------------------
	//! 窓で表示する時の、表示倍率100%でのClient領域の幅・高さを設定する。
	//----------------------------------------------------------------------------
    Application::Application(uint32_t width, uint32_t height)
    {
        // 窓で表示する時の基準の大きさ（表示倍率100%の時）。実際の大きさは、窓を作る時に倍率を掛けて決める。
        m_baseWidth = width;
        m_baseHeight = height;
        m_width = width;
        m_height = height;
    }

	//----------------------------------------------------------------------------
	//! 何もしない（窓の後始末はRunの終わりのUninitAppで済ませる）。
	//----------------------------------------------------------------------------
    Application::~Application()
    {

    }

	//----------------------------------------------------------------------------
	//! Windowを生成し、WM_QUITを受け取るまでClientのフレーム処理を実行する。
	//! @detail Clientの所有権はApplicationへ移さず、呼び出し中だけ参照する。
	//----------------------------------------------------------------------------
    void Application::Run(IApplicationClient& client)
    {
		// Windowが作れた場合だけClientを初期化し、対応するUninitまで実行する。
        if (InitApp())
        {
            MSG msg = {};

			// Window生成後に、実行対象の初期化処理を一度だけ呼ぶ。
			m_client = &client;
			client.Init();

			// OSイベントを先に空になるまで処理し、その後でゲームを1フレーム進める。
            while (WM_QUIT != msg.message)
            {
                // 溜まっているWindowsメッセージをすべて処理する
                while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE) == TRUE)
                {
                    if (msg.message == WM_QUIT) {
                        break;
                    }

                    TranslateMessage(&msg);
                    DispatchMessage(&msg);
                }

                // 終了メッセージを受け取った場合はゲームを更新せず終了する
                if (msg.message == WM_QUIT) {
                    break;
                }

				// 全てのメッセージを処理した後に、Clientの更新と描画を行う。
				client.RunFrame();
            }

			// Windowを破棄する前に、Clientの終了処理を呼ぶ。
			client.Uninit();
			m_client = nullptr;
        }

        // アプリケーションの終了処理
        UninitApp();
    }

	//----------------------------------------------------------------------------
	//! Win32 Window Classを登録し、Windowを生成する。
	//----------------------------------------------------------------------------
    bool Application::InitApp()
    {
		// Window Procedureを登録するClassを作り、Game用Windowを1つ生成する。
        // インスタンスハンドルを取得.
        auto hInst = GetModuleHandle(nullptr);
        if (hInst == nullptr)
        {
            return false;
        }

        // ウィンドウの設定.
        WNDCLASSEX wc = {};
        wc.cbSize = sizeof(WNDCLASSEX);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = WindowProc;
        wc.hIcon = LoadIcon(hInst, IDI_APPLICATION);
        wc.hCursor = LoadCursor(hInst, IDC_ARROW);
        wc.hbrBackground = GetSysColorBrush(COLOR_BACKGROUND);
        wc.lpszMenuName = nullptr;
        wc.lpszClassName = ClassName;
        wc.hIconSm = LoadIcon(hInst, IDI_APPLICATION);

        // ウィンドウの登録.
        if (!RegisterClassEx(&wc))
        {
            return false;
        }

        // インスタンスハンドル設定.
        m_hInstance = hInst;

        // ウィンドウの位置と大きさ。主な画面の表示倍率で、基準の大きさを広げる（125%なら1280×720が1600×900）。
		// 外形は、Captionと枠の分だけクライアント領域より広い。
        const HMONITOR primaryMonitor = MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
        const UINT systemDpi = GetDpiForSystem();
        const RECT rc = ComputeWindowedRect(primaryMonitor,
            MulDiv(static_cast<int>(m_baseWidth), static_cast<int>(systemDpi), static_cast<int>(DefaultDpi)),
            MulDiv(static_cast<int>(m_baseHeight), static_cast<int>(systemDpi), static_cast<int>(DefaultDpi)), systemDpi);
        const DWORD style = WindowStyle;

        // ウィンドウを生成.
        m_hWnd = CreateWindowEx(
            0,
            ClassName,
            WindowName,
            style,
            rc.left,
            rc.top,
            rc.right - rc.left,
            rc.bottom - rc.top,
            nullptr,
            nullptr,
            m_hInstance,
            nullptr);

        if (m_hWnd == nullptr)
        {
            return false;
        }

		// 実際のクライアント領域の大きさを、画面の大きさとして使う（Rendererはこの大きさでBackBufferを作る）。
        RECT clientRect{};
        if (GetClientRect(m_hWnd, &clientRect) && clientRect.right > 0 && clientRect.bottom > 0) {
            m_width = static_cast<uint32_t>(clientRect.right);
            m_height = static_cast<uint32_t>(clientRect.bottom);
        }
        m_hasPendingResize = false;

        // ウィンドウを表示.
        ShowWindow(m_hWnd, SW_SHOWNORMAL);

        // ウィンドウを更新.
        UpdateWindow(m_hWnd);

        // ウィンドウにフォーカスを設定.
        SetFocus(m_hWnd);

        // 正常終了.
        return true;
    }

	//----------------------------------------------------------------------------
	//! Win32 Window Classの登録を解除する。
	//----------------------------------------------------------------------------
    void Application::UninitApp()
    {
        // ウィンドウの登録を解除
        if (m_hInstance != nullptr)
        {
            UnregisterClass(ClassName, m_hInstance);
        }

        m_hInstance = nullptr;
        m_hWnd = nullptr;
    }

	//----------------------------------------------------------------------------
	//! OSから届くWindowイベントをImGuiと終了処理へ振り分ける。
	//----------------------------------------------------------------------------
    LRESULT CALLBACK Application::WindowProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp)
    {
		// カーソル捕捉中はマウスイベントだけImGuiから外し、DirectInputへ渡す。
		// ImGuiが使用する入力は先に渡し、処理済みならGame側で重複処理しない。
		const bool isMouseMessage = msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST;
		const bool shouldForwardToImGui =
			!isMouseMessage || ImGuiSystem::IsMouseInputEnabled();
		if (shouldForwardToImGui &&
			ImGui_ImplWin32_WndProcHandler(hWnd, msg, wp, lp))
            return true;

        switch (msg)
        {
        case WM_SIZE:
        {
			// 大きさの変更は保留にしておき、次のフレームの描画前にBackBufferを作り直す（GameのRunFrame）。
            m_isMinimized = wp == SIZE_MINIMIZED;
            if (!m_isMinimized) {
                m_pendingWidth = LOWORD(lp);
                m_pendingHeight = HIWORD(lp);
                m_hasPendingResize = true;
            }
        }
        break;

        case WM_GETMINMAXINFO:
        {
			// クライアント領域が最低限の大きさを下回らないよう、窓の外形の最小値を決める。
            RECT rect = { 0, 0, MinimumClientWidth, MinimumClientHeight };
            AdjustWindowRectExForDpi(&rect, WindowStyle, FALSE, 0, GetDpiForWindow(hWnd));
            auto* info = reinterpret_cast<MINMAXINFO*>(lp);
            info->ptMinTrackSize.x = rect.right - rect.left;
            info->ptMinTrackSize.y = rect.bottom - rect.top;
        }
        break;

        case WM_DPICHANGED:
        {
			// 表示倍率の違う画面へ窓を動かした（または倍率を変えた）。Windowsが勧める位置と大きさへ合わせ、見た目の大きさを保つ。
			// 大きさが変わればWM_SIZEが届き、BackBufferも作り直される。
			// 枠の無い窓は、勧められる大きさにしない。仮想フルスクリーンは画面全体を覆い直す
			// （フルスクリーンで画面を独占している間は、DXGIが窓の大きさを決めるので触らない）。
            if (m_displayMode != DisplayMode::Windowed) {
                if (m_displayMode == DisplayMode::Borderless) {
                    FitToMonitor();
                }
                return 0;
            }
            const RECT* suggested = reinterpret_cast<const RECT*>(lp);
            if (suggested) {
                SetWindowPos(hWnd, nullptr, suggested->left, suggested->top,
                    suggested->right - suggested->left, suggested->bottom - suggested->top,
                    SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;
        }

        case WM_DISPLAYCHANGE:
        {
			// 画面の解像度が変わった。仮想フルスクリーンは、新しい画面全体を覆い直す
			// （フルスクリーンで画面を独占している間は、DXGIが窓の大きさを決めるので触らない）。
            if (m_displayMode == DisplayMode::Borderless && !IsIconic(hWnd)) {
                FitToMonitor();
            }
        }
        break;

        case WM_CLOSE:
        {
			// Clientが断ったら閉じない（DefWindowProcへ渡すとDestroyWindowされる）。
            if (m_client && !m_client->CanClose()) {
                return 0;
            }
        }
        break;

        case WM_DESTROY:
        {
			// RunのLoopへ終了を伝えるWM_QUITをMessage Queueへ追加する。
            PostQuitMessage(0);
        }
        break;

        default:
        { /* DO_NOTHING */ }
        break;
        }

        return DefWindowProc(hWnd, msg, wp, lp);
    }
} // namespace Engine
