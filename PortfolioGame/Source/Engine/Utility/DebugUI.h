#pragma once

#include <cstdint>
#include <d3d11.h>
#include <functional>
#include <string>
#include <vector>
#include "../Application/Application.h"

#include "../../Library/Imgui/imgui.h"
#include "../../Library/Imgui/imgui_impl_dx11.h"
#include "../../Library/Imgui/imgui_impl_win32.h"

namespace Engine {
	// 0は登録失敗・未登録を表し、有効なCallback IDには使用しない。
	using DebugFunctionId = std::uint64_t;
	inline constexpr DebugFunctionId InvalidDebugFunctionId = 0;

	// ImGuiの初期化・1フレーム描画と、製品用Overlay（画面に重ねるHUD）の登録を管理する。
	// Debugビルドでは、同じImGuiのフレームの中でシーンエディタ（Editor::SceneEditor）も描く。
    class DebugUI {
		struct DebugFunctionEntry {
			DebugFunctionId Id = InvalidDebugFunctionId;
			std::function<void()> Function;
			bool IsActive = false;
		};

		static std::vector<DebugFunctionEntry> m_overlayFunctions;
		static DebugFunctionId m_nextDebugFunctionId;
		static ImFont* m_overlayTitleFont;
		static ImFont* m_overlayInstructionFont;
		static ImFont* m_overlayHorrorFont;
		static bool m_mouseInputEnabled;
		// 文字の画像（全部のFontの字を1枚に並べた画像）の大きさ。
		static int m_fontAtlasWidth;
		static int m_fontAtlasHeight;

		// 登録・解除・描画中の安全な走査。
		static DebugFunctionId RegisterFunction(
			std::vector<DebugFunctionEntry>& entries,
			std::function<void()> function);
		static void UnregisterFunction(
			std::vector<DebugFunctionEntry>& entries,
			DebugFunctionId id) noexcept;
		// 解除の印が付いた登録を消す。
		static void RemoveInactiveFunctions(std::vector<DebugFunctionEntry>& entries);
		static void RenderFunctions(
			std::vector<DebugFunctionEntry>& entries);
    public:

		// デバッグUIの初期化。
		// overlayTitleCharactersは、大見出し（64px）に使う文字（UTF-8。同じ字が何度あってもよい）。
		// 大見出しのFontは、英数字・ひらがな・カタカナと、ここで渡した字だけを持つ（日本語の全部の字を64pxで持つと、
		// 文字の画像の大半を、使わない字が占める）。漢字を大見出しに使う時は、ここへ渡す文字に入れる。
		// overlayHorrorCharactersは、倒れた時の見出し（ホラー調の字体。Assets/Fonts/Nosifer-Regular.ttf）に使う文字（英字）。
        static void Init(ID3D11Device* device, ID3D11DeviceContext* context, const char* overlayTitleCharacters = nullptr,
			const char* overlayHorrorCharacters = nullptr);

		// ゲーム画面へ重ねる製品表示（HUD）を登録し、解除に使う一意なIDを返す。
		// シーンエディタの編集モード中（ゲームが止まっている間）は描かない。
		static DebugFunctionId RegisterOverlayFunction(
			std::function<void()> function);

		// 登録済みの製品表示を解除する。描画中の解除でも走査を壊さない。
		static void UnregisterOverlayFunction(DebugFunctionId id) noexcept;

		// 画面中央の大見出しに使う64pxの日本語Fontを返す。
		static ImFont* GetOverlayTitleFont() noexcept;

		// 大見出しの下に添える操作案内用の28px日本語Fontを返す。
		static ImFont* GetOverlayInstructionFont() noexcept;

		// 倒れた時の見出し（「GAME OVER」）に使う、血の垂れるホラー調の字体を返す。
		// 字体のファイルが無くて読めなかった時はnullptr（呼び出し側は大見出しのFontで代わりに描く）。
		static ImFont* GetOverlayHorrorFont() noexcept;

		// text（UTF-8）の字のうち、fontが持っていない字の数（持っていない字は、画面では「?」などの代わりの字になる）。
		// 大見出しのFontは字を絞っているので、出す文言が全部入っているかを、これで確かめる。
		static int CountMissingGlyphs(const ImFont* font, const char* text) noexcept;

		// 文字の画像の大きさ（画素）。性能の計測結果へ、メモリの目安として書く（1画素4バイトでGPUに載る）。
		static void GetFontAtlasSize(int& width, int& height) noexcept {
			width = m_fontAtlasWidth;
			height = m_fontAtlasHeight;
		}

		// デバッグUIの描画
        static void Render();

		// ImGuiが現在マウス入力を使用しているか取得する。
		static bool WantsMouseInput() noexcept;

		// ゲームがカーソルを捕捉している間、ImGuiへのマウス入力だけを止める。
		static void SetMouseInputEnabled(bool enabled) noexcept;
		static bool IsMouseInputEnabled() noexcept { return m_mouseInputEnabled; }

		// デバッグUIの破棄
        static void UninitUI();
    };
} // namespace Engine
