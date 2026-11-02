#pragma once

#include <cstdint>
#include <d3d11.h>
#include <functional>
#include <vector>
#include "../Application/Application.h"

#include "../../Library/Imgui/imgui.h"
#include "../../Library/Imgui/imgui_impl_dx11.h"
#include "../../Library/Imgui/imgui_impl_win32.h"

namespace Engine {
	// 0は登録失敗・未登録を表し、有効なCallback IDには使用しない。
	using DebugFunctionId = std::uint64_t;
	inline constexpr DebugFunctionId InvalidDebugFunctionId = 0;

	// ImGuiの初期化・1フレーム描画と、製品用Overlay／Debug Window Callbackを管理する。
    class DebugUI {
		struct DebugFunctionEntry {
			DebugFunctionId Id = InvalidDebugFunctionId;
			std::function<void()> Function;
			bool IsActive = false;
		};

		// 製品表示とデバッグ表示を別リストにし、描画順と役割が混ざらないようにする。
		static std::vector<DebugFunctionEntry> m_overlayFunctions;
		static std::vector<DebugFunctionEntry> m_debugFunctions;
		static DebugFunctionId m_nextDebugFunctionId;
		static ImFont* m_overlayTitleFont;
		static ImFont* m_overlayInstructionFont;
		static bool m_mouseInputEnabled;

		// 両リストで登録・解除・安全な走査手順を共通化する。
		static DebugFunctionId RegisterFunction(
			std::vector<DebugFunctionEntry>& entries,
			std::function<void()> function);
		static void UnregisterFunction(
			std::vector<DebugFunctionEntry>& entries,
			DebugFunctionId id) noexcept;
		static void RenderFunctions(
			std::vector<DebugFunctionEntry>& entries);
    public:

		// デバッグUIの初期化
        static void Init(ID3D11Device* device, ID3D11DeviceContext* context);

		// デバッグ表示関数を登録し、解除に使う一意なIDを返す。
		// Releaseでは表示しないため登録せず、InvalidDebugFunctionIdを返す。
		static DebugFunctionId RegisterDebugFunction(
			std::function<void()> function);

		// 登録済み関数を解除する。未登録IDや終了後の呼び出しは何もしない。
		static void UnregisterDebugFunction(DebugFunctionId id) noexcept;

		// ゲーム画面へ重ねる製品表示を登録し、Debug Windowより先に描画する。
		static DebugFunctionId RegisterOverlayFunction(
			std::function<void()> function);

		// 登録済みの製品表示を解除する。描画中の解除でも走査を壊さない。
		static void UnregisterOverlayFunction(DebugFunctionId id) noexcept;

		// 画面中央の大見出しに使う64pxの日本語Fontを返す。
		static ImFont* GetOverlayTitleFont() noexcept;

		// 大見出しの下に添える操作案内用の28px日本語Fontを返す。
		static ImFont* GetOverlayInstructionFont() noexcept;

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
