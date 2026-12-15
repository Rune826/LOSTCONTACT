//! @file ScreenProjection.cpp
//! @brief ワールド座標から画面座標への変換と、UIの拡縮率の実装

#include "ScreenProjection.h"

#include <algorithm>
#include <cmath>

#include "../../Component/PlayerCamera/PlayerCamera.h"

namespace Game {
	namespace Utility {
		namespace {
			constexpr float ReferenceScreenHeight = 720.0f;	//!< UIの拡縮率が1になる画面の高さ（px）
			constexpr float MinimumUiScale = 0.75f;			//!< UIの拡縮率の下限
			constexpr float MaximumUiScale = 2.0f;			//!< UIの拡縮率の上限
		}

		//----------------------------------------------------------------------------
		//! 有効なPlayerCameraのView・Projectionで、ワールド座標をImGuiのメインビューポート上の座標へ変換する。
		//! @detail 画面の外側でも奥行きが範囲内ならtrueを返すので、線の描画ではImGuiの切り抜きに任せられる。
		//----------------------------------------------------------------------------
		bool ProjectToScreen(const Engine::Vector3& worldPosition, ImVec2& outScreenPosition) noexcept
		{
			if (!ImGui::GetCurrentContext()) {
				return false;
			}
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			const Component::PlayerCamera* camera = Component::PlayerCamera::GetActive();
			if (!viewport || viewport->Size.x <= 0.0f || viewport->Size.y <= 0.0f ||
				!camera || !camera->IsActive()) {
				return false;
			}

			const DirectX::SimpleMath::Viewport projectionViewport(
				viewport->Pos.x,
				viewport->Pos.y,
				viewport->Size.x,
				viewport->Size.y);
			const Engine::Vector3 projected = projectionViewport.Project(
				worldPosition,
				camera->GetProjectionMatrix(),
				camera->GetViewMatrix(),
				Engine::Matrix4x4::Identity);
			// 奥行きが0～1の外側なら、カメラの後ろか描画距離の外にある。
			if (!std::isfinite(projected.x) || !std::isfinite(projected.y) ||
				!std::isfinite(projected.z) ||
				projected.z < 0.0f || projected.z > 1.0f) {
				return false;
			}
			outScreenPosition = ImVec2(projected.x, projected.y);
			return true;
		}

		//----------------------------------------------------------------------------
		//! 画面の内側に収まっているかを調べる。
		//! @detail 点で示すUIを、画面外へはみ出させないために使う。
		//----------------------------------------------------------------------------
		bool IsInsideViewport(const ImVec2& screenPosition) noexcept
		{
			if (!ImGui::GetCurrentContext()) {
				return false;
			}
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			return viewport &&
				screenPosition.x >= viewport->Pos.x &&
				screenPosition.x <= viewport->Pos.x + viewport->Size.x &&
				screenPosition.y >= viewport->Pos.y &&
				screenPosition.y <= viewport->Pos.y + viewport->Size.y;
		}

		//----------------------------------------------------------------------------
		//! 画面高720pxを基準にしたUIの拡縮率を返す。
		//! @detail 下限と上限で挟み、極端な解像度でも小さすぎ・大きすぎを防ぐ。
		//----------------------------------------------------------------------------
		float GetUiScale() noexcept
		{
			if (!ImGui::GetCurrentContext()) {
				return 1.0f;
			}
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			if (!viewport || viewport->Size.y <= 0.0f) {
				return 1.0f;
			}
			return std::clamp(
				viewport->Size.y / ReferenceScreenHeight,
				MinimumUiScale,
				MaximumUiScale);
		}
	} // namespace Utility
} // namespace Game
