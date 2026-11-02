// Rendererがb0～b4へ設定する行列・材質・平行光源。register番号はC++側のSlotと一致させる。
#include "ModelLighting.hlsli"

cbuffer WorldBuffer : register(b0)
{
    matrix WorldMatrix;
}

cbuffer ViewBuffer : register(b1)
{
    matrix ViewMatrix;
}

cbuffer ProjectionBuffer : register(b2)
{
    matrix ProjectionMatrix;
}

cbuffer MaterialBuffer : register(b3)
{
    float4 MaterialAmbient;
    float4 MaterialDiffuse;
    float4 MaterialSpecular;
    float4 MaterialEmission;
    float MaterialShininess;
    int MaterialTextureEnable;
    // 専用演出シェーダーと同じ定数バッファ配置。標準描画では使わない。
    float2 EffectHeightBounds;
    float4 EffectParameters;
}

// TextureRendererが設定するベースカラー画像。
Texture2D DiffuseTexture : register(t0);
SamplerState TextureSampler : register(s0);

struct VSInput
{
	// ModelResource::ModelVertexと同じPosition・Normal・TexCoordの並びを受け取る。
    float3 Position : POSITION;
    float3 Normal : NORMAL;
    float2 TexCoord : TEXCOORD0;
};

struct VSOutput
{
    float4 Position : SV_POSITION;
    float2 TexCoord : TEXCOORD0;
    float3 WorldNormal : TEXCOORD1;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;

    // モデルの頂点をワールド、ビュー、画面座標の順で変換する。
    float4 position = mul(float4(input.Position, 1.0f), WorldMatrix);
    position = mul(position, ViewMatrix);
    output.Position = mul(position, ProjectionMatrix);
    output.TexCoord = input.TexCoord;
    // 部屋の部材は軸に沿った箱なので、XYZで違うScaleでもnormalizeだけで向きが保たれる。
    output.WorldNormal = normalize(mul(float4(input.Normal, 0.0f), WorldMatrix).xyz);
    return output;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
	// Textureが無いMeshでも描けるよう、Material色を基準に必要な場合だけ画像色を掛ける。
    float4 surfaceColor = MaterialDiffuse;
    if (MaterialTextureEnable != 0)
    {
        surfaceColor *= DiffuseTexture.Sample(TextureSampler, input.TexCoord);
    }

    // 平行光源で面の向きに応じた明暗を付けてから、光の影響を受けない自己発光を足す。
    float3 litColor = ApplyDirectionalLight(surfaceColor.rgb, input.WorldNormal);
    return float4(
        saturate(litColor + MaterialEmission.rgb),
        saturate(surfaceColor.a));
}
