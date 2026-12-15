//! @file ShadowMapRenderer.cpp
//! @brief ShadowMapRendererの実装

#include "ShadowMapRenderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include "../GraphicsSettings/GraphicsSettings.h"
#include "../Renderer.h"
#include "../ShaderSlots.h"
#include "../../Utility/Debug/Debug.h"

using Microsoft::WRL::ComPtr;

namespace Engine {
	namespace {
		//! 影の値。HLSLのShadowBufferと同じ並び。
		struct ShadowConstants {
			Matrix4x4 LightViewProjection;	//!< ワールドの位置を、光から見た画面の位置へ直す行列
			float Enable;					//!< 1なら影を付ける。0ならシャドウマップを読まない
			float Strength;					//!< 影の濃さ（0〜1）
			float TexelSize;				//!< シャドウマップ1画素の幅（UVで）
			float DepthBias;				//!< 自分の面を自分の影にしないための、距離の余裕（深度の値で）
			float NormalOffset;				//!< 比べる位置を、面の外向きへずらす距離（ワールド単位）
			float FilterTaps;				//!< 影の縁をならすために比べる数（1・4・9。描画設定）
			float FilterFadeDistance;		//!< カメラからこれより遠い画素は1か所だけ比べる（0なら減らさない。描画設定）
			float LocalTexelSize;			//!< 明かりごとの影の地図1画素の幅（UVで）
			float LocalFilterTaps;			//!< 明かりごとの影で、縁をならすために比べる数（1・4。描画設定）
			Vector3 CameraPosition;			//!< カメラの位置（遠い画素のならしを減らすために、距離を測る）
		};
		//! 自分の面を自分の影にしないための、距離の余裕（ワールド単位）。
		//! @detail 余裕は、ワールド単位で決めて、光の描画距離で割って深度の値へ直す。
		constexpr float ShadowDepthBiasUnits = 1.5f;
		//! 比べる位置を、面の外向きへずらす距離（ワールド単位）。
		constexpr float ShadowNormalOffsetUnits = 1.5f;
		//! 光の位置を、影を落とす範囲の球からさらに離す距離。
		//! @detail 範囲の外の高い物の影も入るように。
		constexpr float ShadowLightMargin = 200.0f;
		//! 明かりごとの影の地図の層の数（ShadowMapRenderer::MaxLocalShadows を短く書くため）。
		constexpr uint32_t MaxLocalShadows = ShadowMapRenderer::MaxLocalShadows;

		//! 影の値の定数バッファ。光から見た行列と、影の設定。ピクセルシェーダーだけが読む。
		ComPtr<ID3D11Buffer> s_shadowBuffer;
		//! 平行光源の使う地図（光から見た距離だけを書いた画像）。
		//! @detail 書く時は深度の描画先、読む時はテクスチャ（t1）として使う。
		ComPtr<ID3D11Texture2D> s_shadowTexture;
		//! 平行光源の使う地図の、書く側のView。
		ComPtr<ID3D11DepthStencilView> s_shadowDepthView;
		//! 平行光源の使う地図の、読む側のView（t1）。
		ComPtr<ID3D11ShaderResourceView> s_shadowResourceView;
		//! 平行光源の焼いた地図（動かない物だけ）。
		ComPtr<ID3D11Texture2D> s_shadowStaticTexture;
		//! 平行光源の焼いた地図の、書く側のView。
		ComPtr<ID3D11DepthStencilView> s_shadowStaticDepthView;
		//! 平行光源の焼いた地図の、読む側のView。
		ComPtr<ID3D11ShaderResourceView> s_shadowStaticResourceView;
		//! 焼いた地図を使う地図へ戻す道具：画面全体の三角形の頂点シェーダー。
		ComPtr<ID3D11VertexShader> s_restoreVertexShader;
		//! 焼いた地図を使う地図へ戻す道具：深度をそのまま書くピクセルシェーダー（平行光源の地図用）。
		ComPtr<ID3D11PixelShader> s_restorePixelShader;
		//! 焼いた地図を使う地図へ戻す道具：深度をそのまま書くピクセルシェーダー（明かりごとの地図の1層用）。
		ComPtr<ID3D11PixelShader> s_restoreArrayPixelShader;
		//! 焼いた地図を使う地図へ戻す道具：深度を比べずに、そのまま書く設定。
		ComPtr<ID3D11DepthStencilState> s_depthStateAlwaysWrite;
		//! 焼いた地図を使う地図へ戻す道具：四角い範囲の外へは書かない（範囲を切る）設定。
		ComPtr<ID3D11RasterizerState> s_rasterizerStateScissor;
		//! シャドウマップを「この距離より手前か」で読む、比較用のサンプラー（s1）。
		ComPtr<ID3D11SamplerState> s_shadowSampler;
		uint32_t s_shadowMapSize = 0;			//!< 平行光源の影の地図の一辺（画素）
		uint32_t s_localShadowMapSize = 0;		//!< 明かりごとの影の地図の一辺（画素）
		Matrix4x4 s_shadowView = Matrix4x4::Identity;		//!< 平行光源の影の、今のフレームのビュー行列
		Matrix4x4 s_shadowProjection = Matrix4x4::Identity;	//!< 平行光源の影の、今のフレームの射影行列
		float s_shadowDepthRange = 1.0f;		//!< 平行光源の影の、光の描画距離
		float s_shadowTexelsPerUnit = 1.0f;		//!< 平行光源の影の地図の、ワールドの長さ1あたりの画素の数
		bool s_isShadowPrepared = false;		//!< 今のフレームの見え方を決めたか（PrepareShadowPass）
		bool s_isShadowBaked = false;			//!< 焼いた地図を焼いたか（地図を作り直すと false）
		bool s_isStaticShadowPass = false;		//!< 今描いているのが、焼いた地図か
		Matrix4x4 s_bakedShadowViewProjection = Matrix4x4::Identity;	//!< 焼いた時の、光から見た行列
		uint32_t s_bakedShadowSceneVersion = 0;	//!< 焼いた時の、動かない物の配置の版
		//! 前のフレームで動く物を描いた範囲（地図の画素）。次のフレームで、焼いた地図から戻す。
		std::vector<D3D11_RECT> s_shadowMovingRects;
		//! 平行光源の影の地図を、シェーダーへ付けているか（UploadShadowConstantsで決まる）。
		bool s_isShadowMapBound = false;
		bool s_isShadowEnabled = true;			//!< 影を付けるか
		float s_shadowStrength = 1.0f;			//!< 影の濃さ（0〜1）

