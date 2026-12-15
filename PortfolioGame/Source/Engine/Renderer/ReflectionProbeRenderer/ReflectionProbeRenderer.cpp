//! @file ReflectionProbeRenderer.cpp
//! @brief ReflectionProbeRendererの実装

#include "ReflectionProbeRenderer.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <d3dcompiler.h>

#include "../GraphicsSettings/GraphicsSettings.h"
#include "../Renderer.h"
#include "../ShaderSlots.h"
#include "../../Utility/Debug/Debug.h"

namespace Engine {
	using Microsoft::WRL::ComPtr;

	bool ReflectionProbeRenderer::s_isAvailable = false;
	uint32_t ReflectionProbeRenderer::s_size = 0;
	uint32_t ReflectionProbeRenderer::s_mipCount = 0;
	std::array<bool, ReflectionProbeRenderer::MaxProbes> ReflectionProbeRenderer::s_slotUsed{};
	uint32_t ReflectionProbeRenderer::s_appliedGraphicsVersion = 0;
	uint32_t ReflectionProbeRenderer::s_generation = 0;
	ComPtr<ID3D11Texture2D> ReflectionProbeRenderer::s_captureTexture;
	std::array<ComPtr<ID3D11RenderTargetView>, 6> ReflectionProbeRenderer::s_captureFaceViews;
	ComPtr<ID3D11ShaderResourceView> ReflectionProbeRenderer::s_captureResourceView;
	ComPtr<ID3D11DepthStencilView> ReflectionProbeRenderer::s_captureDepthView;
	ComPtr<ID3D11Texture2D> ReflectionProbeRenderer::s_probeTexture;
	ComPtr<ID3D11ShaderResourceView> ReflectionProbeRenderer::s_probeResourceView;
	ComPtr<ID3D11VertexShader> ReflectionProbeRenderer::s_prefilterVertexShader;
	ComPtr<ID3D11PixelShader> ReflectionProbeRenderer::s_prefilterPixelShader;
	ComPtr<ID3D11Buffer> ReflectionProbeRenderer::s_prefilterBuffer;
	ComPtr<ID3D11Buffer> ReflectionProbeRenderer::s_probeBuffer;
	ComPtr<ID3D11SamplerState> ReflectionProbeRenderer::s_sampler;
	Matrix4x4 ReflectionProbeRenderer::s_savedView = Matrix4x4::Identity;
	Matrix4x4 ReflectionProbeRenderer::s_savedProjection = Matrix4x4::Identity;
	bool ReflectionProbeRenderer::s_isCapturing = false;

	namespace {
		//! プローブの配列を付けるスロット（t6）。
		//! @detail シェーダーのスロットは、モデル用のシェーダー（ModelLighting.hlsli）と合わせる。
		constexpr UINT ProbeTextureSlot = 6;
		//! プローブの値を付けるスロット（定数バッファの番号は ShaderSlots.hlsli の表）。
		constexpr UINT ProbeBufferSlot = ShaderSlot::Probe;
		//! プローブを読むサンプラーを付けるスロット（s2。なめらか・端で折り返さない）。
		constexpr UINT ProbeSamplerSlot = 2;
		//! 粗さごとに入れる段の数（128 なら 128・64・32・16・8）。
		//! @detail 一番下の段（粗さ 1）は、拡散の環境光にも使う。
		constexpr uint32_t ProbeMipCount = 5;
		//! 撮る時の近い面。
		//! @detail 部屋の中を撮るので、近い面は小さく、遠い面はステージ全体が入る長さ。
		constexpr float CaptureNear = 1.0f;
		//! 撮る時の遠い面（ステージ全体が入る長さ）。
		constexpr float CaptureFar = 4000.0f;

		//! 光の計算のシェーダーへ渡すプローブの値。HLSL の ProbeBuffer と同じ並び。
		struct ProbeConstants {
			int32_t Count;		//!< 渡すプローブの数（0 なら IBL なし）
			float MaxMip;		//!< 一番ぼけた段の番号（粗さ 1）
			float Padding[2];	//!< 並びを HLSL とそろえる詰め物
			ReflectionProbeRenderer::ProbeData Probes[ReflectionProbeRenderer::MaxProbes];	//!< プローブごとの値
		};
		//! ぼかすシェーダーの値。HLSL の PrefilterBuffer と同じ並び。
		struct PrefilterConstants {
			float Roughness;	//!< この段の粗さ（0 なら写すだけ）
			float SourceSize;	//!< 撮った画像の一辺
			uint32_t Face;		//!< 書いている面（0〜5）
			float Padding;		//!< 大きさを16の倍数にそろえる詰め物
		};

