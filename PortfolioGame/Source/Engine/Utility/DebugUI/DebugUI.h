#pragma once

#include "../../../Library/Imgui/imgui.h"

namespace Engine {
	// デバッグ用の表示（Debugビルドだけ。F1で出し入れするシーンエディタ）を受け持つ。
	// ImGuiの初期化と1フレームの流れはImGuiSystemが持ち、その中から呼ばれる。ゲーム画面へ重ねる物はGameUIが受け持つ。
	// Releaseビルドでは、配色を既定のダークテーマにするだけで、ほかは何もしない。
	class DebugUI {
	public:
		// ImGuiの窓の操作の設定と配色を決める（ImGuiSystem::Initから一度だけ呼ぶ）。
		static void Configure(ImGuiIO& io, ImGuiStyle& style);

		// シーンエディタを出しているか（出している間は、ゲームUIを描かない）。Releaseでは常にfalse。
		static bool IsEditing() noexcept;

		// デバッグ表示を描く（ImGuiのフレームの中で、ゲームUIの後に呼ぶ）。
		static void Draw();
	};
} // namespace Engine