		//! 明かりごとの使う地図（明かり1つにつき1層の配列テクスチャ）。
		ComPtr<ID3D11Texture2D> s_localShadowTexture;
		//! 明かりごとの使う地図の、層ごとの書く側のView。
		std::array<ComPtr<ID3D11DepthStencilView>, MaxLocalShadows> s_localShadowDepthViews;
		//! 明かりごとの焼いた地図（動かない物だけ）。
		ComPtr<ID3D11Texture2D> s_localShadowStaticTexture;
		//! 明かりごとの焼いた地図の、層ごとの書く側のView。
		std::array<ComPtr<ID3D11DepthStencilView>, MaxLocalShadows> s_localShadowStaticDepthViews;
		//! 焼いた地図を、層ごとに読む側のView（使う地図へ戻す時に読む）。
		std::array<ComPtr<ID3D11ShaderResourceView>, MaxLocalShadows> s_localShadowStaticSliceViews;
		//! 明かりごとの使う地図の、全体を読む側のView（t2）。
		ComPtr<ID3D11ShaderResourceView> s_localShadowResourceView;
		//! 焼いた地図の全体を読む側のView（反射のプローブを撮る間だけ、t2へ付ける）。
		ComPtr<ID3D11ShaderResourceView> s_localShadowStaticResourceView;
		std::array<bool, MaxLocalShadows> s_localShadowSlotUsed{};	//!< 層ごとの、借りられているか
		int s_localShadowPassSlot = -1;				//!< 描いている途中の層の番号（描いていなければ-1）
		bool s_isLocalShadowPassStatic = false;		//!< 描いている途中の種類が、焼いた地図か

		//----------------------------------------------------------------------------
		//! Rendererのデバイスを返す（短く書くため）。
		//! @return Rendererのデバイス
		//----------------------------------------------------------------------------
		ID3D11Device* Device() noexcept { return Renderer::GetDevice(); }
		//----------------------------------------------------------------------------
		//! Rendererのデバイスコンテキストを返す（短く書くため）。
		//! @return Rendererのデバイスコンテキスト
		//----------------------------------------------------------------------------
		ID3D11DeviceContext* Context() noexcept { return Renderer::GetDeviceContext(); }

		//----------------------------------------------------------------------------
		//! 影のシェーダー用の値を送り、シャドウマップとサンプラーをピクセルシェーダーへ設定する。
		//! @detail 影なしの時は、平行光源の影の地図（t1）を外す。
		//! @param [in] enabled             平行光源の影を付けるか
		//! @param [in] lightViewProjection ワールドの位置を、光から見た画面の位置へ直す行列
		//! @param [in] depthRange          光の描画距離（距離の余裕を深度の値へ直すのに使う）
		//----------------------------------------------------------------------------
		void UploadShadowConstants(bool enabled, const Matrix4x4& lightViewProjection, float depthRange)
		{
			if (!s_shadowBuffer) {
				return;
			}
			const GraphicsSettingsData& graphics = GraphicsSettings::Instance().Get();
			ShadowConstants constants{};
			// ほかの行列と同じく、HLSL側の行列配置に合わせて転置して送る。
			constants.LightViewProjection = lightViewProjection.Transpose();
			constants.Enable = enabled ? 1.0f : 0.0f;
			constants.Strength = s_shadowStrength;
			constants.TexelSize = 1.0f / static_cast<float>((std::max)(s_shadowMapSize, 1u));
			constants.DepthBias = ShadowDepthBiasUnits / (std::max)(depthRange, 1.0f);
			constants.NormalOffset = ShadowNormalOffsetUnits;
			// 描画設定の値。明かりごとの影も、同じ定数バッファから読む。
			constants.FilterTaps = static_cast<float>(graphics.ShadowFilterTaps);
			constants.FilterFadeDistance = graphics.ShadowFilterFadeDistance;
			constants.LocalTexelSize = 1.0f / static_cast<float>((std::max)(s_localShadowMapSize, 1u));
			constants.LocalFilterTaps = static_cast<float>(graphics.LocalShadowFilterTaps);
			// カメラの位置は、直前に描いた時の物
			// （この後のカメラの描画で1フレーム分だけ新しくなる。ならしを減らす境目にしか使わない）。
			constants.CameraPosition = Renderer::GetCurrentViewMatrix().Invert().Translation();
			Context()->UpdateSubresource(s_shadowBuffer.Get(), 0, nullptr, &constants, 0, 0);
			Context()->PSSetConstantBuffers(ShaderSlot::Shadow, 1, s_shadowBuffer.GetAddressOf());
			// 影なしの時は、シャドウマップを外しておく（シェーダーも読まない）。
			ID3D11ShaderResourceView* shadowMap = enabled ? s_shadowResourceView.Get() : nullptr;
			s_isShadowMapBound = enabled;
			Context()->PSSetShaderResources(1, 1, &shadowMap);
			Context()->PSSetSamplers(1, 1, s_shadowSampler.GetAddressOf());
		}