		//! キューブマップの面ごとの、見る向き（Direct3D の面の決まり。左手系）。
		const Vector3 FaceDirections[6] = {
			Vector3(1, 0, 0), Vector3(-1, 0, 0), Vector3(0, 1, 0), Vector3(0, -1, 0), Vector3(0, 0, 1), Vector3(0, 0, -1) };
		//! キューブマップの面ごとの、上の向き（Direct3D の面の決まり。左手系）。
		const Vector3 FaceUps[6] = {
			Vector3(0, 1, 0), Vector3(0, 1, 0), Vector3(0, 0, -1), Vector3(0, 0, 1), Vector3(0, 1, 0), Vector3(0, 1, 0) };

		//----------------------------------------------------------------------------
		//! 一辺 size の画像の、縮小画像の段の数（1×1 まで）を数える。
		//! @param [in] size 画像の一辺
		//! @return 段の数
		//----------------------------------------------------------------------------
		uint32_t CountMips(uint32_t size) noexcept
		{
			uint32_t count = 1;
			while (size > 1) {
				size >>= 1;
				++count;
			}
			return count;
		}
	}

	//----------------------------------------------------------------------------
	//! 描画設定の大きさで画像を作る。
	//! @detail 先に定数バッファ・サンプラー・ぼかすシェーダーを作り、作れなかった時はエラーを記録して false を返す（IBL なしで描く）。
	//! 作れたら、借りた番号を全部空け、描画設定を当て直して画像を作り、プローブなしの値を渡しておく。
	//----------------------------------------------------------------------------
	bool ReflectionProbeRenderer::Init()
	{
		ID3D11Device* device = Renderer::GetDevice();
		if (!device) {
			return false;
		}
		D3D11_BUFFER_DESC bufferDesc{};
		bufferDesc.Usage = D3D11_USAGE_DEFAULT;
		bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		bufferDesc.ByteWidth = sizeof(ProbeConstants);
		bool isCreated = SUCCEEDED(device->CreateBuffer(&bufferDesc, nullptr, s_probeBuffer.GetAddressOf()));
		bufferDesc.ByteWidth = sizeof(PrefilterConstants);
		isCreated = isCreated && SUCCEEDED(device->CreateBuffer(&bufferDesc, nullptr, s_prefilterBuffer.GetAddressOf()));
		D3D11_SAMPLER_DESC samplerDesc{};
		samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
		samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
		samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
		samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
		samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
		isCreated = isCreated && SUCCEEDED(device->CreateSamplerState(&samplerDesc, s_sampler.GetAddressOf()));
		isCreated = isCreated && CreateShaders();
		if (!isCreated) {
			LogError("反射のプローブ（IBL）の道具を作れませんでした。IBLなしで描きます。");
			return false;
		}
		s_slotUsed.fill(false);
		s_appliedGraphicsVersion = 0;
		ApplyGraphicsSettings();
		SetProbes(nullptr, 0);
		return true;
	}

	//----------------------------------------------------------------------------
	//! 画像・シェーダー・定数バッファ・サンプラーを手放す。
	//----------------------------------------------------------------------------
	void ReflectionProbeRenderer::Dispose() noexcept
	{
		for (auto& view : s_captureFaceViews) {
			view.Reset();
		}
		s_captureResourceView.Reset();
		s_captureDepthView.Reset();
		s_captureTexture.Reset();
		s_probeResourceView.Reset();
		s_probeTexture.Reset();
		s_prefilterVertexShader.Reset();
		s_prefilterPixelShader.Reset();
		s_prefilterBuffer.Reset();
		s_probeBuffer.Reset();
		s_sampler.Reset();
		s_isAvailable = false;
		s_size = 0;
	}

