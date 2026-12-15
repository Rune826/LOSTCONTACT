//! @file AmbientOcclusionRenderer.cpp
//! @brief AmbientOcclusionRendererの実装

#include "AmbientOcclusionRenderer.h"

#include <algorithm>
#include <string>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include "../GpuTimer/GpuTimer.h"
#include "../GraphicsSettings/GraphicsSettings.h"
#include "../Renderer.h"
#include "../ShaderSlots.h"
#include "../../Utility/Debug/Debug.h"

using Microsoft::WRL::ComPtr;

namespace Engine {
	namespace {
		//! 遮蔽の画像を付けるスロット（t8）。
		//! @detail シェーダーのスロットは、光の計算のシェーダー（ModelLighting.hlsli）と合わせる（定数バッファの番号は ShaderSlots.hlsli の表）。
		constexpr UINT LitTextureSlot = 8;
		//! 遮蔽を計算・ぼかすシェーダーの値を付けるスロット（パス用の箱。描く直前に付ける）。
		constexpr UINT PassConstantSlot = ShaderSlot::Pass;

		//! 面とほぼ平らな向きの点を、遮る物として数えない傾き。
		//! @detail 面の向きを深度から求める時の誤差で、平らな面が暗くならないように。
		constexpr float AngleBias = 0.1f;
		//! ぼかす時の、奥行きの違いへの厳しさ。
		//! @detail 奥行きがこの割合より違う画素は混ぜない（1 ÷ この値。物の縁をまたいで、暗さがにじまないように）。
		constexpr float BlurDepthSharpness = 30.0f;

		//! 遮蔽を計算・ぼかすシェーダーへ渡す値（パス用の箱）。HLSL の OcclusionPassBuffer と同じ並び。
		struct PassConstants {
			float Projection[4];	//!< 射影行列の _11・_22・_33・_43（深度からカメラ空間の位置へ戻すのに使う）
			float ScreenSize[4];	//!< xy：画素の数、zw：その逆数
			float Shape[4];			//!< x：調べる半径、y：濃さ、z：暗さの乗数、w：数えない傾き
			float Range[4];			//!< x：薄くし始める距離、y：遮蔽なしになる距離、z：調べる点の数
			float Blur[4];			//!< xy：ぼかす向き（画素）、z：奥行きの違いへの厳しさ
		};

		//! 画面全体を覆う三角形の頂点シェーダー。
		ComPtr<ID3D11VertexShader> s_vertexShader;
		//! 遮蔽を計算するピクセルシェーダー。
		ComPtr<ID3D11PixelShader> s_occlusionPixelShader;
		//! 遮蔽の画像を 1 方向へぼかすピクセルシェーダー。
		ComPtr<ID3D11PixelShader> s_blurPixelShader;
		//! 遮蔽を計算・ぼかすシェーダーへ渡す値の定数バッファ。
		ComPtr<ID3D11Buffer> s_passBuffer;

		//----------------------------------------------------------------------------
		//! 定数バッファを作る。
		//! @param [in]     device     作るデバイス
		//! @param [in]     byteWidth  バッファの大きさ（バイト）
		//! @param [in,out] buffer     作ったバッファを入れる先（前の物は手放す）
		//! @retval true  作れた
		//! @retval false 作れなかった
		//----------------------------------------------------------------------------
		bool CreateConstantBuffer(ID3D11Device* device, UINT byteWidth, ComPtr<ID3D11Buffer>& buffer)
		{
			D3D11_BUFFER_DESC desc{};
			desc.ByteWidth = byteWidth;
			desc.Usage = D3D11_USAGE_DEFAULT;
			desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
			return SUCCEEDED(device->CreateBuffer(&desc, nullptr, buffer.ReleaseAndGetAddressOf()));
		}
	}

	bool AmbientOcclusionRenderer::s_isAvailable = false;
	bool AmbientOcclusionRenderer::s_isBoundForShading = false;
	bool AmbientOcclusionRenderer::s_isDebugView = false;
	AmbientOcclusionRenderer::Parameters AmbientOcclusionRenderer::s_parameters{};

