#include "DebugUI.h"

#include <algorithm>
#include <cfloat>
#include <utility>

#include "../Editor/SceneEditor.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
	HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace Engine {
	// -----------------------------------------------------------------------------
	// スタティックメンバ変数の初期化
	// -----------------------------------------------------------------------------
	std::vector<DebugUI::DebugFunctionEntry> DebugUI::m_overlayFunctions;
	std::vector<DebugUI::DebugFunctionEntry> DebugUI::m_debugFunctions;
	DebugFunctionId DebugUI::m_nextDebugFunctionId = 1;
	ImFont* DebugUI::m_overlayTitleFont = nullptr;
	ImFont* DebugUI::m_overlayInstructionFont = nullptr;
	bool DebugUI::m_mouseInputEnabled = true;
	bool DebugUI::m_isDebugWindowVisible = true;
	bool DebugUI::m_isDebugHostOpen = false;
	std::vector<std::string> DebugUI::m_debugGroups;
	std::vector<std::string> DebugUI::m_frameDebugGroups;
	std::string DebugUI::m_selectedDebugGroup;

	namespace {
		// デバッグ窓を初めて開く時の幅・高さの割合・画面端からの余白（ImGuiが動かした後の位置と大きさを覚える）。
		constexpr float DebugWindowWidth = 380.0f;
		constexpr float DebugWindowHeightRatio = 0.7f;
		constexpr float DebugWindowMargin = 10.0f;
		constexpr float DebugWindowBackgroundAlpha = 0.85f;
	}

    void DebugUI::Init(ID3D11Device* device, ID3D11DeviceContext* context)
    {
		// ImGui本体、Win32入力、Direct3D描画Backendを同じContextへ接続する。
		m_mouseInputEnabled = true;
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
		io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // キーボード操作を有効化
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // ゲームパッド操作を有効化

		// Imguiのスタイルを設定（ダークテーマ）
        ImGui::StyleColorsDark();
        //ImGui::StyleColorsLight();

        io.Fonts->Clear();

        // フォントの読み込み設定
        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.OversampleV = 1;
        cfg.MergeMode = false;

		// 通常のDebug Windowで使う日本語Fontを既定Fontとして登録する。
		io.FontDefault = io.Fonts->AddFontFromFileTTF(
            "C:\\Windows\\Fonts\\meiryo.ttc",
            18.0f,
            &cfg,
			io.Fonts->GetGlyphRangesJapanese()  // 日本語フォントのグリフ範囲を指定
        );

		// 製品用Overlayの大見出しは、拡大描画ではなく専用サイズで鮮明に表示する。
		m_overlayTitleFont = io.Fonts->AddFontFromFileTTF(
			"C:\\Windows\\Fonts\\meiryo.ttc",
			64.0f,
			&cfg,
			io.Fonts->GetGlyphRangesJapanese());

		// 操作案内は大見出しより小さい専用Fontで、情報の優先度を見分けやすくする。
		m_overlayInstructionFont = io.Fonts->AddFontFromFileTTF(
			"C:\\Windows\\Fonts\\meiryo.ttc",
			28.0f,
			&cfg,
			io.Fonts->GetGlyphRangesJapanese());
		if (!m_overlayInstructionFont) {
			// 専用Fontを読めない環境でも、既存の標準Fontで案内自体は表示する。
			m_overlayInstructionFont = io.FontDefault;
		}
        io.Fonts->Build();

        // Setup Platform/Renderer backends
        ImGui_ImplWin32_Init(Application::GetWindowHandle());
        ImGui_ImplDX11_Init(device, context);
    }

    void DebugUI::UninitUI() {
		// Sceneより先に終了しても、破棄済みComponentを次回参照しないよう登録を消す。
		m_overlayFunctions.clear();
		m_debugFunctions.clear();
		m_overlayTitleFont = nullptr;
		m_overlayInstructionFont = nullptr;

		// ImGuiの終了処理
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
		m_mouseInputEnabled = true;
    }

	DebugFunctionId DebugUI::RegisterDebugFunction(
		std::function<void()> function)
	{
#ifdef _DEBUG
		return RegisterFunction(m_debugFunctions, std::move(function));
#else
		// Releaseでは描画しないため、解除済み要素が溜まらないよう登録自体を行わない。
		(void)function;
		return InvalidDebugFunctionId;
#endif
	}

	void DebugUI::UnregisterDebugFunction(DebugFunctionId id) noexcept
	{
		UnregisterFunction(m_debugFunctions, id);
	}

	DebugFunctionId DebugUI::RegisterOverlayFunction(
		std::function<void()> function)
	{
		return RegisterFunction(m_overlayFunctions, std::move(function));
	}

	void DebugUI::UnregisterOverlayFunction(DebugFunctionId id) noexcept
	{
		UnregisterFunction(m_overlayFunctions, id);
	}

	ImFont* DebugUI::GetOverlayTitleFont() noexcept
	{
		return m_overlayTitleFont;
	}

	ImFont* DebugUI::GetOverlayInstructionFont() noexcept
	{
		return m_overlayInstructionFont;
	}

    void DebugUI::Render() {
		// Backendの新規Frame→Window構築→GPU描画を1回の描画処理として完結させる。
        // ImGuiの新しいフレームを開始
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
		if (!m_mouseInputEnabled) {
			// Platform Backendが毎フレーム取得する非表示カーソル位置をHover判定から外す。
			ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX);
		}
        ImGui::NewFrame();

		// 製品表示を先に構築し、開発中はDebug Windowをその上から確認できるようにする。
		RenderFunctions(m_overlayFunctions);

#ifdef _DEBUG
		// 開発用のDebug表示はDebugビルドだけで出し、Releaseでは製品表示のみにする。
		// 窓が何枚も重ならないよう、画面右の1枚の窓へまとめ、グループごとのタブに分ける。F1で出し入れする。
		if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) {
			m_isDebugWindowVisible = !m_isDebugWindowVisible;
		}
		m_frameDebugGroups.clear();
		m_isDebugHostOpen = false;
		bool isHostBegun = false;
		if (m_isDebugWindowVisible) {
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			ImGui::SetNextWindowPos(
				ImVec2(viewport->Pos.x + viewport->Size.x - DebugWindowWidth - DebugWindowMargin, viewport->Pos.y + DebugWindowMargin),
				ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowSize(
				ImVec2(DebugWindowWidth, viewport->Size.y * DebugWindowHeightRatio), ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowBgAlpha(DebugWindowBackgroundAlpha);
			isHostBegun = true;
			if (ImGui::Begin("デバッグ（F1で表示切替）###DebugHost")) {
				const ImGuiIO& io = ImGui::GetIO();
				ImGui::Text("%.2f ms/frame（%.1f FPS）", 1000.0f / io.Framerate, io.Framerate);
				if (!m_debugGroups.empty() && ImGui::BeginTabBar("##DebugGroups")) {
					for (const std::string& group : m_debugGroups) {
						if (ImGui::BeginTabItem(group.c_str())) {
							m_selectedDebugGroup = group;
							ImGui::EndTabItem();
						}
					}
					ImGui::EndTabBar();
				}
				m_isDebugHostOpen = true;
			}
		}

		RenderFunctions(m_debugFunctions);

		if (isHostBegun) {
			ImGui::End();
		}
		m_isDebugHostOpen = false;
		// 次のフレームのタブは、このフレームに見出しを描こうとしたグループ（登録の順）から作る。
		m_debugGroups = m_frameDebugGroups;

		// シーンエディタ（ヒエラルキー・インスペクター・ギズモ）。F2で編集モード、F3で窓を出し入れする。
		Editor::SceneEditor::Instance().Draw();
#endif

        // フレームのレンダリングを完了
        ImGui::Render();
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    }

	bool DebugUI::BeginDebugPanel(const char* group, const char* section)
	{
		if (!group || !section || !ImGui::GetCurrentContext()) {
			return false;
		}
		if (std::find(m_frameDebugGroups.begin(), m_frameDebugGroups.end(), group) == m_frameDebugGroups.end()) {
			m_frameDebugGroups.emplace_back(group);
		}
		if (!m_isDebugHostOpen || m_selectedDebugGroup != group) {
			return false;
		}
		// 見出しごとにIDを分け、別の部品が同じ名前のスライダーを持っていても混ざらないようにする。
		ImGui::PushID(section);
		ImGui::SeparatorText(section);
		return true;
	}

	void DebugUI::EndDebugPanel()
	{
		ImGui::PopID();
		ImGui::Spacing();
	}

	bool DebugUI::WantsMouseInput() noexcept
	{
		// 初期化前や終了後に呼ばれても安全にfalseを返す。
		return m_mouseInputEnabled && ImGui::GetCurrentContext() &&
			ImGui::GetIO().WantCaptureMouse;
	}

	void DebugUI::SetMouseInputEnabled(bool enabled) noexcept
	{
		if (m_mouseInputEnabled == enabled) {
			return;
		}

		m_mouseInputEnabled = enabled;
		if (ImGui::GetCurrentContext()) {
			if (!enabled) {
				// 捕捉クリックやドラッグのボタン状態とOS側のマウスキャプチャを解放する。
				const HWND windowHandle = Application::GetWindowHandle();
				if (windowHandle) {
					ImGui_ImplWin32_WndProcHandler(windowHandle, WM_LBUTTONUP, 0, 0);
					ImGui_ImplWin32_WndProcHandler(windowHandle, WM_RBUTTONUP, 0, 0);
					ImGui_ImplWin32_WndProcHandler(windowHandle, WM_MBUTTONUP, 0, 0);
					ImGui_ImplWin32_WndProcHandler(
						windowHandle, WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON1), 0);
					ImGui_ImplWin32_WndProcHandler(
						windowHandle, WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON2), 0);
				}
			}
			// ロック前の押下と位置を残さず、再表示後の誤操作を防ぐ。
			ImGui::GetIO().ClearInputMouse();
		}
	}

	DebugFunctionId DebugUI::RegisterFunction(
		std::vector<DebugFunctionEntry>& entries,
		std::function<void()> function)
	{
		if (!function) {
			return InvalidDebugFunctionId;
		}

		// 0は無効IDとして予約し、両リストを通して過去のIDを再利用しない。
		if (m_nextDebugFunctionId == InvalidDebugFunctionId) {
			return InvalidDebugFunctionId;
		}

		const DebugFunctionId id = m_nextDebugFunctionId++;
		entries.push_back({ id, std::move(function), true });
		return id;
	}

	void DebugUI::UnregisterFunction(
		std::vector<DebugFunctionEntry>& entries,
		DebugFunctionId id) noexcept
	{
		if (id == InvalidDebugFunctionId) {
			return;
		}

		for (DebugFunctionEntry& entry : entries) {
			if (entry.Id == id) {
				// Render中でも安全なよう、その場では要素を消さず無効化だけ行う。
				entry.IsActive = false;
				entry.Function = {};
				return;
			}
		}
	}

	void DebugUI::RenderFunctions(
		std::vector<DebugFunctionEntry>& entries)
	{
		// このフレーム開始時点の登録数だけを処理し、描画中の追加は次フレームへ回す。
		const std::size_t functionCount = entries.size();
		for (std::size_t index = 0; index < functionCount; ++index) {
			if (!entries[index].IsActive || !entries[index].Function) {
				continue;
			}

			// Callback中にvectorが再配置されても参照を保持しないよう関数を複製する。
			std::function<void()> function = entries[index].Function;
			function();
		}

		entries.erase(
			std::remove_if(
				entries.begin(),
				entries.end(),
				[](const DebugFunctionEntry& entry) {
					return !entry.IsActive;
				}),
			entries.end());
	}
} // namespace Engine