		//----------------------------------------------------------------------------
		//! 平行光源の影の地図（使う地図と焼いた地図）を作る。
		//! @detail 描画設定の大きさで作り、設定が変わった時は作り直す。前の地図は先に手放し、焼いた地図はまだ焼いていない扱いにする。
		//! 作れなかった時は、エラーを記録する（平行光源の影は付かない）。
		//! @param [in] size 地図の一辺（画素）
		//! @retval true  作れた
		//! @retval false 作れなかった
		//----------------------------------------------------------------------------
		bool CreateShadowMaps(uint32_t size)
		{
			s_shadowResourceView.Reset();
			s_shadowDepthView.Reset();
			s_shadowTexture.Reset();
			s_shadowStaticResourceView.Reset();
			s_shadowStaticDepthView.Reset();
			s_shadowStaticTexture.Reset();
			s_shadowMovingRects.clear();
			s_isShadowBaked = false;
			s_shadowMapSize = size;

			// 同じ画像を「深度の描画先（D32）」と「読むテクスチャ（R32）」の両方に使うので、
			// 型を決めない形式で作り、Viewで型を決める。
			D3D11_TEXTURE2D_DESC shadowDesc{};
			shadowDesc.Width = size;
			shadowDesc.Height = size;
			shadowDesc.MipLevels = 1;
			shadowDesc.ArraySize = 1;
			shadowDesc.Format = DXGI_FORMAT_R32_TYPELESS;
			shadowDesc.SampleDesc.Count = 1;
			shadowDesc.Usage = D3D11_USAGE_DEFAULT;
			shadowDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
			D3D11_DEPTH_STENCIL_VIEW_DESC depthDesc{};
			depthDesc.Format = DXGI_FORMAT_D32_FLOAT;
			depthDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
			D3D11_SHADER_RESOURCE_VIEW_DESC resourceDesc{};
			resourceDesc.Format = DXGI_FORMAT_R32_FLOAT;
			resourceDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
			resourceDesc.Texture2D.MipLevels = 1;
			// 使う地図（シェーダーが読む）と、焼いた地図（動かない物だけ）。
			ID3D11Device* device = Device();
			const bool isCreated =
				SUCCEEDED(device->CreateTexture2D(&shadowDesc, nullptr, s_shadowTexture.GetAddressOf())) &&
				SUCCEEDED(device->CreateDepthStencilView(s_shadowTexture.Get(), &depthDesc, s_shadowDepthView.GetAddressOf())) &&
				SUCCEEDED(device->CreateShaderResourceView(s_shadowTexture.Get(), &resourceDesc, s_shadowResourceView.GetAddressOf())) &&
				SUCCEEDED(device->CreateTexture2D(&shadowDesc, nullptr, s_shadowStaticTexture.GetAddressOf())) &&
				SUCCEEDED(device->CreateDepthStencilView(s_shadowStaticTexture.Get(), &depthDesc, s_shadowStaticDepthView.GetAddressOf())) &&
				SUCCEEDED(device->CreateShaderResourceView(s_shadowStaticTexture.Get(), &resourceDesc, s_shadowStaticResourceView.GetAddressOf()));
			if (!isCreated) {
				LogError("影の地図（シャドウマップ）を作れませんでした。平行光源の影は付きません。");
			}
			return isCreated;
		}