	//----------------------------------------------------------------------------
	//! シェーダーと定数バッファを作る。
	//! @detail 作れなかった時は、エラーを記録し、遮蔽なしで描く。
	//----------------------------------------------------------------------------
	bool AmbientOcclusionRenderer::Init()
	{
		ID3D11Device* device = Renderer::GetDevice();
		ID3D11DeviceContext* context = Renderer::GetDeviceContext();
		s_isAvailable = false;
		s_isBoundForShading = false;
		if (!device || !context) {
			return false;
		}
		// 遮蔽の使い方（視点の箱）は、遮蔽を計算できない時も「使わない」にしておく
		// （光の計算のシェーダーが、いつも読むため）。
		UploadLitConstants(false);
		s_isAvailable = CreateConstantBuffer(device, sizeof(PassConstants), s_passBuffer) && CreateShaders();
		if (!s_isAvailable) {
			LogError("環境光の遮蔽（SSAO）を用意できませんでした。遮蔽なしで描きます。");
		}
		return s_isAvailable;
	}

	//----------------------------------------------------------------------------
	//! シェーダーと定数バッファを手放す。
	//----------------------------------------------------------------------------
	void AmbientOcclusionRenderer::Dispose() noexcept
	{
		s_isAvailable = false;
		s_isBoundForShading = false;
		s_blurPixelShader.Reset();
		s_occlusionPixelShader.Reset();
		s_vertexShader.Reset();
		s_passBuffer.Reset();
	}

	//----------------------------------------------------------------------------
	//! 見た目の調整値を、使える範囲に収めて設定する。
	//! @detail FadeEnd は、FadeStart より必ず遠くする。
	//----------------------------------------------------------------------------
	void AmbientOcclusionRenderer::SetParameters(const Parameters& parameters) noexcept
	{
		s_parameters.Strength = std::clamp(parameters.Strength, 0.0f, 4.0f);
		s_parameters.Radius = std::clamp(parameters.Radius, 1.0f, 500.0f);
		s_parameters.Power = std::clamp(parameters.Power, 0.25f, 8.0f);
		s_parameters.FadeStart = (std::max)(parameters.FadeStart, 0.0f);
		s_parameters.FadeEnd = (std::max)(parameters.FadeEnd, s_parameters.FadeStart + 1.0f);
	}

