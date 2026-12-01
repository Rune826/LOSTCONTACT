#pragma once

#include "../../../Engine/Utility/CommonTypes.h"
#include "../../../Library/Imgui/imgui.h"

namespace Game {
	namespace Utility {
		// 有効なPlayerCameraのView・Projectionで、ワールド座標をImGuiのメインビューポート上の座標へ変換する。
		// カメラがない、カメラより後ろ、奥行きが描画範囲外のときはfalseを返す。
		// 画面の外側でも奥行きが範囲内ならtrueを返すので、線の描画ではImGuiの切り抜きに任せられる。
		bool ProjectToScreen(const Engine::Vector3& worldPosition, ImVec2& outScreenPosition) noexcept;

		// 画面の内側に収まっているか。点で示すUIを、画面外へはみ出させないために使う。
		bool IsInsideViewport(const ImVec2& screenPosition) noexcept;

		// 画面高720pxを基準にしたUIの拡縮率。極端な解像度でも小さすぎ・大きすぎを防ぐ。
		float GetUiScale() noexcept;
	} // namespace Utility
} // namespace Game
