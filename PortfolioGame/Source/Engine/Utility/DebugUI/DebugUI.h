//! @file DebugUI.h
//! @brief デバッグ用の表示（シーンエディタ）を受け持つDebugUI

#pragma once

#include "../../../Library/Imgui/imgui.h"

namespace Engine {
	//! デバッグ用の表示（Debugビルドだけ。F1で出し入れするシーンエディタ）を受け持つ。
	//! @detail ImGuiの初期化と1フレームの流れはImGuiSystemが持ち、その中から呼ばれる。ゲーム画面へ重ねる物はGameUIが受け持つ。
	//! Releaseビルドでは、配色を既定のダークテーマにするだけで、ほかは何もしない。
	class DebugUI {
	public:
		//  ImGuiの窓の操作の設定と配色を決める。
		//! @param [in,out] io    設定を書き込むImGuiのIO
		//! @param [in,out] style 配色と寸法を書き込むImGuiのスタイル
		static void Configure(ImGuiIO& io, ImGuiStyle& style);

		//  シーンエディタを出しているかを返す。
		//! @retval true  出している（出している間は、ゲームUIを描かない）
		//! @retval false 出していない。Releaseでは常にfalse
		static bool IsEditing() noexcept;

		//  デバッグ表示を描く。
		static void Draw();
	};
} // namespace Engine