		//----------------------------------------------------------------------------
		//! 明かりごとの影の地図（使う地図と焼いた地図）を作る。
		//! @detail 前の地図は先に手放す。作った地図は、どこも「一番遠い」（影なし）にしておく。
		//! 作れなかった時は、エラーを記録する（照明の影は付かない）。どちらの時も、明かりに影を全部描き直させる。
		//! @param [in] size 地図の一辺（画素）
		//! @retval true  作れた
		//! @retval false 作れなかった
		//----------------------------------------------------------------------------
		bool CreateLocalShadowMaps(uint32_t size)
		{
			s_localShadowResourceView.Reset();
			s_localShadowStaticResourceView.Reset();
			for (uint32_t slot = 0; slot < MaxLocalShadows; ++slot) {
				s_localShadowDepthViews[slot].Reset();
				s_localShadowStaticDepthViews[slot].Reset();
				s_localShadowStaticSliceViews[slot].Reset();
			}
			s_localShadowTexture.Reset();
			s_localShadowStaticTexture.Reset();
			s_localShadowMapSize = size;

			// 明かり1つにつき1層の配列テクスチャ。書く側のViewは層ごとに、読む側のViewは全体で1つ作る。
			D3D11_TEXTURE2D_DESC localShadowDesc{};
			localShadowDesc.Width = size;
			localShadowDesc.Height = size;
			localShadowDesc.MipLevels = 1;
			localShadowDesc.ArraySize = MaxLocalShadows;
			localShadowDesc.Format = DXGI_FORMAT_R32_TYPELESS;
			localShadowDesc.SampleDesc.Count = 1;
			localShadowDesc.Usage = D3D11_USAGE_DEFAULT;
			localShadowDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
			// 使う地図と、焼いた地図（動かない物だけ）。同じ形で2組作る。
			ID3D11Device* device = Device();
			bool isCreated =
				SUCCEEDED(device->CreateTexture2D(&localShadowDesc, nullptr, s_localShadowTexture.GetAddressOf())) &&
				SUCCEEDED(device->CreateTexture2D(&localShadowDesc, nullptr, s_localShadowStaticTexture.GetAddressOf()));
			for (uint32_t slot = 0; isCreated && slot < MaxLocalShadows; ++slot) {
				D3D11_DEPTH_STENCIL_VIEW_DESC sliceDesc{};
				sliceDesc.Format = DXGI_FORMAT_D32_FLOAT;
				sliceDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
				sliceDesc.Texture2DArray.FirstArraySlice = slot;
				sliceDesc.Texture2DArray.ArraySize = 1;
				// 焼いた地図は、戻す時に1層だけを読むので、層ごとの読む側のViewも作る。
				D3D11_SHADER_RESOURCE_VIEW_DESC sliceResourceDesc{};
				sliceResourceDesc.Format = DXGI_FORMAT_R32_FLOAT;
				sliceResourceDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
				sliceResourceDesc.Texture2DArray.MipLevels = 1;
				sliceResourceDesc.Texture2DArray.FirstArraySlice = slot;
				sliceResourceDesc.Texture2DArray.ArraySize = 1;
				isCreated =
					SUCCEEDED(device->CreateDepthStencilView(s_localShadowTexture.Get(), &sliceDesc, s_localShadowDepthViews[slot].GetAddressOf())) &&
					SUCCEEDED(device->CreateDepthStencilView(s_localShadowStaticTexture.Get(), &sliceDesc, s_localShadowStaticDepthViews[slot].GetAddressOf())) &&
					SUCCEEDED(device->CreateShaderResourceView(s_localShadowStaticTexture.Get(), &sliceResourceDesc, s_localShadowStaticSliceViews[slot].GetAddressOf()));
				// 描かれるまでは、どこも「一番遠い」（影なし）にしておく。
				if (isCreated) {
					Context()->ClearDepthStencilView(s_localShadowDepthViews[slot].Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
					Context()->ClearDepthStencilView(s_localShadowStaticDepthViews[slot].Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
				}
			}
			if (isCreated) {
				D3D11_SHADER_RESOURCE_VIEW_DESC arrayDesc{};
				arrayDesc.Format = DXGI_FORMAT_R32_FLOAT;
				arrayDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
				arrayDesc.Texture2DArray.MipLevels = 1;
				arrayDesc.Texture2DArray.ArraySize = MaxLocalShadows;
				isCreated = SUCCEEDED(device->CreateShaderResourceView(
					s_localShadowTexture.Get(), &arrayDesc, s_localShadowResourceView.GetAddressOf())) &&
					SUCCEEDED(device->CreateShaderResourceView(
						s_localShadowStaticTexture.Get(), &arrayDesc, s_localShadowStaticResourceView.GetAddressOf()));
			}
			if (!isCreated) {
				LogError("明かりごとの影の地図を作れませんでした。照明の影は付きません。");
			}
			// 作り直した地図は空なので、明かりが焼いておいた影を全部描き直させる。
			Renderer::InvalidateLocalShadows();
			return isCreated;
		}

		//----------------------------------------------------------------------------
		//! 焼いた地図を使う地図へ戻す道具（シェーダー・深度の設定・範囲を切る設定）を作る。
		//! @detail 作れなかった時は、エラーを記録する（平行光源の影は付かない）。
		//! @retval true  作れた
		//! @retval false 作れなかった
		//----------------------------------------------------------------------------
		bool CreateShadowRestoreResources()
		{
			// 焼いた地図の深度を、そのまま使う地図へ書く。
			// 画面全体を覆う三角形を1枚描き、範囲はシザー（切り抜き）で絞る。
			static const char source[] =
				"Texture2D StaticMap : register(t0);\n"
				"float4 VS(uint id : SV_VertexID) : SV_Position {\n"
				"    float2 uv = float2((id << 1) & 2, id & 2);\n"
				"    return float4(uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);\n"
				"}\n"
				"float PS(float4 position : SV_Position) : SV_Depth {\n"
				"    return StaticMap.Load(int3(position.xy, 0)).r;\n"
				"}\n"
				"Texture2DArray StaticSlice : register(t0);\n"
				"float PSArray(float4 position : SV_Position) : SV_Depth {\n"
				"    return StaticSlice.Load(int4(position.xy, 0, 0)).r;\n"
				"}\n";
			ID3D11Device* device = Device();
			ComPtr<ID3DBlob> vertexBlob;
			ComPtr<ID3DBlob> pixelBlob;
			ComPtr<ID3DBlob> errorBlob;
			bool isCreated =
				SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "ShadowRestore", nullptr, nullptr, "VS", "vs_5_0", 0, 0,
					vertexBlob.GetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) &&
				SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "ShadowRestore", nullptr, nullptr, "PS", "ps_5_0", 0, 0,
					pixelBlob.GetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) &&
				SUCCEEDED(device->CreateVertexShader(vertexBlob->GetBufferPointer(), vertexBlob->GetBufferSize(), nullptr,
					s_restoreVertexShader.GetAddressOf())) &&
				SUCCEEDED(device->CreatePixelShader(pixelBlob->GetBufferPointer(), pixelBlob->GetBufferSize(), nullptr,
					s_restorePixelShader.GetAddressOf())) &&
				SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "ShadowRestore", nullptr, nullptr, "PSArray", "ps_5_0", 0, 0,
					pixelBlob.ReleaseAndGetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) &&
				SUCCEEDED(device->CreatePixelShader(pixelBlob->GetBufferPointer(), pixelBlob->GetBufferSize(), nullptr,
					s_restoreArrayPixelShader.GetAddressOf()));
			// 深度を比べずに、そのまま書く設定。
			D3D11_DEPTH_STENCIL_DESC depthDesc{};
			depthDesc.DepthEnable = TRUE;
			depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
			depthDesc.DepthFunc = D3D11_COMPARISON_ALWAYS;
			isCreated = isCreated && SUCCEEDED(device->CreateDepthStencilState(&depthDesc, s_depthStateAlwaysWrite.GetAddressOf()));
			// 四角い範囲の外へは書かない設定（裏表は問わない）。
			D3D11_RASTERIZER_DESC rasterizerDesc{};
			rasterizerDesc.FillMode = D3D11_FILL_SOLID;
			rasterizerDesc.CullMode = D3D11_CULL_NONE;
			rasterizerDesc.DepthClipEnable = TRUE;
			rasterizerDesc.ScissorEnable = TRUE;
			isCreated = isCreated && SUCCEEDED(device->CreateRasterizerState(&rasterizerDesc, s_rasterizerStateScissor.GetAddressOf()));
			if (!isCreated) {
				LogError("影の地図を戻すための道具を作れませんでした。平行光源の影は付きません。");
			}
			return isCreated;
		}

		//----------------------------------------------------------------------------
		//! 焼いた地図の深度を、四角い範囲ごとに、使う地図へそのまま書く。
		//! @detail 使う地図を描画先にして、ビューポートを地図の大きさにしてから呼ぶ。
		//! @param [in] rects 戻す範囲（地図の画素）。空なら何もしない
		//----------------------------------------------------------------------------
		void RestoreShadowRects(const std::vector<D3D11_RECT>& rects)
		{
			if (rects.empty()) {
				return;
			}
			ID3D11DeviceContext* context = Context();
			ID3D11ShaderResourceView* staticMap = s_shadowStaticResourceView.Get();
			context->IASetInputLayout(nullptr);
			context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			context->VSSetShader(s_restoreVertexShader.Get(), nullptr, 0);
			context->PSSetShader(s_restorePixelShader.Get(), nullptr, 0);
			context->PSSetShaderResources(0, 1, &staticMap);
			context->OMSetDepthStencilState(s_depthStateAlwaysWrite.Get(), 0);
			context->RSSetState(s_rasterizerStateScissor.Get());
			for (const D3D11_RECT& rect : rects) {
				context->RSSetScissorRects(1, &rect);
				context->Draw(3, 0);
			}
			// 設定を元へ戻す（シェーダーと頂点の並びは、この後の各物体のDrawが付け直す。覚えも捨てる）。
			ID3D11ShaderResourceView* none = nullptr;
			context->PSSetShaderResources(0, 1, &none);
			Renderer::InvalidateStateCache();
			Renderer::ResetRasterizerAndDepthState();
		}

