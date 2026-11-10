#include "ScreenProjection.h"

#include <algorithm>
#include <cmath>

#include "../Component/PlayerCamera/PlayerCamera.h"
#include "../../Engine/Renderer/Renderer.h"

namespace Game {
	namespace Utility {
		namespace {
			constexpr float ReferenceScreenHeight = 720.0f;
			constexpr float MinimumUiScale = 0.75f;
			constexpr float MaximumUiScale = 2.0f;
		}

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
			// エディタの自由カメラで描いている間は、その行列で投影する（頭上のゲージや視界の扇形がずれない）。
			const bool isOverridden = Engine::Renderer::HasCameraOverride();
			const Engine::Vector3 projected = projectionViewport.Project(
				worldPosition,
				isOverridden ? Engine::Renderer::GetCurrentProjectionMatrix() : camera->GetProjectionMatrix(),
				isOverridden ? Engine::Renderer::GetCurrentViewMatrix() : camera->GetViewMatrix(),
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
