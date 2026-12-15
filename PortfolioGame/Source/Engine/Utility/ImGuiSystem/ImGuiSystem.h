//! @file ImGuiSystem.h
//! @brief ImGuiの初期化・終了と1フレームの描画の流れを受け持つImGuiSystem

#pragma once

#include <d3d11.h>

#include "../../../Library/Imgui/imgui.h"
#include "../../../Library/Imgui/imgui_impl_dx11.h"
#include "../../../Library/Imgui/imgui_impl_win32.h"

namespace Engine {
	//! ImGuiの土台。初期化・終了、文字の画像の組み立て、1フレームの描画の流れ、マウス入力の受け渡しを受け持つ。
	//! @detail 1フレームの中で、ゲームUI（GameUI）を描き、Debugビルドではその後にデバッグ表示（DebugUI）を描く。
	class ImGuiSystem {
		static bool m_mouseInputEnabled;	//!< ImGuiへマウス入力を渡すか
		static int m_fontAtlasWidth;		//!< 文字の画像（全部のFontの字を1枚に並べた画像）の幅（画素）
		static int m_fontAtlasHeight;		//!< 文字の画像（全部のFontの字を1枚に並べた画像）の高さ（画素）
	public:
		//  ImGuiを初期化し、既定Fontとゲームの字体を読んで文字の画像を組み立てる。
		//! @param [in] device         Direct3Dのデバイス
		//! @param [in] context        Direct3Dのデバイスコンテキスト
		//! @param [in] menuCharacters GameUI::AddFontsへそのまま渡す（意味はそちらに書いてある）
		static void Init(ID3D11Device* device, ID3D11DeviceContext* context, const char* menuCharacters = nullptr);

		//  ImGuiの1フレームを作って描く（ゲームUI → デバッグ表示の順）。
		static void Render();

		//  ImGuiの終了処理。
		static void Uninit();

		//  ImGuiが現在マウス入力を使用しているか取得する。
		//! @retval true  使用している
		//! @retval false 使用していない・マウス入力を止めている・初期化前や終了後
		static bool WantsMouseInput() noexcept;

		//  ImGuiへマウス入力を渡すかを決める。
		//! @param [in] enabled falseで止める（ゲームがカーソルを捕捉している間）
		static void SetMouseInputEnabled(bool enabled) noexcept;
		//! ImGuiへマウス入力を渡しているかを返す。
		//! @retval true  渡している
		//! @retval false 止めている（ゲームがカーソルを捕捉している間）
		static bool IsMouseInputEnabled() noexcept { return m_mouseInputEnabled; }

		//! 文字の画像の大きさ（画素）を返す。
		//! @detail 性能の計測結果へ、メモリの目安として書く（1画素4バイトでGPUに載る）。
		//! @param [out] width  幅（画素）
		//! @param [out] height 高さ（画素）
		static void GetFontAtlasSize(int& width, int& height) noexcept {
			width = m_fontAtlasWidth;
			height = m_fontAtlasHeight;
		}
	};
} // namespace Engine