	//----------------------------------------------------------------------------
	//! 描画設定（大きさ・入り切り）が変わっていれば作り直す。
	//! @detail 描画設定の版が前と同じなら何もしない。版が変わっても、大きさと入り切りが同じなら作り直さない。
	//! 作り直した時は、画像を作り直した回数を増やし、プローブなしの値を渡す。
	//----------------------------------------------------------------------------
	bool ReflectionProbeRenderer::ApplyGraphicsSettings()
	{
		const GraphicsSettings& settings = GraphicsSettings::Instance();
		if (settings.GetVersion() == s_appliedGraphicsVersion || !Renderer::GetDevice()) {
			return false;
		}
		s_appliedGraphicsVersion = settings.GetVersion();
		const GraphicsSettingsData& data = settings.Get();
		const uint32_t size = data.ReflectionProbesEnabled ? data.ReflectionProbeSize : 0;
		if (size == s_size && s_isAvailable == data.ReflectionProbesEnabled) {
			return false;
		}
		UnbindForWriting();
		s_isAvailable = size > 0 && CreateResources(size);
		if (!s_isAvailable) {
			s_size = 0;
		}
		// 作り直した画像は空なので、全部のプローブを撮り直させる。
		++s_generation;
		SetProbes(nullptr, 0);
		return true;
	}

	//----------------------------------------------------------------------------
	//! 一辺 size の、撮る画像・深度・ぼかしたプローブの配列を作る。
	//! @detail 前の画像は先に手放す。作れなかった時は、エラーを記録する。
	//----------------------------------------------------------------------------
	bool ReflectionProbeRenderer::CreateResources(uint32_t size)
	{
		ID3D11Device* device = Renderer::GetDevice();
		for (auto& view : s_captureFaceViews) {
			view.Reset();
		}
		s_captureResourceView.Reset();
		s_captureDepthView.Reset();
		s_captureTexture.Reset();
		s_probeResourceView.Reset();
		s_probeTexture.Reset();
		s_size = size;
		s_mipCount = (std::min)(ProbeMipCount, CountMips(size));

		// 撮る画像：6 面のキューブマップ。縮小画像の段を全部持ち、GenerateMips で作る
		// （ぼかす時に、遠くの方向を粗い段から読む）。
		D3D11_TEXTURE2D_DESC captureDesc{};
		captureDesc.Width = size;
		captureDesc.Height = size;
		captureDesc.MipLevels = CountMips(size);
		captureDesc.ArraySize = 6;
		captureDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
		captureDesc.SampleDesc.Count = 1;
		captureDesc.Usage = D3D11_USAGE_DEFAULT;
		captureDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
		captureDesc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE | D3D11_RESOURCE_MISC_GENERATE_MIPS;
		bool isCreated = SUCCEEDED(device->CreateTexture2D(&captureDesc, nullptr, s_captureTexture.GetAddressOf()));
		for (uint32_t face = 0; isCreated && face < 6; ++face) {
			D3D11_RENDER_TARGET_VIEW_DESC viewDesc{};
			viewDesc.Format = captureDesc.Format;
			viewDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
			viewDesc.Texture2DArray.MipSlice = 0;
			viewDesc.Texture2DArray.FirstArraySlice = face;
			viewDesc.Texture2DArray.ArraySize = 1;
			isCreated = SUCCEEDED(device->CreateRenderTargetView(s_captureTexture.Get(), &viewDesc, s_captureFaceViews[face].GetAddressOf()));
		}
		if (isCreated) {
			D3D11_SHADER_RESOURCE_VIEW_DESC resourceDesc{};
			resourceDesc.Format = captureDesc.Format;
			resourceDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
			resourceDesc.TextureCube.MipLevels = captureDesc.MipLevels;
			isCreated = SUCCEEDED(device->CreateShaderResourceView(s_captureTexture.Get(), &resourceDesc, s_captureResourceView.GetAddressOf()));
		}
		D3D11_TEXTURE2D_DESC depthDesc{};
		depthDesc.Width = size;
		depthDesc.Height = size;
		depthDesc.MipLevels = 1;
		depthDesc.ArraySize = 1;
		depthDesc.Format = DXGI_FORMAT_D32_FLOAT;
		depthDesc.SampleDesc.Count = 1;
		depthDesc.Usage = D3D11_USAGE_DEFAULT;
		depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
		ComPtr<ID3D11Texture2D> depthTexture;
		isCreated = isCreated && SUCCEEDED(device->CreateTexture2D(&depthDesc, nullptr, depthTexture.GetAddressOf())) &&
			SUCCEEDED(device->CreateDepthStencilView(depthTexture.Get(), nullptr, s_captureDepthView.GetAddressOf()));

		// ぼかした全部のプローブ：キューブマップの配列。段 m には、粗さ m ÷ (段の数 − 1) でぼかした物が入る。
		D3D11_TEXTURE2D_DESC probeDesc = captureDesc;
		probeDesc.MipLevels = s_mipCount;
		probeDesc.ArraySize = 6 * MaxProbes;
		probeDesc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
		isCreated = isCreated && SUCCEEDED(device->CreateTexture2D(&probeDesc, nullptr, s_probeTexture.GetAddressOf()));
		if (isCreated) {
			D3D11_SHADER_RESOURCE_VIEW_DESC resourceDesc{};
			resourceDesc.Format = probeDesc.Format;
			resourceDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY;
			resourceDesc.TextureCubeArray.MipLevels = s_mipCount;
			resourceDesc.TextureCubeArray.First2DArrayFace = 0;
			resourceDesc.TextureCubeArray.NumCubes = MaxProbes;
			isCreated = SUCCEEDED(device->CreateShaderResourceView(s_probeTexture.Get(), &resourceDesc, s_probeResourceView.GetAddressOf()));
		}
		if (!isCreated) {
			LogError("反射のプローブ（IBL）の画像を作れませんでした。IBLなしで描きます。");
		}
		return isCreated;
	}

