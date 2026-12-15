//! @file MenuCanvas.cpp
//! @brief メニューの画面で共通に使う置き方・画像の読み込み・加算の重ね方の実装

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
			//----------------------------------------------------------------------------
			//! 加算の重ね方へ切り替える（ImGuiの描画の途中で呼ばれる）。
			//! @param [in] drawList 呼んだ描画の一覧（使わない）
			//! @param [in] command  呼んだ描画の指示。UserCallbackDataに重ね方が入っている
			//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 左上(x, y)・大きさ(width, height)の範囲を覆う置き方を求める。
		//! @detail 範囲いっぱいに覆うよう拡大し、真ん中へ寄せる（はみ出た端は切れる）。拡大率が0以下か数でなければ1にする。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 窓の中の画素（マウスの位置と同じ座標）を覆う置き方を求める。
		//! @detail メニューの当たり判定に使う。
		//----------------------------------------------------------------------------
		CanvasLayout ComputeWindowLayout() noexcept
		{
			return ComputeLayout(0.0f, 0.0f,
				static_cast<float>(Engine::Application::GetScreenWidth()),
				static_cast<float>(Engine::Application::GetScreenHeight()));
		}

		//----------------------------------------------------------------------------
		//! 画像をImGuiの絵として渡す識別子へ変える。
		//----------------------------------------------------------------------------
		ImTextureID ToTextureId(const std::shared_ptr<Engine::Resource::TextureResource>& texture) noexcept
		{
			return texture ? reinterpret_cast<ImTextureID>(texture->GetShaderResourceView()) : nullptr;
		}

		//----------------------------------------------------------------------------
		//! 色に不透明度を掛けて、ImGuiの色の値へ変える。
		//----------------------------------------------------------------------------
		ImU32 ToColor(const ImVec4& color, float opacity) noexcept
		{
			return ImGui::ColorConvertFloat4ToU32(ImVec4(color.x, color.y, color.z, std::clamp(color.w * opacity, 0.0f, 1.0f)));
		}

		//----------------------------------------------------------------------------
		//! 画面に重ねる画像を読む。
		//! @detail ImGuiは書き出し先（8ビットのUNORM）へ値をそのまま書くので、色の画像でもsRGBからリニアへ直させない。
		//! 読めなければnullptrを返し、whatを添えてエラーログを出す。
		//----------------------------------------------------------------------------
		std::shared_ptr<Engine::Resource::TextureResource> LoadOverlayTexture(const std::string& path, const char* what)
		{
			Engine::Manager::TextureManager& textures = Engine::Manager::TextureManager::Instance();
			std::shared_ptr<Engine::Resource::TextureResource> texture = textures.Load(path, Engine::Resource::TextureColorSpace::Linear);
			if (!texture) {
				Engine::LogError(std::string(what ? what : "画面") + "の画像を読み込めませんでした（その絵は描きません）: " + path + " " + textures.GetLastError());
			}
			return texture;
		}

		//----------------------------------------------------------------------------
		//! まだ重ね方を作っていない状態で作る。
		//----------------------------------------------------------------------------
		AdditiveBlend::AdditiveBlend() noexcept = default;
		//----------------------------------------------------------------------------
		//! 重ね方を手放す。
		//! @detail .hではID3D11BlendStateを前方宣言だけしているので、d3d11.hを読み込んだ.cppで消す。
		//----------------------------------------------------------------------------
		AdditiveBlend::~AdditiveBlend() = default;

		//----------------------------------------------------------------------------
		//! 加算の重ね方を作る。
		//! @detail 色は「色×不透明度」を下の色へ足し、書き出し先の不透明度は変えない。
		//! 作り直す時は、前に作った物を先に手放す。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 作った重ね方を手放す。
		//----------------------------------------------------------------------------
		void AdditiveBlend::Reset() noexcept
		{
			m_state.Reset();
		}

		//----------------------------------------------------------------------------
		//! ここから後に足す絵を加算で重ねる。
		//! @detail 描画の一覧へ、重ね方を切り替える呼び出しを足す。重ね方を作れていなければ何もしない。
		//----------------------------------------------------------------------------
		void AdditiveBlend::Begin(ImDrawList& drawList) const
		{
			if (m_state) {
				drawList.AddCallback(SetAdditiveBlendState, m_state.Get());
			}
		}

		//----------------------------------------------------------------------------
		//! ふだんの重ね方へ戻す。
		//! @detail ImGuiの描画の状態を初めに戻す指示（ImDrawCallback_ResetRenderState）を足す。
		//----------------------------------------------------------------------------
		void AdditiveBlend::End(ImDrawList& drawList)
		{
			drawList.AddCallback(ImDrawCallback_ResetRenderState, nullptr);
		}
	} // namespace UI
} // namespace Game
