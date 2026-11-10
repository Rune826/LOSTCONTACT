#include <Windows.h>
#include <cstdint>
#include "Application.h"
#include "../Utility/DebugUI.h"
#include "../../Library/Imgui/imgui.h"

// ImGui Win32用のWndProcハンドラ
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace Engine {
    constexpr auto ClassName = TEXT("バージョン：0.1.1");        // ウィンドウクラス名
    constexpr auto WindowName = TEXT("バージョン：0.1.1");       // ウィンドウ名

    HINSTANCE  Application::m_hInstance;        // インスタンスハンドル
    IApplicationClient* Application::m_client = nullptr;
    HWND       Application::m_hWnd;				// ウィンドウハンドル
    uint32_t   Application::m_width;			// ウィンドウの横幅
    uint32_t   Application::m_height;			// ウィンドウの縦幅
    uint32_t   Application::m_pendingWidth = 0;
    uint32_t   Application::m_pendingHeight = 0;
    bool       Application::m_hasPendingResize = false;
    bool       Application::m_isMinimized = false;

    namespace {
		// これより小さくはできない（エディタの窓が並ぶ最低限の大きさ）。
        constexpr LONG MinimumClientWidth = 640;
        constexpr LONG MinimumClientHeight = 360;
		// サイズ変更・最大化・最小化ができる、通常のウィンドウ。
        constexpr DWORD WindowStyle = WS_OVERLAPPEDWINDOW;
    }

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

    Application::Application(uint32_t width, uint32_t height)
    {
        // ウィンドウサイズを設定
        m_width = width;
        m_height = height;
    }

    Application::~Application()
    {

    }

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

        // ウィンドウのサイズを設定.
        RECT rc = {};
        rc.right = static_cast<LONG>(m_width);
        rc.bottom = static_cast<LONG>(m_height);

		// 指定値をClient領域の大きさにするため、Captionと枠の分だけ外形を広げる。
        const DWORD style = WindowStyle;
        AdjustWindowRect(&rc, style, FALSE);

        // ウィンドウを生成.
        m_hWnd = CreateWindowEx(
            0,
            ClassName,
            WindowName,
            style,
            CW_USEDEFAULT,
            CW_USEDEFAULT,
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

        // ウィンドウを表示.
        ShowWindow(m_hWnd, SW_SHOWNORMAL);

        // ウィンドウを更新.
        UpdateWindow(m_hWnd);

        // ウィンドウにフォーカスを設定.
        SetFocus(m_hWnd);

        // 正常終了.
        return true;
    }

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

    LRESULT CALLBACK Application::WindowProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp)
    {
		// カーソル捕捉中はマウスイベントだけImGuiから外し、DirectInputへ渡す。
		// ImGuiが使用する入力は先に渡し、処理済みならGame側で重複処理しない。
		const bool isMouseMessage = msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST;
		const bool shouldForwardToImGui =
			!isMouseMessage || DebugUI::IsMouseInputEnabled();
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
            AdjustWindowRect(&rect, WindowStyle, FALSE);
            auto* info = reinterpret_cast<MINMAXINFO*>(lp);
            info->ptMinTrackSize.x = rect.right - rect.left;
            info->ptMinTrackSize.y = rect.bottom - rect.top;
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
