#include "MenuCanvas.h"

#include <algorithm>

#include <d3d11.h>

#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Manager/TextureManager/TextureManager.h"
#include "../../../Engine/Renderer/Renderer.h"
#include "../../../Engine/Resource/Texture/TextureResource.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace UI {
		namespace {
			// 加算の重ね方へ切り替える（ImGuiの描画の途中で呼ばれる）。
			void SetAdditiveBlendState(const ImDrawList* drawList, const ImDrawCmd* command)
			{
				(void)drawList;
				ID3D11DeviceContext* context = Engine::Renderer::GetDeviceContext();
				if (context && command && command->UserCallbackData) {
					const float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
					context->OMSetBlendState(static_cast<ID3D11BlendState*>(command->UserCallbackData), blendFactor, 0xffffffffu);
				}
			}
		}

		CanvasLayout ComputeLayout(float x, float y, float width, float height) noexcept
		{
			CanvasLayout layout;
			layout.Scale = (std::max)(width / CanvasWidth, height / CanvasHeight);
			if (!(layout.Scale > 0.0f)) {
				layout.Scale = 1.0f;
			}
			layout.OriginX = x + (width - CanvasWidth * layout.Scale) * 0.5f;
			layout.OriginY = y + (height - CanvasHeight * layout.Scale) * 0.5f;
			return layout;
		}

		CanvasLayout ComputeWindowLayout() noexcept
		{
			return ComputeLayout(0.0f, 0.0f,
				static_cast<float>(Engine::Application::GetScreenWidth()),
				static_cast<float>(Engine::Application::GetScreenHeight()));
		}

		ImTextureID ToTextureId(const std::shared_ptr<Engine::Resource::TextureResource>& texture) noexcept
		{
			return texture ? reinterpret_cast<ImTextureID>(texture->GetShaderResourceView()) : nullptr;
		}

		ImU32 ToColor(const ImVec4& color, float opacity) noexcept
		{
			return ImGui::ColorConvertFloat4ToU32(ImVec4(color.x, color.y, color.z, std::clamp(color.w * opacity, 0.0f, 1.0f)));
		}

		std::shared_ptr<Engine::Resource::TextureResource> LoadOverlayTexture(const std::string& path, const char* what)
		{
			Engine::Manager::TextureManager& textures = Engine::Manager::TextureManager::Instance();
			std::shared_ptr<Engine::Resource::TextureResource> texture = textures.Load(path, Engine::Resource::TextureColorSpace::Linear);
			if (!texture) {
				Engine::LogError(std::string(what ? what : "画面") + "の画像を読み込めませんでした（その絵は描きません）: " + path + " " + textures.GetLastError());
			}
			return texture;
		}

		AdditiveBlend::AdditiveBlend() noexcept = default;
		AdditiveBlend::~AdditiveBlend() = default;

		bool AdditiveBlend::Create()
		{
			m_state.Reset();
			ID3D11Device* device = Engine::Renderer::GetDevice();
			if (!device) {
				return false;
			}
			D3D11_BLEND_DESC desc = {};
			desc.RenderTarget[0].BlendEnable = TRUE;
			desc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
			desc.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
			desc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
			desc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
			desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
			desc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
			desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
			if (FAILED(device->CreateBlendState(&desc, m_state.ReleaseAndGetAddressOf()))) {
				Engine::LogError("加算の重ね方を作れませんでした（光のにじみは、ふだんの重ね方で描きます）。");
				m_state.Reset();
				return false;
			}
			return true;
		}

		void AdditiveBlend::Reset() noexcept
		{
			m_state.Reset();
		}

		void AdditiveBlend::Begin(ImDrawList& drawList) const
		{
			if (m_state) {
				drawList.AddCallback(SetAdditiveBlendState, m_state.Get());
			}
		}

		void AdditiveBlend::End(ImDrawList& drawList)
		{
			drawList.AddCallback(ImDrawCallback_ResetRenderState, nullptr);
		}
	} // namespace UI
} // namespace Game
