#include "DebugUI.h"

#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <utility>

#include "../Editor/EditorStyle.h"
#include "../Editor/SceneEditor.h"
#include "Debug.h"
#include "../../Library/Imgui/imgui_internal.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
	HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace Engine {
	namespace {
		// 既定Font（シーンエディタの文字）の大きさ。Unityの文字に近い大きさにする。
		constexpr float DefaultFontSize = 15.0f;
		// 倒れた時の見出しのホラー調の字体（SIL Open Font License。許諾文は同じ場所のNosifer-OFL.txt）。
		constexpr const char* HorrorFontPath = "Assets/Fonts/Nosifer-Regular.ttf";
		// 字の画像に作る大きさ。画面へはこれ以下に縮めて描く（拡大するとぼやける）。
		constexpr float HorrorFontSize = 176.0f;

		// 字体のファイルとして読めそうか（TrueType・OpenTypeの見出しがあり、表の一覧と、どの表もファイルの中に収まっているか）。
		// ImGuiは、字体でない中身を渡されると、Debugでは表明で止まり、Releaseでは文字の画像を組み立てられない。途中で切れた
		// ファイルは、表を読む時にファイルの外を読む。配った先でファイルが壊れていても代わりのFontで続けられるよう、渡す前に確かめる。
		bool IsUsableFontFile(const char* path)
		{
			std::ifstream file(path, std::ios::binary | std::ios::ate);
			if (!file) {
				return false;
			}
			const std::uint64_t size = static_cast<std::uint64_t>(file.tellg());
			constexpr std::uint64_t HeaderSize = 12;
			constexpr std::uint64_t RecordSize = 16;
			unsigned char header[HeaderSize];
			file.seekg(0);
			if (size < HeaderSize || !file.read(reinterpret_cast<char*>(header), HeaderSize)) {
				return false;
			}
			const auto readBig32 = [](const unsigned char* bytes) {
				return (static_cast<std::uint32_t>(bytes[0]) << 24) | (static_cast<std::uint32_t>(bytes[1]) << 16) |
					(static_cast<std::uint32_t>(bytes[2]) << 8) | static_cast<std::uint32_t>(bytes[3]);
			};
			// 0x00010000（TrueType）・'OTTO'（OpenType）・'true'（古いMacのTrueType）。
			const std::uint32_t tag = readBig32(header);
			if (tag != 0x00010000u && tag != 0x4F54544Fu && tag != 0x74727565u) {
				return false;
			}
			const std::uint64_t tableCount = (static_cast<std::uint64_t>(header[4]) << 8) | header[5];
			if (tableCount == 0 || HeaderSize + tableCount * RecordSize > size) {
				return false;
			}
			for (std::uint64_t index = 0; index < tableCount; ++index) {
				// 表の一覧の1件：名前・検査の値・ファイルの先頭からの位置・長さ（各4バイト）。
				unsigned char record[RecordSize];
				if (!file.read(reinterpret_cast<char*>(record), RecordSize)) {
					return false;
				}
				const std::uint64_t offset = readBig32(record + 8);
				const std::uint64_t length = readBig32(record + 12);
				if (offset > size || length > size - offset) {
					return false;
				}
			}
			return true;
		}
	}

	// -----------------------------------------------------------------------------
	// スタティックメンバ変数の初期化
	// -----------------------------------------------------------------------------
	std::vector<DebugUI::DebugFunctionEntry> DebugUI::m_overlayFunctions;
	DebugFunctionId DebugUI::m_nextDebugFunctionId = 1;
	ImFont* DebugUI::m_overlayTitleFont = nullptr;
	ImFont* DebugUI::m_overlayInstructionFont = nullptr;
	ImFont* DebugUI::m_overlayHorrorFont = nullptr;
	bool DebugUI::m_mouseInputEnabled = true;
	int DebugUI::m_fontAtlasWidth = 0;
	int DebugUI::m_fontAtlasHeight = 0;

    void DebugUI::Init(ID3D11Device* device, ID3D11DeviceContext* context, const char* overlayTitleCharacters,
		const char* overlayHorrorCharacters)
    {
		// ImGui本体、Win32入力、Direct3D描画Backendを同じContextへ接続する。
		m_mouseInputEnabled = true;
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
		io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // キーボード操作を有効化
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // ゲームパッド操作を有効化

#ifdef _DEBUG
		// シーンエディタの窓をドッキングでき、窓はタイトルバー（タブ）でだけ動かす（シーン窓の中のドラッグで窓が動かないように）。
		io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
		io.ConfigWindowsMoveFromTitleBarOnly = true;
		// 数値の欄（DragFloatなど）は、クリックして離すだけでキーボードで打てるようにする（ドラッグすれば値が動く）。
		// シーンエディタのインスペクターで、値を直接打ち込むため。
		io.ConfigDragClickToInputText = true;
		// エディタはUnityのダークテーマに合わせた配色と寸法にする。
		Editor::EditorStyle::Apply(ImGui::GetStyle());
#else
		// Imguiのスタイルを設定（ダークテーマ）
		ImGui::StyleColorsDark();
#endif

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
			builder.AddText(reinterpret_cast<const char*>(u8"匍匐→※"));
			builder.BuildRanges(&japaneseRanges);
		}

		// シーンエディタの窓で使う既定Font。Unityのエディタを日本語表示にした時と同じ書体にする。
		// Unityは、Editor/Data/Resources/fontsettings.txt の「Japanese|Inter-Regular=Yu Gothic UI Regular, Meiryo UI, …」の順に、
		// PCに入っている最初の書体を使う。同じ順で探す。.ttc は1つのファイルに複数の書体が入っているので、何番目かも指定する
		// （Yu Gothic UI Regular は YuGothM.ttc の2番目、Meiryo UI は meiryo.ttc の3番目）。
		// 製品の画面に出す字（下の大見出しと操作案内）は、今までどおりメイリオのまま変えない。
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

		if (std::filesystem::exists(JapaneseFontPath, fontError)) {
			// 製品用Overlayの大見出しは、拡大描画ではなく専用サイズで鮮明に表示する。
			// 今まで：64pxでも日本語の全部の字（約3,000字）を作っていた。大見出しに出すのは数文字なのに、文字の画像の大半を占めていた。
			// 変更後：英数字・句読点・ひらがな・カタカナと、呼び出し側が渡した字だけを作る（同じ字の絵は、今までと1画素も変わらない）。
			static const ImWchar titleBaseRanges[] = {
				0x0020, 0x007E,		// 英数字と記号
				0x3000, 0x3002,		// 全角の空白・「、」「。」
				0x300C, 0x300D,		// 「」
				0x3041, 0x3096,		// ひらがな
				0x30A1, 0x30FC,		// カタカナと「・」「ー」
				0xFF01, 0xFF01,		// ！
				0xFF1F, 0xFF1F,		// ？
				0,
			};
			// 字の範囲は、文字の画像を組み立てるまでImGuiが参照するので、関数を出ても残る所へ置く。
			static ImVector<ImWchar> titleRanges;
			titleRanges.clear();
			ImFontGlyphRangesBuilder titleBuilder;
			titleBuilder.AddRanges(titleBaseRanges);
			if (overlayTitleCharacters) {
				titleBuilder.AddText(overlayTitleCharacters);
			}
			titleBuilder.BuildRanges(&titleRanges);
			m_overlayTitleFont = io.Fonts->AddFontFromFileTTF(
				JapaneseFontPath, 64.0f, &cfg, titleRanges.Data);

			// 操作案内は大見出しより小さい専用Fontで、情報の優先度を見分けやすくする。
			m_overlayInstructionFont = io.Fonts->AddFontFromFileTTF(
				JapaneseFontPath, 28.0f, &cfg, japaneseRanges.Data);
		}
		else {
			LogWarning("日本語フォント（meiryo.ttc）が無いので、ImGuiの既定フォントで表示します（日本語は表示できません）。");
		}
		// 倒れた時の見出しのホラー調の字体。出す字（英字）だけを作る（大きくても、字の画像はわずかで済む）。
		m_overlayHorrorFont = nullptr;
		const bool hasHorrorFontFile = std::filesystem::exists(HorrorFontPath, fontError);
		if (overlayHorrorCharacters && hasHorrorFontFile && IsUsableFontFile(HorrorFontPath)) {
			// 字の範囲は、文字の画像を組み立てるまでImGuiが参照するので、関数を出ても残る所へ置く。
			static ImVector<ImWchar> horrorRanges;
			horrorRanges.clear();
			ImFontGlyphRangesBuilder horrorBuilder;
			horrorBuilder.AddText(overlayHorrorCharacters);
			horrorBuilder.BuildRanges(&horrorRanges);
			m_overlayHorrorFont = io.Fonts->AddFontFromFileTTF(HorrorFontPath, HorrorFontSize, &cfg, horrorRanges.Data);
		}
		else if (overlayHorrorCharacters) {
			LogWarning(std::string("倒れた時の見出しの字体（") + HorrorFontPath +
				(hasHorrorFontFile ? "）が壊れているので、大見出しのFontで代わりに表示します。" : "）が無いので、大見出しのFontで代わりに表示します。"));
		}
		// 読めなかったFontは、既定Fontで代わりに表示する（Fontが1つも無いまま組み立てると落ちる）。
		if (!io.FontDefault) {
			io.FontDefault = io.Fonts->AddFontDefault();
		}
		if (!m_overlayTitleFont) {
			m_overlayTitleFont = io.FontDefault;
		}
		if (!m_overlayInstructionFont) {
			m_overlayInstructionFont = io.FontDefault;
		}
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

    void DebugUI::UninitUI() {
		// Sceneより先に終了しても、破棄済みComponentを次回参照しないよう登録を消す。
		m_overlayFunctions.clear();
		m_overlayTitleFont = nullptr;
		m_overlayInstructionFont = nullptr;
		m_overlayHorrorFont = nullptr;

		// ImGuiの終了処理
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
		m_mouseInputEnabled = true;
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

	ImFont* DebugUI::GetOverlayHorrorFont() noexcept
	{
		return m_overlayHorrorFont;
	}

	int DebugUI::CountMissingGlyphs(const ImFont* font, const char* text) noexcept
	{
		if (!font || !text) {
			return 0;
		}
		int missing = 0;
		const char* end = text + std::strlen(text);
		while (text < end) {
			unsigned int character = 0;
			const int length = ImTextCharFromUtf8(&character, text, end);
			if (length <= 0) {
				break;
			}
			text += length;
			// 改行は字として描かない。
			if (character == '\n' || character == '\r') {
				continue;
			}
			if (!font->FindGlyphNoFallback(static_cast<ImWchar>(character))) {
				++missing;
			}
		}
		return missing;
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

#ifdef _DEBUG
		// エディタを出している間は、製品表示を描かない（全画面の座標で描く物なので、シーン窓の画像と合わない）。
		const bool isEditing = Editor::SceneEditor::Instance().IsEditorOpen();
#else
		const bool isEditing = false;
#endif
		if (!isEditing) {
			RenderFunctions(m_overlayFunctions);
		}
		else {
			// 描かない間も、Sceneの作り直しで解除された登録を溜めない。
			RemoveInactiveFunctions(m_overlayFunctions);
		}

#ifdef _DEBUG
		// シーンエディタ（F1で出し入れする。メニュー・ツールバー・ドッキングした窓・ギズモ）。
		Editor::SceneEditor::Instance().Draw();
#endif

        // フレームのレンダリングを完了
        ImGui::Render();
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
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

		// 0は無効IDとして予約し、過去のIDを再利用しない。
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
		RemoveInactiveFunctions(entries);
	}

	void DebugUI::RemoveInactiveFunctions(std::vector<DebugFunctionEntry>& entries)
	{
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
