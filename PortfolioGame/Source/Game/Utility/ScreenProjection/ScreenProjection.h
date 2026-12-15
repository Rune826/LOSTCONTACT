//! @file ScreenProjection.h
//! @brief ワールド座標をImGuiの画面座標へ変換する関数と、画面の大きさに合わせたUIの拡縮率

#pragma once

#include "../../../Engine/Utility/CommonTypes.h"
#include "../../../Library/Imgui/imgui.h"

namespace Game {
	namespace Utility {
		//  有効なPlayerCameraのView・Projectionで、ワールド座標をImGuiのメインビューポート上の座標へ変換する。
		//! @param [in]  worldPosition     変換するワールド座標
		//! @param [out] outScreenPosition ImGuiのメインビューポート上の座標。falseの時は書き換えない
		//! @retval true  変換できた（画面の外側でも、奥行きが範囲内ならtrue）
		//! @retval false カメラがない・カメラより後ろ・奥行きが描画範囲外
		bool ProjectToScreen(const Engine::Vector3& worldPosition, ImVec2& outScreenPosition) noexcept;

		//  画面の内側に収まっているかを調べる。
		//! @param [in] screenPosition 調べるImGuiの画面座標
		//! @retval true  メインビューポートの内側（縁を含む）
		//! @retval false 外側・ImGuiが無い
		bool IsInsideViewport(const ImVec2& screenPosition) noexcept;

		//  画面高720pxを基準にしたUIの拡縮率を返す。
		//! @return UIの拡縮率。ImGuiやビューポートが無い時は1
		float GetUiScale() noexcept;
	} // namespace Utility
} // namespace Game
