//! @file ImGuiSystem.cpp
//! @brief ImGuiSystemの実装

#include "ImGuiSystem.h"

#include <cfloat>
#include <filesystem>
#include <string>
#include <system_error>

#include "../../Application/Application.h"
#include "../Debug/Debug.h"
#include "../DebugUI/DebugUI.h"
#include "../GameUI/GameUI.h"

//! ImGui Win32用のWndProcハンドラ（ImGuiのWin32の受け口が定義する）。
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
	HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace Engine {
	namespace {
		//! 既定Font（シーンエディタの文字）の大きさ。Unityの文字に近い大きさにする。
		constexpr float DefaultFontSize = 15.0f;
	}

	// -----------------------------------------------------------------------------
	// スタティックメンバ変数の初期化
	// -----------------------------------------------------------------------------
	bool ImGuiSystem::m_mouseInputEnabled = true;
	int ImGuiSystem::m_fontAtlasWidth = 0;
	int ImGuiSystem::m_fontAtlasHeight = 0;

	//----------------------------------------------------------------------------
	//! ImGuiを初期化し、既定Fontとゲームの字体を読んで文字の画像を組み立てる。
	//! @detail 組み立てた文字の画像はここでGPUへ渡し、CPU側の画像とFontファイルの中身は捨てる。
	//! このため、デバイスを作り直す時は、Initからやり直す。
	//----------------------------------------------------------------------------
	void ImGuiSystem::Init(ID3D11Device* device, ID3D11DeviceContext* context, const char* menuCharacters)
	{
		// ImGui本体、Win32入力、Direct3D描画Backendを同じContextへ接続する。
		m_mouseInputEnabled = true;
		IMGUI_CHECKVERSION();
		ImGui::CreateContext();
		ImGuiIO& io = ImGui::GetIO();
		io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // キーボード操作を有効化
		io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // ゲームパッド操作を有効化

		// 窓の操作の設定と配色（Debugはシーンエディタ用、Releaseは既定のダークテーマ）。
		DebugUI::Configure(io, ImGui::GetStyle());

		io.Fonts->Clear();
		// 文字の画像の高さを、2の累乗へ切り上げない（切り上げると、最大で倍近くが空きになる）。
		io.Fonts->Flags |= ImFontAtlasFlags_NoPowerOfTwoHeight;

		// フォントの読み込み設定
		ImFontConfig cfg;
		cfg.OversampleH = 2;
		cfg.OversampleV = 1;
		cfg.MergeMode = false;

		constexpr const char* JapaneseFontPath = "C:\\Windows\\Fonts\\meiryo.ttc";
		std::error_code fontError;

		// エディタと操作案内のFontで作る字。ImGuiの日本語の範囲（常用漢字を中心に約3,000字）に、範囲に無いがUIに出す字を足す。
		// 範囲に無い字は「?」で表示される（インスペクターの「匍匐」が文字化けしていた）。UIに出す文言に新しい字を使ったら、ここへ足す。
		// 字の範囲は、文字の画像を組み立てるまでImGuiが参照するので、関数を出ても残る所へ置く。
		static ImVector<ImWchar> japaneseRanges;
		japaneseRanges.clear();
		{
			ImFontGlyphRangesBuilder builder;
			builder.AddRanges(io.Fonts->GetGlyphRangesJapanese());
			builder.AddText(reinterpret_cast<const char*>(u8"匍匐→←↑↓※"));
			builder.BuildRanges(&japaneseRanges);
		}

		// シーンエディタの窓で使う既定Font。Unityのエディタを日本語表示にした時と同じ書体にする。
		// Unityは、Editor/Data/Resources/fontsettings.txt の「Japanese|Inter-Regular=Yu Gothic UI Regular, Meiryo UI, …」の順に、
		// PCに入っている最初の書体を使う。同じ順で探す。.ttc は1つのファイルに複数の書体が入っているので、何番目かも指定する
		// （Yu Gothic UI Regular は YuGothM.ttc の2番目、Meiryo UI は meiryo.ttc の3番目）。
		// ゲームUIの字（操作案内とメニュー。GameUI::AddFonts）は、今までどおりメイリオのまま変えない。
		struct EditorFontCandidate {
			const char* Path;
			int FaceIndex;
			float OffsetY;	// 字を上下へずらす量（画素）。書体ごとに、行の中での字の高さが違うのをそろえる
		};
		static constexpr EditorFontCandidate editorFontCandidates[] = {
			{ "C:\\Windows\\Fonts\\YuGothM.ttc", 1, -1.0f },	// Yu Gothic UI Regular（そのままだと、行の中で少し下に寄る）
			{ "C:\\Windows\\Fonts\\meiryo.ttc", 2, 0.0f },		// Meiryo UI
			{ JapaneseFontPath, 0, 0.0f },						// メイリオ（以前の既定Font）
		};
		for (const EditorFontCandidate& candidate : editorFontCandidates) {
			if (!std::filesystem::exists(candidate.Path, fontError)) {
				continue;
			}
			ImFontConfig editorCfg = cfg;
			editorCfg.FontNo = candidate.FaceIndex;
			editorCfg.GlyphOffset.y = candidate.OffsetY;
			io.FontDefault = io.Fonts->AddFontFromFileTTF(
				candidate.Path,
				DefaultFontSize,
				&editorCfg,
				japaneseRanges.Data);  // 日本語の範囲と、足した字
			if (io.FontDefault) {
				break;
			}
		}

		// ゲームUIの字体（操作案内・メニューの太字）。
		GameUI::AddFonts(*io.Fonts, cfg, japaneseRanges.Data, menuCharacters);

		// 読めなかったFontは、既定Fontで代わりに表示する（Fontが1つも無いまま組み立てると落ちる）。
		if (!io.FontDefault) {
			io.FontDefault = io.Fonts->AddFontDefault();
		}
		GameUI::FillMissingFonts(io.FontDefault);
		io.Fonts->Build();
		m_fontAtlasWidth = io.Fonts->TexWidth;
		m_fontAtlasHeight = io.Fonts->TexHeight;

		// Setup Platform/Renderer backends
		ImGui_ImplWin32_Init(Application::GetWindowHandle());
		ImGui_ImplDX11_Init(device, context);
		// 文字の画像を、ここでGPUへ渡しておく（渡さなければ、最初のフレームで渡される。起動の時間を測る時に、Fontの分をまとめて数えるため）。
		ImGui_ImplDX11_CreateDeviceObjects();
		// GPUへ渡した後は、CPU側の画像（1画素1バイトの物と4バイトの物）と、読み込んだFontファイルの中身は要らない。
		// 今まで：持ったままだった（4096×4096の時、合わせて約80MBと、Fontファイル3回ぶん）。 変更後：捨てる。
		// 捨てた後は、文字の画像を組み立て直せない（デバイスを作り直す時は、Initからやり直す）。
		io.Fonts->ClearTexData();
		io.Fonts->ClearInputData();
		LogInfo("文字の画像: " + std::to_string(m_fontAtlasWidth) + " x " + std::to_string(m_fontAtlasHeight) + " 画素");
	}

	//----------------------------------------------------------------------------
	//! ImGuiの終了処理。ゲームUIの登録を消してから、ImGuiを終える。
	//----------------------------------------------------------------------------
	void ImGuiSystem::Uninit()
	{
		// Sceneより先に終了しても、破棄済みComponentを次回参照しないよう、ゲームUIの登録を消す。
		GameUI::Clear();

		// ImGuiの終了処理
		ImGui_ImplDX11_Shutdown();
		ImGui_ImplWin32_Shutdown();
		ImGui::DestroyContext();
		m_mouseInputEnabled = true;
	}

	//----------------------------------------------------------------------------
	//! ImGuiの1フレームを作って描く（ゲームUI → デバッグ表示の順）。
	//----------------------------------------------------------------------------
	void ImGuiSystem::Render()
	{
		// Backendの新規Frame→Window構築→GPU描画を1回の描画処理として完結させる。
		// ImGuiの新しいフレームを開始
		ImGui_ImplDX11_NewFrame();
		ImGui_ImplWin32_NewFrame();
		if (!m_mouseInputEnabled) {
			// Platform Backendが毎フレーム取得する非表示カーソル位置をHover判定から外す。
			ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX);
		}
		ImGui::NewFrame();

		// エディタを出している間は、ゲームUIを描かない（全画面の座標で描く物なので、シーン窓の画像と合わない）。
		if (!DebugUI::IsEditing()) {
			GameUI::Render();
		}
		else {
			GameUI::SkipFrame();
		}

		// デバッグ表示（Debugビルドだけ。シーンエディタ）。
		DebugUI::Draw();

		// フレームのレンダリングを完了
		ImGui::Render();
		ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
	}

	//----------------------------------------------------------------------------
	//! ImGuiが現在マウス入力を使用しているか取得する。
	//----------------------------------------------------------------------------
	bool ImGuiSystem::WantsMouseInput() noexcept
	{
		// 初期化前や終了後に呼ばれても安全にfalseを返す。
		return m_mouseInputEnabled && ImGui::GetCurrentContext() &&
			ImGui::GetIO().WantCaptureMouse;
	}

	//----------------------------------------------------------------------------
	//! ImGuiへマウス入力を渡すかを決める。
	//! @detail ゲームがカーソルを捕捉している間、ImGuiへのマウス入力だけを止める。
	//! 切り替える時は、ImGuiが覚えているマウスのボタンと位置を消す。
	//----------------------------------------------------------------------------
	void ImGuiSystem::SetMouseInputEnabled(bool enabled) noexcept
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
} // namespace Engine