	//----------------------------------------------------------------------------
	//! 遮蔽を計算するシェーダーと、ぼかすシェーダーを作る。
	//! @detail 作れなかった時は、コンパイルのエラーを記録する。
	//----------------------------------------------------------------------------
	bool AmbientOcclusionRenderer::CreateShaders()
	{
		// 画面全体を覆う三角形を 1 枚描く。PSOcclusion が遮蔽を計算し、PSBlur が 1 方向へぼかす（横・縦の 2 回）。
		static const char source[] = R"(
Texture2D<float> InputA : register(t0); // PSOcclusion：深度の下描き。PSBlur：遮蔽の画像
Texture2D<float> InputB : register(t1); // PSBlur：深度の下描き
cbuffer OcclusionPassBuffer : )" HLSL_CBUFFER_REGISTER(CB_SLOT_PASS) R"(
{
    float4 Projection; // 射影行列の _11・_22・_33・_43
    float4 ScreenSize; // xy：画素の数、zw：その逆数
    float4 Shape;      // x：調べる半径、y：濃さ、z：暗さの乗数、w：数えない傾き
    float4 Range;      // x：薄くし始める距離、y：遮蔽なしになる距離、z：調べる点の数
    float4 Blur;       // xy：ぼかす向き（画素）、z：奥行きの違いへの厳しさ
}
float4 VS(uint id : SV_VertexID) : SV_Position
{
    float2 uv = float2((id << 1) & 2, id & 2);
    return float4(uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
}
// 深度バッファの値（0〜1）を、カメラからの奥行き（ワールドの長さ）へ戻す。
float ViewDepth(float depth)
{
    return Projection.w / (depth - Projection.z);
}
// その画素に映っている面の、カメラ空間の位置。画面の外は、端の画素を読む。
float3 ViewPositionAt(int2 pixel)
{
    pixel = clamp(pixel, int2(0, 0), int2(ScreenSize.xy) - 1);
    float z = ViewDepth(InputA.Load(int3(pixel, 0)));
    float2 ndc = (float2(pixel) + 0.5f) * ScreenSize.zw * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f);
    return float3(ndc.x * z / Projection.x, ndc.y * z / Projection.y, z);
}
float PSOcclusion(float4 position : SV_Position) : SV_Target
{
    int2 pixel = int2(position.xy);
    // 何も描かれていない画素（背景）は、遮蔽なし。
    if (InputA.Load(int3(pixel, 0)) >= 1.0f)
    {
        return 1.0f;
    }
    float3 center = ViewPositionAt(pixel);
    if (center.z >= Range.y)
    {
        return 1.0f;
    }
    // 面の向きは、隣の画素との位置の差から求める。左右・上下それぞれ、奥行きの近い方の隣を使う
    // （物の縁では、遠い方の隣は別の物なので、使うと向きが狂う）。
    float3 left = ViewPositionAt(pixel + int2(-1, 0));
    float3 right = ViewPositionAt(pixel + int2(1, 0));
    float3 up = ViewPositionAt(pixel + int2(0, -1));
    float3 down = ViewPositionAt(pixel + int2(0, 1));
    float3 dx = abs(left.z - center.z) < abs(right.z - center.z) ? center - left : right - center;
    float3 dy = abs(up.z - center.z) < abs(down.z - center.z) ? center - up : down - center;
    float3 normal = normalize(cross(dy, dx));
    // カメラの方を向かせる。
    if (dot(normal, center) > 0.0f)
    {
        normal = -normal;
    }

    // 調べる半径が、画面で何画素になるか。近くの物では大きくなりすぎるので、画面の高さの 12% で止める
    // （遠く離れた画素を読むほど、遅くなる）。1 画素より小さければ、調べない。
    float radius = Shape.x;
    float radiusPixels = min(radius * Projection.y * 0.5f * ScreenSize.y / center.z, ScreenSize.y * 0.12f);
    if (radiusPixels < 1.0f)
    {
        return 1.0f;
    }
    int count = (int)Range.z;
    // 点の並びを画素ごとに回す角度（画素の位置だけで決まる雑音。Interleaved Gradient Noise）。
    float rotation = 6.2831853f * frac(52.9829189f * frac(dot(position.xy, float2(0.06711056f, 0.00583715f))));
    float sum = 0.0f;
    for (int index = 0; index < count; ++index)
    {
        // 中心から外へ、7 周する渦巻きの順に並べる。
        float alpha = (index + 0.5f) / count;
        float angle = alpha * (7.0f * 6.2831853f) + rotation;
        float2 offset = float2(cos(angle), sin(angle)) * (alpha * radiusPixels);
        float3 toSample = ViewPositionAt(pixel + int2(round(offset))) - center;
        float distanceSquared = dot(toSample, toSample);
        // 面からどれだけ張り出した向きにあるか（0：面に沿っている、1：真上）。ごく近い点は、深度の粗さで向きが
        // 暴れるので、半径の 5% の長さを足して弱める。
        float cosine = dot(toSample, normal) * rsqrt(distanceSquared + 0.0025f * radius * radius);
        // 半径より遠い点は数えない（遠い壁で、手前の物が暗くならないように）。
        sum += saturate(cosine - Shape.w) * saturate(1.0f - distanceSquared / (radius * radius));
    }
    float occlusion = pow(saturate(1.0f - Shape.y * 2.0f * sum / count), Shape.z);
    // 遠い所は、だんだん薄くする。
    return lerp(occlusion, 1.0f, saturate((center.z - Range.x) / max(Range.y - Range.x, 1.0f)));
}
float PSBlur(float4 position : SV_Position) : SV_Target
{
    // 両側 4 画素ずつのガウスぼかし。奥行きの違う画素は、重みを減らして混ぜない。
    static const float weights[5] = { 0.227027f, 0.1945946f, 0.1216216f, 0.054054f, 0.016216f };
    int2 pixel = int2(position.xy);
    int2 last = int2(ScreenSize.xy) - 1;
    int2 direction = int2(Blur.xy);
    float centerDepth = ViewDepth(InputB.Load(int3(pixel, 0)));
    float sum = InputA.Load(int3(pixel, 0)) * weights[0];
    float total = weights[0];
    for (int index = 1; index <= 4; ++index)
    {
        for (int side = -1; side <= 1; side += 2)
        {
            int2 tap = clamp(pixel + direction * (index * side), int2(0, 0), last);
            float tapDepth = ViewDepth(InputB.Load(int3(tap, 0)));
            float weight = weights[index] * saturate(1.0f - abs(tapDepth - centerDepth) * Blur.z / centerDepth);
            sum += InputA.Load(int3(tap, 0)) * weight;
            total += weight;
        }
    }
    return sum / total;
}
)";
		ID3D11Device* device = Renderer::GetDevice();
		ComPtr<ID3DBlob> vertexBlob;
		ComPtr<ID3DBlob> occlusionBlob;
		ComPtr<ID3DBlob> blurBlob;
		ComPtr<ID3DBlob> errorBlob;
		const bool isCreated =
			SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "AmbientOcclusion", nullptr, nullptr, "VS", "vs_5_0", 0, 0,
				vertexBlob.GetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) &&
			SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "AmbientOcclusion", nullptr, nullptr, "PSOcclusion", "ps_5_0",
				D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, occlusionBlob.GetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) &&
			SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "AmbientOcclusion", nullptr, nullptr, "PSBlur", "ps_5_0",
				D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, blurBlob.GetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) &&
			SUCCEEDED(device->CreateVertexShader(vertexBlob->GetBufferPointer(), vertexBlob->GetBufferSize(), nullptr,
				s_vertexShader.ReleaseAndGetAddressOf())) &&
			SUCCEEDED(device->CreatePixelShader(occlusionBlob->GetBufferPointer(), occlusionBlob->GetBufferSize(), nullptr,
				s_occlusionPixelShader.ReleaseAndGetAddressOf())) &&
			SUCCEEDED(device->CreatePixelShader(blurBlob->GetBufferPointer(), blurBlob->GetBufferSize(), nullptr,
				s_blurPixelShader.ReleaseAndGetAddressOf()));
		if (!isCreated && errorBlob && errorBlob->GetBufferPointer()) {
			LogError(std::string("環境光の遮蔽（SSAO）のシェーダーを作れませんでした。") +
				std::string(static_cast<const char*>(errorBlob->GetBufferPointer()), errorBlob->GetBufferSize()));
		}
		return isCreated;
	}

	//----------------------------------------------------------------------------
	//! 光の計算のシェーダーへ、遮蔽の使い方を渡す。
	//! @detail 遮蔽の画像だけを見る時は、使う代わりに遮蔽の値だけを描かせる。
	//----------------------------------------------------------------------------
	void AmbientOcclusionRenderer::UploadLitConstants(bool enabled)
	{
		// 光の計算のシェーダーへ、遮蔽の使い方を渡す（Renderer の視点の箱。0：使わない、1：使う、2：遮蔽の値だけを描く）。
		Renderer::SetScreenOcclusionMode(!enabled ? 0.0f : s_isDebugView ? 2.0f : 1.0f);
	}

	//----------------------------------------------------------------------------
	//! 深度の下描きを始める。
	//! @detail true を返した時だけ、呼ぶ側が不透明な物を描いてから EndDepthPrepass を呼ぶ。
	//! 始めた時は、GPU の遮蔽の計算の時間を測り始める（GpuTimer::BeginOcclusion）。
	//----------------------------------------------------------------------------
	bool AmbientOcclusionRenderer::BeginDepthPrepass()
	{
		// カメラの視点で、HDR の画像へ描いている時だけ使う。
		HdrColorTarget* target = Renderer::GetSceneTarget();
		ID3D11DeviceContext* context = Renderer::GetDeviceContext();
		// 描画設定で切ってある時は、下描きもしない。
		if (!s_isAvailable || !GraphicsSettings::Instance().Get().AmbientOcclusionEnabled ||
			s_parameters.Strength <= 0.0f || !context || !target ||
			Renderer::IsShadowPass() || Renderer::IsProbeCapture() || !target->EnsureOcclusionImages()) {
			return false;
		}
		// GPU の時間を、本番の描画の中の内訳として測る（--perf の時だけ）。
		GpuTimer::BeginOcclusion();
		// 色は描かず、下描きの深度だけを描画先にする（大きさは HDR の画像と同じなので、ビューポートはそのまま）。
		context->OMSetRenderTargets(0, nullptr, target->PrepassDepthView.Get());
		context->ClearDepthStencilView(target->PrepassDepthView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
		Renderer::SetDepthMode(DepthMode::ReadWrite);
		Renderer::SetDepthPrepass(true);
		return true;
	}

	//----------------------------------------------------------------------------
	//! 下描きを終え、遮蔽を計算してぼかし、描画先を元へ戻して、光の計算のシェーダーへ渡す。
	//! @detail 渡す物は、遮蔽の画像（t8）と、視点の箱の遮蔽の使い方。
	//! 遠近のある投影でない時は、遮蔽を計算せず、描画先だけを戻す。
	//----------------------------------------------------------------------------
	void AmbientOcclusionRenderer::EndDepthPrepass()
	{
		Renderer::SetDepthPrepass(false);
		HdrColorTarget* target = Renderer::GetSceneTarget();
		ID3D11DeviceContext* context = Renderer::GetDeviceContext();
		if (!context || !target || !target->PrepassDepthResourceView) {
			return;
		}
		// 遠近のある投影（_44 が 0）でだけ計算する。射影行列は、下描きの間にカメラが設定した物。
		const Matrix4x4& projection = Renderer::GetCurrentProjectionMatrix();
		if (projection._44 != 0.0f || projection._11 == 0.0f || projection._22 == 0.0f) {
			Renderer::BindSceneTarget();
			GpuTimer::EndOcclusion();
			return;
		}
		PassConstants constants{};
		constants.Projection[0] = projection._11;
		constants.Projection[1] = projection._22;
		constants.Projection[2] = projection._33;
		constants.Projection[3] = projection._43;
		constants.ScreenSize[0] = static_cast<float>(target->Width);
		constants.ScreenSize[1] = static_cast<float>(target->Height);
		constants.ScreenSize[2] = 1.0f / static_cast<float>(target->Width);
		constants.ScreenSize[3] = 1.0f / static_cast<float>(target->Height);
		constants.Shape[0] = s_parameters.Radius;
		constants.Shape[1] = s_parameters.Strength;
		constants.Shape[2] = s_parameters.Power;
		constants.Shape[3] = AngleBias;
		constants.Range[0] = s_parameters.FadeStart;
		constants.Range[1] = s_parameters.FadeEnd;
		constants.Range[2] = static_cast<float>(GraphicsSettings::Instance().Get().AmbientOcclusionSamples);
		constants.Blur[2] = BlurDepthSharpness;

		ID3D11ShaderResourceView* const none[2] = { nullptr, nullptr };
		ID3D11ShaderResourceView* depth = target->PrepassDepthResourceView.Get();
		// ぼかしは t1 も使う。t1 は本番の光の計算が読む平行光源の影の地図（描く前の準備で付けた物）なので、
		// 覚えておいて最後に付け直す。
		ComPtr<ID3D11ShaderResourceView> directionalShadowMap;
		context->PSGetShaderResources(1, 1, directionalShadowMap.GetAddressOf());
		// 1. 遮蔽を計算する：深度 → 遮蔽の画像[0]。描画先を替えると、下描きの深度が描画先から外れて、読めるようになる。
		ID3D11RenderTargetView* renderTarget = target->OcclusionRenderTargetView[0].Get();
		context->OMSetRenderTargets(1, &renderTarget, nullptr);
		Renderer::PrepareFullscreenPass();
		context->VSSetShader(s_vertexShader.Get(), nullptr, 0);
		context->PSSetShader(s_occlusionPixelShader.Get(), nullptr, 0);
		context->PSSetConstantBuffers(PassConstantSlot, 1, s_passBuffer.GetAddressOf());
		context->UpdateSubresource(s_passBuffer.Get(), 0, nullptr, &constants, 0, 0);
		context->PSSetShaderResources(0, 1, &depth);
		context->Draw(3, 0);

		// 2. 横へぼかす：[0] → [1]。
		renderTarget = target->OcclusionRenderTargetView[1].Get();
		context->OMSetRenderTargets(1, &renderTarget, nullptr);
		context->PSSetShader(s_blurPixelShader.Get(), nullptr, 0);
		constants.Blur[0] = 1.0f;
		constants.Blur[1] = 0.0f;
		context->UpdateSubresource(s_passBuffer.Get(), 0, nullptr, &constants, 0, 0);
		ID3D11ShaderResourceView* blurInputs[2] = { target->OcclusionShaderResourceView[0].Get(), depth };
		context->PSSetShaderResources(0, 2, blurInputs);
		context->Draw(3, 0);

		// 3. 縦へぼかす：[1] → [0]。同じ画像を、読む物と描画先に同時には付けられないので、先に外す。
		context->PSSetShaderResources(0, 2, none);
		renderTarget = target->OcclusionRenderTargetView[0].Get();
		context->OMSetRenderTargets(1, &renderTarget, nullptr);
		constants.Blur[0] = 0.0f;
		constants.Blur[1] = 1.0f;
		context->UpdateSubresource(s_passBuffer.Get(), 0, nullptr, &constants, 0, 0);
		blurInputs[0] = target->OcclusionShaderResourceView[1].Get();
		context->PSSetShaderResources(0, 2, blurInputs);
		context->Draw(3, 0);

		// 描画先を HDR の画像へ戻し、光の計算のシェーダーが遮蔽の画像を読めるようにする。
		// シェーダーと t0 を自前で変えたので、Renderer の「直前と同じなら設定しない」覚えを捨てる。
		context->PSSetShaderResources(0, 2, none);
		context->PSSetShaderResources(1, 1, directionalShadowMap.GetAddressOf());
		Renderer::InvalidateStateCache();
		Renderer::BindSceneTarget();
		ID3D11ShaderResourceView* occlusion = target->OcclusionShaderResourceView[0].Get();
		context->PSSetShaderResources(LitTextureSlot, 1, &occlusion);
		UploadLitConstants(true);
		s_isBoundForShading = true;
		GpuTimer::EndOcclusion();
	}

	//----------------------------------------------------------------------------
	//! 不透明な物を描き終えた時に、遮蔽の画像を外す。
	//! @detail 半透明の物・次の視点・反射のプローブの撮影では、遮蔽を使わない。遮蔽の使い方も「使わない」へ戻す。
	//----------------------------------------------------------------------------
	void AmbientOcclusionRenderer::EndOpaque()
	{
		if (!s_isBoundForShading) {
			return;
		}
		s_isBoundForShading = false;
		ID3D11DeviceContext* context = Renderer::GetDeviceContext();
		if (!context) {
			return;
		}
		// 次に同じ画像へ書く時（次のフレーム・次の視点）に、読む物として付いたままにならないよう外す。
		ID3D11ShaderResourceView* none = nullptr;
		context->PSSetShaderResources(LitTextureSlot, 1, &none);
		UploadLitConstants(false);
	}
} // namespace Engine
