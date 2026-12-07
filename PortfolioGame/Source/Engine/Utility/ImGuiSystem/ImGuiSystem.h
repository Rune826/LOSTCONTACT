#pragma once

#include <d3d11.h>

#include "../../../Library/Imgui/imgui.h"
#include "../../../Library/Imgui/imgui_impl_dx11.h"
#include "../../../Library/Imgui/imgui_impl_win32.h"

namespace Engine {
	// ImGuiの土台。初期化・終了、文字の画像の組み立て、1フレームの描画の流れ、マウス入力の受け渡しを受け持つ。
	// 1フレームの中で、ゲームUI（GameUI）を描き、Debugビルドではその後にデバッグ表示（DebugUI）を描く。
	class ImGuiSystem {
		static bool m_mouseInputEnabled;
		// 文字の画像（全部のFontの字を1枚に並べた画像）の大きさ。
		static int m_fontAtlasWidth;
		static int m_fontAtlasHeight;
	public:
		// ImGuiを初期化し、既定Fontとゲームの字体を読んで文字の画像を組み立てる。
		// titleCharacters・horrorCharacters・menuCharactersはGameUI::AddFontsへそのまま渡す（意味はそちらに書いてある）。
		static void Init(ID3D11Device* device, ID3D11DeviceContext* context, const char* titleCharacters = nullptr,
			const char* horrorCharacters = nullptr, const char* menuCharacters = nullptr);

		// ImGuiの1フレームを作って描く（ゲームUI → デバッグ表示の順）。
		static void Render();

		// ImGuiの終了処理。
		static void Uninit();

		// ImGuiが現在マウス入力を使用しているか取得する。
		static bool WantsMouseInput() noexcept;

		// ゲームがカーソルを捕捉している間、ImGuiへのマウス入力だけを止める。
		static void SetMouseInputEnabled(bool enabled) noexcept;
		static bool IsMouseInputEnabled() noexcept { return m_mouseInputEnabled; }

		// 文字の画像の大きさ（画素）。性能の計測結果へ、メモリの目安として書く（1画素4バイトでGPUに載る）。
		static void GetFontAtlasSize(int& width, int& height) noexcept {
			width = m_fontAtlasWidth;
			height = m_fontAtlasHeight;
		}
	};
} // namespace Engine