	//----------------------------------------------------------------------------
	//! 撮った画像をぼかすシェーダーを作る。
	//! @detail 作れなかった時は、コンパイルのエラーを記録する。
	//----------------------------------------------------------------------------
	bool ReflectionProbeRenderer::CreateShaders()
	{
		// 画面全体を覆う三角形を 1 枚描き、画素ごとに「その面のその方向」を、
		// 撮った画像から GGX の分布でたくさん読んで混ぜる。
		// 遠い方向ほど粗い段から読む（読む数が少なくても、ちらつかない。Filtered Importance Sampling）。
		static const char source[] = R"(
TextureCube Source : register(t0);
SamplerState LinearSampler : register(s2);
cbuffer PrefilterBuffer : )" HLSL_CBUFFER_REGISTER(CB_SLOT_PASS) R"( { float Roughness; float SourceSize; uint Face; float Padding; }
struct VSOut { float4 Position : SV_Position; float2 Uv : TEXCOORD0; };
static const float PI = 3.14159265f;
VSOut VS(uint id : SV_VertexID)
{
    VSOut output;
    float2 uv = float2((id << 1) & 2, id & 2);
    output.Position = float4(uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
    output.Uv = uv;
    return output;
}
float3 FaceDirection(uint face, float2 uv)
{
    float2 st = uv * 2.0f - 1.0f;
    if (face == 0) return float3(1.0f, -st.y, -st.x);
    if (face == 1) return float3(-1.0f, -st.y, st.x);
    if (face == 2) return float3(st.x, 1.0f, st.y);
    if (face == 3) return float3(st.x, -1.0f, -st.y);
    if (face == 4) return float3(st.x, -st.y, 1.0f);
    return float3(-st.x, -st.y, -1.0f);
}
float RadicalInverse(uint bits)
{
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return float(bits) * 2.3283064365386963e-10f;
}
float3 ImportanceSampleGgx(float2 xi, float3 n, float alpha)
{
    float phi = 2.0f * PI * xi.x;
    float cosTheta = sqrt((1.0f - xi.y) / (1.0f + (alpha * alpha - 1.0f) * xi.y));
    float sinTheta = sqrt(1.0f - cosTheta * cosTheta);
    float3 h = float3(sinTheta * cos(phi), sinTheta * sin(phi), cosTheta);
    float3 up = abs(n.z) < 0.999f ? float3(0.0f, 0.0f, 1.0f) : float3(1.0f, 0.0f, 0.0f);
    float3 tangentX = normalize(cross(up, n));
    float3 tangentY = cross(n, tangentX);
    return normalize(tangentX * h.x + tangentY * h.y + n * h.z);
}
float4 PS(VSOut input) : SV_Target
{
    float3 n = normalize(FaceDirection(Face, input.Uv));
    if (Roughness <= 0.0f)
    {
        return float4(Source.SampleLevel(LinearSampler, n, 0.0f).rgb, 1.0f);
    }
    const uint SampleCount = 64;
    float alpha = Roughness * Roughness;
    float texelSolidAngle = 4.0f * PI / (6.0f * SourceSize * SourceSize);
    float3 sum = 0.0f;
    float weight = 0.0f;
    for (uint index = 0; index < SampleCount; ++index)
    {
        float2 xi = float2((float)index / (float)SampleCount, RadicalInverse(index));
        float3 h = ImportanceSampleGgx(xi, n, alpha);
        float3 l = normalize(2.0f * dot(n, h) * h - n);
        float nl = saturate(dot(n, l));
        if (nl > 0.0f)
        {
            float nh = saturate(dot(n, h));
            float alpha2 = alpha * alpha;
            float d = nh * nh * (alpha2 - 1.0f) + 1.0f;
            float distribution = alpha2 / (PI * d * d);
            float pdf = distribution * 0.25f;
            float sampleSolidAngle = 1.0f / ((float)SampleCount * pdf + 1.0e-4f);
            float lod = max(0.5f * log2(sampleSolidAngle / texelSolidAngle) + 1.0f, 0.0f);
            sum += Source.SampleLevel(LinearSampler, l, lod).rgb * nl;
            weight += nl;
        }
    }
    return float4(sum / max(weight, 1.0e-4f), 1.0f);
}
)";
		ID3D11Device* device = Renderer::GetDevice();
		ComPtr<ID3DBlob> vertexBlob;
		ComPtr<ID3DBlob> pixelBlob;
		ComPtr<ID3DBlob> errorBlob;
		const bool isCreated =
			SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "ProbePrefilter", nullptr, nullptr, "VS", "vs_5_0", 0, 0,
				vertexBlob.GetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) &&
			SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "ProbePrefilter", nullptr, nullptr, "PS", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
				pixelBlob.GetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) &&
			SUCCEEDED(device->CreateVertexShader(vertexBlob->GetBufferPointer(), vertexBlob->GetBufferSize(), nullptr,
				s_prefilterVertexShader.GetAddressOf())) &&
			SUCCEEDED(device->CreatePixelShader(pixelBlob->GetBufferPointer(), pixelBlob->GetBufferSize(), nullptr,
				s_prefilterPixelShader.GetAddressOf()));
		if (!isCreated && errorBlob && errorBlob->GetBufferPointer()) {
			LogError(std::string("反射のプローブをぼかすシェーダーを作れませんでした。") +
				std::string(static_cast<const char*>(errorBlob->GetBufferPointer()), errorBlob->GetBufferSize()));
		}
		return isCreated;
	}

	//----------------------------------------------------------------------------
	//! 配列の番号を 1 つ借りる。
	//! @detail 空いている中で一番小さい番号を借りる。
	//----------------------------------------------------------------------------
	int ReflectionProbeRenderer::AcquireSlot() noexcept
	{
		for (uint32_t slot = 0; slot < MaxProbes; ++slot) {
			if (!s_slotUsed[slot]) {
				s_slotUsed[slot] = true;
				return static_cast<int>(slot);
			}
		}
		return -1;
	}

	//----------------------------------------------------------------------------
	//! 借りた配列の番号を返す。
	//----------------------------------------------------------------------------
	void ReflectionProbeRenderer::ReleaseSlot(int slot) noexcept
	{
		if (slot >= 0 && slot < static_cast<int>(MaxProbes)) {
			s_slotUsed[static_cast<uint32_t>(slot)] = false;
		}
	}

	//----------------------------------------------------------------------------
	//! 面 face を、位置 position から撮り始める。
	//! @detail 撮っている間は IBL を使わない（上下 2 色の環境光で描く）。Renderer::IsProbeCapture() が true になる。
	//! 撮る前のカメラの行列は覚えておき、EndCaptureFace で戻す。
	//----------------------------------------------------------------------------
	bool ReflectionProbeRenderer::BeginCaptureFace(uint32_t face, const Vector3& position)
	{
		if (!s_isAvailable || face >= 6 || s_isCapturing) {
			return false;
		}
		ID3D11DeviceContext* context = Renderer::GetDeviceContext();
		UnbindForWriting();
		// 撮る間は IBL を使わない（撮っている最中の画像を読まない。光の計算は上下 2 色の環境光で行う）。
		ProbeConstants constants{};
		constants.Count = 0;
		context->UpdateSubresource(s_probeBuffer.Get(), 0, nullptr, &constants, 0, 0);
		context->PSSetConstantBuffers(ProbeBufferSlot, 1, s_probeBuffer.GetAddressOf());

		ID3D11RenderTargetView* target = s_captureFaceViews[face].Get();
		context->OMSetRenderTargets(1, &target, s_captureDepthView.Get());
		D3D11_VIEWPORT viewport{};
		viewport.Width = static_cast<float>(s_size);
		viewport.Height = static_cast<float>(s_size);
		viewport.MaxDepth = 1.0f;
		context->RSSetViewports(1, &viewport);
		// 何も無い方向（ステージには天井が無いので、主に上）は、画面の背景のほぼ黒ではなく、環境光の上からの色で塗る。
		// 黒のままだと、上を向いた金属の床がその黒を映し、壁の環境光も上半分が黒になって、部屋全体が暗く沈む。
		// 上からの色は、上下2色の環境光（プローブの無い所）と同じ明るさなので、プローブの有る所と無い所の差も出にくい。
		const LIGHT light = Renderer::GetLight();
		const float clearColor[4] = { light.Ambient.x, light.Ambient.y, light.Ambient.z, 1.0f };
		context->ClearRenderTargetView(target, clearColor);
		context->ClearDepthStencilView(s_captureDepthView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);

		// 影の地図へ描く時と同じく、各物体の Draw は変えず、カメラの行列だけを差し替える。
		s_savedView = Renderer::GetCurrentViewMatrix();
		s_savedProjection = Renderer::GetCurrentProjectionMatrix();
		const Matrix4x4 view = DirectX::XMMatrixLookToLH(position, FaceDirections[face], FaceUps[face]);
		const Matrix4x4 projection = DirectX::XMMatrixPerspectiveFovLH(DirectX::XM_PIDIV2, 1.0f, CaptureNear, CaptureFar);
		Renderer::InvalidateStateCache();
		Renderer::SetCameraOverride(view, projection);
		Renderer::SetProbeCapture(true);
		s_isCapturing = true;
		return true;
	}

	//----------------------------------------------------------------------------
	//! 撮り終えて、カメラの行列と描画先を戻す。
	//! @detail 撮っていなければ何もしない。描画先は外すだけなので、呼ぶ側が付け直す。
	//----------------------------------------------------------------------------
	void ReflectionProbeRenderer::EndCaptureFace()
	{
		if (!s_isCapturing) {
			return;
		}
		s_isCapturing = false;
		Renderer::SetProbeCapture(false);
		Renderer::ClearCameraOverride();
		Renderer::SetViewMatrix(&s_savedView);
		Renderer::SetProjectionMatrix(&s_savedProjection);
		Renderer::GetDeviceContext()->OMSetRenderTargets(0, nullptr, nullptr);
	}

	//----------------------------------------------------------------------------
	//! 撮った 6 面をぼかして、配列の番号 slot へ入れる。
	//! @detail 撮った画像の縮小画像の段を作ってから、ぼかした物の段ごと・面ごとに描く。段 m の粗さは m ÷ (段の数 − 1)。
	//! 使えない時・番号が範囲の外の時は何もしない。終わったらブレンドと深度の設定を、ふつうの描画の物へ戻す。
	//----------------------------------------------------------------------------
	void ReflectionProbeRenderer::FinishCapture(int slot)
	{
		if (!s_isAvailable || slot < 0 || slot >= static_cast<int>(MaxProbes)) {
			return;
		}
		ID3D11Device* device = Renderer::GetDevice();
		ID3D11DeviceContext* context = Renderer::GetDeviceContext();
		UnbindForWriting();
		context->OMSetRenderTargets(0, nullptr, nullptr);
		context->GenerateMips(s_captureResourceView.Get());

		Renderer::SetBlendState(BS_NONE);
		Renderer::SetDepthMode(DepthMode::Disabled);
		context->IASetInputLayout(nullptr);
		context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		context->VSSetShader(s_prefilterVertexShader.Get(), nullptr, 0);
		context->PSSetShader(s_prefilterPixelShader.Get(), nullptr, 0);
		context->PSSetShaderResources(0, 1, s_captureResourceView.GetAddressOf());
		context->PSSetSamplers(ProbeSamplerSlot, 1, s_sampler.GetAddressOf());
		context->PSSetConstantBuffers(ShaderSlot::Pass, 1, s_prefilterBuffer.GetAddressOf());
		for (uint32_t mip = 0; mip < s_mipCount; ++mip) {
			const uint32_t mipSize = (std::max)(s_size >> mip, 1u);
			D3D11_VIEWPORT viewport{};
			viewport.Width = static_cast<float>(mipSize);
			viewport.Height = static_cast<float>(mipSize);
			viewport.MaxDepth = 1.0f;
			context->RSSetViewports(1, &viewport);
			for (uint32_t face = 0; face < 6; ++face) {
				D3D11_RENDER_TARGET_VIEW_DESC viewDesc{};
				viewDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
				viewDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
				viewDesc.Texture2DArray.MipSlice = mip;
				viewDesc.Texture2DArray.FirstArraySlice = static_cast<uint32_t>(slot) * 6 + face;
				viewDesc.Texture2DArray.ArraySize = 1;
				ComPtr<ID3D11RenderTargetView> view;
				if (FAILED(device->CreateRenderTargetView(s_probeTexture.Get(), &viewDesc, view.GetAddressOf()))) {
					continue;
				}
				PrefilterConstants constants{};
				constants.Roughness = s_mipCount > 1 ? static_cast<float>(mip) / static_cast<float>(s_mipCount - 1) : 0.0f;
				constants.SourceSize = static_cast<float>(s_size);
				constants.Face = face;
				context->UpdateSubresource(s_prefilterBuffer.Get(), 0, nullptr, &constants, 0, 0);
				ID3D11RenderTargetView* target = view.Get();
				context->OMSetRenderTargets(1, &target, nullptr);
				context->Draw(3, 0);
			}
		}
		// 読んだ画像と描画先を外し、シェーダーと t0 を自前で付けたので、覚えも捨てる。
		ID3D11ShaderResourceView* none = nullptr;
		context->PSSetShaderResources(0, 1, &none);
		context->OMSetRenderTargets(0, nullptr, nullptr);
		Renderer::InvalidateStateCache();
		Renderer::SetBlendState(BS_ALPHABLEND);
		Renderer::SetDepthMode(DepthMode::ReadWrite);
	}

	//----------------------------------------------------------------------------
	//! 今のプローブを、プローブの定数バッファと t6 で渡す。
	//! @detail 使えない時・probes が nullptr の時は、0 個として渡す（IBL なし）。
	//----------------------------------------------------------------------------
	void ReflectionProbeRenderer::SetProbes(const ProbeData* probes, uint32_t count)
	{
		ID3D11DeviceContext* context = Renderer::GetDeviceContext();
		if (!context || !s_probeBuffer) {
			return;
		}
		ProbeConstants constants{};
		const uint32_t sendCount = s_isAvailable && probes ? (std::min)(count, MaxProbes) : 0;
		constants.Count = static_cast<int32_t>(sendCount);
		constants.MaxMip = s_mipCount > 0 ? static_cast<float>(s_mipCount - 1) : 0.0f;
		for (uint32_t index = 0; index < sendCount; ++index) {
			constants.Probes[index] = probes[index];
		}
		context->UpdateSubresource(s_probeBuffer.Get(), 0, nullptr, &constants, 0, 0);
		BindForShading();
	}

	//----------------------------------------------------------------------------
	//! プローブの定数バッファ・配列・サンプラーを、光の計算のシェーダーへ付ける。
	//! @detail 使えない時は、t6 を空にする（配列を付けない）。
	//----------------------------------------------------------------------------
	void ReflectionProbeRenderer::BindForShading()
	{
		ID3D11DeviceContext* context = Renderer::GetDeviceContext();
		context->PSSetConstantBuffers(ProbeBufferSlot, 1, s_probeBuffer.GetAddressOf());
		ID3D11ShaderResourceView* view = s_isAvailable ? s_probeResourceView.Get() : nullptr;
		context->PSSetShaderResources(ProbeTextureSlot, 1, &view);
		context->PSSetSamplers(ProbeSamplerSlot, 1, s_sampler.GetAddressOf());
	}

	//----------------------------------------------------------------------------
	//! プローブの配列を、読む物から外す（書く前に呼ぶ）。
	//! @detail 同じ画像を、読む物と描画先に同時には付けられないため。
	//----------------------------------------------------------------------------
	void ReflectionProbeRenderer::UnbindForWriting()
	{
		ID3D11DeviceContext* context = Renderer::GetDeviceContext();
		if (!context) {
			return;
		}
		ID3D11ShaderResourceView* none = nullptr;
		context->PSSetShaderResources(ProbeTextureSlot, 1, &none);
	}
} // namespace Engine