		//----------------------------------------------------------------------------
		//! 焼いた地図の層を、使う地図の同じ層へ戻す。
		//! @detail 深度の画像を複製（Copy）すると重いので、
		//! 焼いた地図を読んで深度をそのまま書く三角形を1枚描く（平行光源の影を戻すのと同じ道具）。
		//! 使う地図の層を描画先にして、ビューポートを地図の大きさにしてから呼ぶ。
		//! @param [in] slot 戻す層の番号
		//----------------------------------------------------------------------------
		void DrawLocalShadowFromStatic(int slot)
		{
			// 焼いた地図の1層を読んで、その深度を、今の描画先（使う地図の同じ層）の全体へそのまま書く。
			ID3D11DeviceContext* context = Context();
			ID3D11ShaderResourceView* staticSlice = s_localShadowStaticSliceViews[static_cast<uint32_t>(slot)].Get();
			const D3D11_RECT full{ 0, 0, static_cast<LONG>(s_localShadowMapSize), static_cast<LONG>(s_localShadowMapSize) };
			context->IASetInputLayout(nullptr);
			context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			context->VSSetShader(s_restoreVertexShader.Get(), nullptr, 0);
			context->PSSetShader(s_restoreArrayPixelShader.Get(), nullptr, 0);
			context->PSSetShaderResources(0, 1, &staticSlice);
			context->OMSetDepthStencilState(s_depthStateAlwaysWrite.Get(), 0);
			context->RSSetState(s_rasterizerStateScissor.Get());
			context->RSSetScissorRects(1, &full);
			context->Draw(3, 0);
			// 設定を元へ戻す（シェーダーと頂点の並びは、この後の各物体のDrawが付け直す。覚えも捨てる）。
			ID3D11ShaderResourceView* none = nullptr;
			context->PSSetShaderResources(0, 1, &none);
			Renderer::InvalidateStateCache();
			Renderer::ResetRasterizerAndDepthState();
		}
	}

	//----------------------------------------------------------------------------
	//! 地図・影の値・比べるサンプラー（s1）・焼いた地図を戻す道具を作る。
	//! @detail 作れなかった物は、名前か理由をログへ出す。全部作れた時だけ、影なしの値を送っておく
	//! （最初のシャドウパスが終わるまで、影は「無し」）。
	//----------------------------------------------------------------------------
	bool ShadowMapRenderer::Init()
	{
		ID3D11Device* device = Device();
		if (!device || !Context()) {
			return false;
		}
		bool succeeded = true;
		const auto check = [&succeeded](HRESULT result, const char* name) {
			if (FAILED(result)) {
				LogError(std::string("Rendererの初期化で作れませんでした: ") + name);
				succeeded = false;
			}
		};
		// 影の値。
		D3D11_BUFFER_DESC bufferDesc{};
		bufferDesc.ByteWidth = sizeof(ShadowConstants);
		bufferDesc.Usage = D3D11_USAGE_DEFAULT;
		bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		bufferDesc.StructureByteStride = sizeof(float);
		check(device->CreateBuffer(&bufferDesc, nullptr, s_shadowBuffer.GetAddressOf()), "定数バッファ（Shadow）");
		const GraphicsSettingsData& graphics = GraphicsSettings::Instance().Get();
		if (!CreateShadowMaps(graphics.ShadowMapSize) || !CreateShadowRestoreResources()) {
			succeeded = false;
		}
		// 比較用のサンプラー：「比べる距離 <= マップの距離」なら1（光が当たる）を、周りの4画素でならして返す。
		// マップの外は一番遠い距離（1）として読ませ、影にしない。
		D3D11_SAMPLER_DESC shadowSamplerDesc{};
		shadowSamplerDesc.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
		shadowSamplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_BORDER;
		shadowSamplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_BORDER;
		shadowSamplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
		shadowSamplerDesc.BorderColor[0] = 1.0f;
		shadowSamplerDesc.BorderColor[1] = 1.0f;
		shadowSamplerDesc.BorderColor[2] = 1.0f;
		shadowSamplerDesc.BorderColor[3] = 1.0f;
		shadowSamplerDesc.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
		shadowSamplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
		check(device->CreateSamplerState(&shadowSamplerDesc, s_shadowSampler.GetAddressOf()), "SamplerState（影）");
		// 場所ごとの明かりの影。
		if (!CreateLocalShadowMaps(graphics.LocalShadowMapSize)) {
			succeeded = false;
		}
		s_localShadowSlotUsed.fill(false);
		if (!succeeded) {
			return false;
		}
		// 影は、最初のシャドウパスが終わるまで「無し」にしておく。
		UploadShadowConstants(false, Matrix4x4::Identity, 1.0f);
		return true;
	}

	//----------------------------------------------------------------------------
	//! 作った物を全部手放す。
	//----------------------------------------------------------------------------
	void ShadowMapRenderer::Dispose() noexcept
	{
		s_localShadowResourceView.Reset();
		s_localShadowStaticResourceView.Reset();
		for (ComPtr<ID3D11DepthStencilView>& view : s_localShadowDepthViews) {
			view.Reset();
		}
		for (ComPtr<ID3D11DepthStencilView>& view : s_localShadowStaticDepthViews) {
			view.Reset();
		}
		for (ComPtr<ID3D11ShaderResourceView>& view : s_localShadowStaticSliceViews) {
			view.Reset();
		}
		s_restoreArrayPixelShader.Reset();
		s_localShadowTexture.Reset();
		s_localShadowStaticTexture.Reset();
		s_localShadowPassSlot = -1;
		s_shadowSampler.Reset();
		s_shadowResourceView.Reset();
		s_shadowDepthView.Reset();
		s_shadowTexture.Reset();
		s_shadowStaticResourceView.Reset();
		s_shadowStaticDepthView.Reset();
		s_shadowStaticTexture.Reset();
		s_restoreVertexShader.Reset();
		s_restorePixelShader.Reset();
		s_depthStateAlwaysWrite.Reset();
		s_rasterizerStateScissor.Reset();
		s_shadowMovingRects.clear();
		s_isShadowBaked = false;
		s_isShadowPrepared = false;
		s_shadowBuffer.Reset();
	}

	//----------------------------------------------------------------------------
	//! 描画設定の地図の大きさが変わっていれば、地図を作り直す。
	//! @detail Renderer::ApplyGraphicsSettings から呼ぶ。平行光源の地図と明かりごとの地図を、別々に見る。
	//----------------------------------------------------------------------------
	void ShadowMapRenderer::ApplyGraphicsSettings(const GraphicsSettingsData& data)
	{
		// 作り直しが要るのは、地図の大きさが変わった時だけ。ほかの値は、毎フレームの定数として読まれる。
		if (data.ShadowMapSize != s_shadowMapSize) {
			// 読む側へ付けたままでは作り直せないので、外しておく。
			UploadShadowConstants(false, Matrix4x4::Identity, 1.0f);
			CreateShadowMaps(data.ShadowMapSize);
		}
		if (data.LocalShadowMapSize != s_localShadowMapSize) {
			ID3D11ShaderResourceView* none = nullptr;
			Context()->PSSetShaderResources(2, 1, &none);
			CreateLocalShadowMaps(data.LocalShadowMapSize);
		}
	}

	//----------------------------------------------------------------------------
	//! 影の有無と濃さを決める。
	//! @detail 影の有無は次の PrepareShadowPass から、濃さは次に影の値を送る時から効く。
	//----------------------------------------------------------------------------
	void ShadowMapRenderer::SetShadowSettings(bool enabled, float strength) noexcept
	{
		s_isShadowEnabled = enabled;
		s_shadowStrength = (std::min)((std::max)(strength, 0.0f), 1.0f);
	}

	//----------------------------------------------------------------------------
	//! 影を付けるかを返す。
	//----------------------------------------------------------------------------
	bool ShadowMapRenderer::IsShadowEnabled() noexcept
	{
		return s_isShadowEnabled;
	}

	//----------------------------------------------------------------------------
	//! 影の濃さを返す。
	//----------------------------------------------------------------------------
	float ShadowMapRenderer::GetShadowStrength() noexcept
	{
		return s_shadowStrength;
	}

	// -----------------------------------------------------------------------------
	// 平行光源の影
	// -----------------------------------------------------------------------------
	//----------------------------------------------------------------------------
	//! 平行光源の影の地図の一辺を返す。
	//----------------------------------------------------------------------------
	uint32_t ShadowMapRenderer::GetShadowMapSize() noexcept
	{
		return s_shadowMapSize;
	}

	//----------------------------------------------------------------------------
	//! 影を落とす範囲（中心と半径の球）と今の光の向きから、地図の見え方（平行投影）を決める。
	//! @detail 見え方を決めた時だけ、このフレームの BeginStaticShadowPass・BeginMovingShadowPass・FinishShadowPass が動く。
	//----------------------------------------------------------------------------
	bool ShadowMapRenderer::PrepareShadowPass(const Vector3& center, float radius)
	{
		s_isShadowPrepared = false;
		const LIGHT light = Renderer::GetLight();
		Vector3 direction(light.Direction.x, light.Direction.y, light.Direction.z);
		// 書く間は、同じ画像をテクスチャとして読ませない（影なしの値を送って外す）。
		// 影を付けられない時も、このまま影なしになる。
		UploadShadowConstants(false, Matrix4x4::Identity, 1.0f);
		if (!s_isShadowEnabled || light.Enable == FALSE || !s_shadowDepthView || !s_shadowResourceView ||
			!s_shadowStaticDepthView || !s_shadowStaticResourceView || !s_restorePixelShader ||
			!(radius > 0.0f) || direction.LengthSquared() <= 1.0e-8f) {
			return false;
		}
		direction.Normalize();

		// 光の向きの手前側へ、範囲の球の外まで下がった所から、球の中心を見る。平行光源なので、遠近の無い平行投影にする。
		const float distance = radius + ShadowLightMargin;
		const Vector3 eye = center - direction * distance;
		// 真上・真下に近い光では、上向きの基準をZへ替える（視線と平行だと行列を作れない）。
		const Vector3 up = std::abs(direction.y) > 0.99f ? Vector3::UnitZ : Vector3::UnitY;
		s_shadowDepthRange = distance + radius;
		s_shadowView = DirectX::XMMatrixLookAtLH(eye, center, up);
		s_shadowProjection = DirectX::XMMatrixOrthographicLH(radius * 2.0f, radius * 2.0f, 1.0f, s_shadowDepthRange);
		// 地図の幅が、ワールドの「半径 × 2」に当たる。
		s_shadowTexelsPerUnit = static_cast<float>(s_shadowMapSize) / (radius * 2.0f);
		s_isShadowPrepared = true;
		return true;
	}

	//----------------------------------------------------------------------------
	//! 焼いた地図が古いかを返す。
	//! @detail 焼いた時の、動かない物の配置の版と光から見た行列を、今の物と比べる。
	//----------------------------------------------------------------------------
	bool ShadowMapRenderer::NeedsStaticShadowBake() noexcept
	{
		return !s_isShadowBaked || s_bakedShadowSceneVersion != Renderer::GetStaticSceneVersion() ||
			s_bakedShadowViewProjection != s_shadowView * s_shadowProjection;
	}

	//----------------------------------------------------------------------------
	//! 焼いた地図を消して、動かない物を描き始める。
	//! @detail EndShadowPassで、使う地図へ全体を写す。
	//----------------------------------------------------------------------------
	bool ShadowMapRenderer::BeginStaticShadowPass()
	{
		if (!s_isShadowPrepared) {
			return false;
		}
		Context()->OMSetRenderTargets(0, nullptr, s_shadowStaticDepthView.Get());
		Renderer::SetViewportSize(s_shadowMapSize, s_shadowMapSize);
		Context()->ClearDepthStencilView(s_shadowStaticDepthView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);

		// 各物体のDrawは変えず、カメラの行列だけを光の行列へ差し替える（エディタの自由カメラと同じ仕組み）。
		// 色の描画先が無いので、ピクセルシェーダーの出す色は捨てられ、光からの距離（深度）だけが残る。
		Renderer::BeginLightView(s_shadowView, s_shadowProjection);
		s_isStaticShadowPass = true;
		Renderer::InvalidateStateCache();
		return true;
	}

	//----------------------------------------------------------------------------
	//! 前のフレームで動く物を描いた所を焼いた地図から戻し、今のフレームの動く物を描き始める。
	//! @detail 地図全体を写すと重いので、四角い範囲だけ戻す。今のフレームの範囲は、次のフレームで戻すために覚えておく。
	//! 前のフレームにも今のフレームにも範囲が無ければ、何もせずに false を返す。
	//----------------------------------------------------------------------------
	bool ShadowMapRenderer::BeginMovingShadowPass(const ShadowCaster* casters, uint32_t count)
	{
		if (!s_isShadowPrepared || !s_isShadowBaked) {
			return false;
		}
		// 今のフレームで動く物が居る範囲を、地図の画素の四角へ直す（球を光の向きへ映した円を包む四角。少し広げる）。
		constexpr LONG RectMargin = 4;
		const LONG size = static_cast<LONG>(s_shadowMapSize);
		const Matrix4x4 viewProjection = s_shadowView * s_shadowProjection;
		std::vector<D3D11_RECT> currentRects;
		currentRects.reserve(count);
		for (uint32_t index = 0; casters && index < count; ++index) {
			const Vector3 projected = Vector3::Transform(casters[index].Center, viewProjection);
			const float centerX = (projected.x * 0.5f + 0.5f) * static_cast<float>(s_shadowMapSize);
			const float centerY = (-projected.y * 0.5f + 0.5f) * static_cast<float>(s_shadowMapSize);
			const float radius = casters[index].Radius * s_shadowTexelsPerUnit;
			D3D11_RECT rect{};
			rect.left = (std::max)(static_cast<LONG>(std::floor(centerX - radius)) - RectMargin, 0L);
			rect.top = (std::max)(static_cast<LONG>(std::floor(centerY - radius)) - RectMargin, 0L);
			rect.right = (std::min)(static_cast<LONG>(std::ceil(centerX + radius)) + RectMargin, size);
			rect.bottom = (std::min)(static_cast<LONG>(std::ceil(centerY + radius)) + RectMargin, size);
			if (rect.left < rect.right && rect.top < rect.bottom) {
				currentRects.push_back(rect);
			}
		}
		if (s_shadowMovingRects.empty() && currentRects.empty()) {
			return false;
		}

		Context()->OMSetRenderTargets(0, nullptr, s_shadowDepthView.Get());
		Renderer::SetViewportSize(s_shadowMapSize, s_shadowMapSize);
		// 前のフレームで動く物を描いた所を、焼いた地図（動かない物だけ）へ戻す。
		RestoreShadowRects(s_shadowMovingRects);
		s_shadowMovingRects = std::move(currentRects);
		if (s_shadowMovingRects.empty()) {
			Context()->OMSetRenderTargets(0, nullptr, nullptr);
			return false;
		}

		Renderer::BeginLightView(s_shadowView, s_shadowProjection);
		s_isStaticShadowPass = false;
		return true;
	}

	//----------------------------------------------------------------------------
	//! 影の地図へ描くのを終え、カメラの行列と描画先を戻す。
	//! @detail 描いていなければ何もしない。焼いた地図を描いた時は、使う地図へ全体を写し、焼いた時の様子を覚える。
	//----------------------------------------------------------------------------
	void ShadowMapRenderer::EndShadowPass()
	{
		// 「今のカメラ」を、影を描く前の物へ戻す。戻さないと、次にカメラが描かれるまでの間、光から見た行列が
		// 今のカメラとして読まれる（場所ごとの明かりを、カメラに近い順に選ぶ所など）。
		if (!Renderer::EndLightView()) {
			return;
		}
		// 深度の描画先から外す（描画先は、この後のBeginが戻す）。
		Context()->OMSetRenderTargets(0, nullptr, nullptr);
		if (s_isStaticShadowPass) {
			// 動かない物を焼いた時は、使う地図へ全体を写す（焼き直した時の1回だけ）。
			// 動く物を描いた範囲の覚えも消す。
			Context()->CopyResource(s_shadowTexture.Get(), s_shadowStaticTexture.Get());
			s_shadowMovingRects.clear();
			s_isShadowBaked = true;
			s_bakedShadowSceneVersion = Renderer::GetStaticSceneVersion();
			s_bakedShadowViewProjection = s_shadowView * s_shadowProjection;
			s_isStaticShadowPass = false;
		}
	}

	//----------------------------------------------------------------------------
	//! 影の描き込みを終えて、ふつうの描画のシェーダーが地図を読めるようにする。
	//! @detail このフレームの見え方を決めていなければ何もしない（影なしのまま）。
	//----------------------------------------------------------------------------
	void ShadowMapRenderer::FinishShadowPass()
	{
		if (!s_isShadowPrepared) {
			return;
		}
		UploadShadowConstants(true, s_shadowView * s_shadowProjection, s_shadowDepthRange);
	}

	// -----------------------------------------------------------------------------
	// 場所ごとの明かりの影
	// -----------------------------------------------------------------------------
	//----------------------------------------------------------------------------
	//! 明かりごとの影の地図の一辺を返す。
	//----------------------------------------------------------------------------
	uint32_t ShadowMapRenderer::GetLocalShadowMapSize() noexcept
	{
		return s_localShadowMapSize;
	}

	//----------------------------------------------------------------------------
	//! 影の地図の番号（層）を1つ借りる。
	//! @detail 空いていて、その層の地図（使う地図と焼いた地図）を作れている中で、一番小さい番号を借りる。
	//----------------------------------------------------------------------------
	int ShadowMapRenderer::AcquireLocalShadowSlot() noexcept
	{
		for (uint32_t slot = 0; slot < MaxLocalShadows; ++slot) {
			if (!s_localShadowSlotUsed[slot] && s_localShadowDepthViews[slot] && s_localShadowStaticDepthViews[slot]) {
				s_localShadowSlotUsed[slot] = true;
				return static_cast<int>(slot);
			}
		}
		return -1;
	}

	//----------------------------------------------------------------------------
	//! 借りた影の地図の番号（層）を返す。
	//----------------------------------------------------------------------------
	void ShadowMapRenderer::ReleaseLocalShadowSlot(int slot) noexcept
	{
		if (slot >= 0 && slot < static_cast<int>(MaxLocalShadows)) {
			s_localShadowSlotUsed[static_cast<uint32_t>(slot)] = false;
		}
	}

	//----------------------------------------------------------------------------
	//! 番号slotの使う地図を、焼いた地図（動かない物だけ）へ戻す。
	//! @detail 動く物が照らす範囲から居なくなった時に使う。焼いた地図を描いた後（EndLocalShadowPass）にも使う。
	//! 番号が範囲の外・その層の地図が無い時は何もしない。
	//----------------------------------------------------------------------------
	void ShadowMapRenderer::RestoreLocalShadow(int slot)
	{
		if (slot < 0 || slot >= static_cast<int>(MaxLocalShadows) ||
			!s_localShadowDepthViews[static_cast<uint32_t>(slot)] || !s_localShadowStaticSliceViews[static_cast<uint32_t>(slot)]) {
			return;
		}
		// 書く間は、使う地図をテクスチャとして読ませない（次のSetLocalLightsが付け直す）。
		ID3D11ShaderResourceView* none = nullptr;
		Context()->PSSetShaderResources(2, 1, &none);
		Context()->OMSetRenderTargets(0, nullptr, s_localShadowDepthViews[static_cast<uint32_t>(slot)].Get());
		Renderer::SetViewportSize(s_localShadowMapSize, s_localShadowMapSize);
		DrawLocalShadowFromStatic(slot);
		Context()->OMSetRenderTargets(0, nullptr, nullptr);
	}

	//----------------------------------------------------------------------------
	//! 番号slotの層へ、明かりから見た行列で描き始める。
	//! @detail 描き終えたら、EndLocalShadowPass を呼ぶ。
	//----------------------------------------------------------------------------
	bool ShadowMapRenderer::BeginLocalShadowPass(int slot, LocalShadowPass pass, const Matrix4x4& view, const Matrix4x4& projection)
	{
		if (slot < 0 || slot >= static_cast<int>(MaxLocalShadows) ||
			!s_localShadowDepthViews[static_cast<uint32_t>(slot)] || !s_localShadowStaticDepthViews[static_cast<uint32_t>(slot)]) {
			return false;
		}
		// 書く間は、同じ画像をテクスチャとして読ませない（次のSetLocalLightsが付け直す）。
		ID3D11ShaderResourceView* none = nullptr;
		Context()->PSSetShaderResources(2, 1, &none);
		s_localShadowPassSlot = slot;
		s_isLocalShadowPassStatic = pass == LocalShadowPass::Static;
		ID3D11DepthStencilView* depthView = nullptr;
		if (s_isLocalShadowPassStatic) {
			// 動かない物：焼いた地図を消してから描く。
			depthView = s_localShadowStaticDepthViews[static_cast<uint32_t>(slot)].Get();
			Context()->ClearDepthStencilView(depthView, D3D11_CLEAR_DEPTH, 1.0f, 0);
		}
		else {
			// 動く物：焼いた地図を使う地図へ戻し、消さずに、その上へ描き足す（近い方が残る）。
			depthView = s_localShadowDepthViews[static_cast<uint32_t>(slot)].Get();
		}
		Context()->OMSetRenderTargets(0, nullptr, depthView);
		Renderer::SetViewportSize(s_localShadowMapSize, s_localShadowMapSize);
		if (!s_isLocalShadowPassStatic) {
			DrawLocalShadowFromStatic(slot);
		}

		// 平行光源の影と同じく、各物体のDrawは変えず、カメラの行列だけを明かりの行列へ差し替える。
		Renderer::BeginLightView(view, projection);
		return true;
	}

	//----------------------------------------------------------------------------
	//! 明かりごとの影の地図へ描くのを終え、カメラの行列と描画先を戻す。
	//! @detail 描いていなければ何もしない。
	//----------------------------------------------------------------------------
	void ShadowMapRenderer::EndLocalShadowPass()
	{
		if (!Renderer::EndLightView()) {
			return;
		}
		// 深度の描画先から外す（描画先は、この後のBeginが戻す）。
		Context()->OMSetRenderTargets(0, nullptr, nullptr);
		// 動かない物を焼いた時は、使う地図も同じ中身にしておく（焼いた地図を描画先から外した後でないと読めない）。
		if (s_isLocalShadowPassStatic && s_localShadowPassSlot >= 0) {
			RestoreLocalShadow(s_localShadowPassSlot);
		}
		s_localShadowPassSlot = -1;
	}

	//----------------------------------------------------------------------------
	//! 明かりごとの影の地図（t2）と比べるサンプラー（s1）を、シェーダーへ付ける。
	//! @detail Renderer::SetLocalLights から呼ぶ。
	//----------------------------------------------------------------------------
	void ShadowMapRenderer::BindLocalShadowMaps()
	{
		// 明かりごとの影の地図（t2）。比較用のサンプラー（s1）は、平行光源の影と同じ物を使う。
		Context()->PSSetShaderResources(2, 1, s_localShadowResourceView.GetAddressOf());
		Context()->PSSetSamplers(1, 1, s_shadowSampler.GetAddressOf());
	}

	//----------------------------------------------------------------------------
	//! シェーダーに読ませる影の地図を、「焼いた地図」（動かない物だけ）にする。
	//! @detail 反射のプローブを撮る間だけtrueにする。撮るのは動かない物だけなので、使う地図を読むと、写っていない人物の影だけが
	//! 床や壁に残った景色が撮られ、撮り直すまで映り込みに残る。平行光源（t1）と明かりごと（t2）の両方を切り替える。
	//----------------------------------------------------------------------------
	void ShadowMapRenderer::SetStaticShadowMapsOnly(bool staticOnly)
	{
		// 影の値（影の値・場所ごとの明かりの行列や番号）は、焼いた地図と使う地図で同じなので、読む画像だけを替える。
		// 影を付けていない時（平行光源の影が無効）は、t1は外したままにする。
		ID3D11ShaderResourceView* directional = nullptr;
		if (s_isShadowMapBound) {
			directional = staticOnly ? s_shadowStaticResourceView.Get() : s_shadowResourceView.Get();
		}
		Context()->PSSetShaderResources(1, 1, &directional);
		ID3D11ShaderResourceView* local = staticOnly ? s_localShadowStaticResourceView.Get() : s_localShadowResourceView.Get();
		Context()->PSSetShaderResources(2, 1, &local);
	}
} // namespace Engine
