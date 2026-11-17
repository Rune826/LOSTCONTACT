#include "ColorSpace.hlsli"

// Engine内蔵の粒子描画。Centerはワールド座標、CornerとSizeはビュー空間で適用する。
cbuffer ViewBuffer : register(b1)
{
    matrix ViewMatrix;
}

cbuffer ProjectionBuffer : register(b2)
{
    matrix ProjectionMatrix;
}

Texture2D DiffuseTexture : register(t0);
SamplerState TextureSampler : register(s0);

struct VSInput
{
    float3 Center : POSITION;
    float2 Corner : TEXCOORD0;
    float2 TexCoord : TEXCOORD1;
    float4 Color : COLOR0;
    float Size : TEXCOORD2;
};

struct VSOutput
{
    float4 Position : SV_POSITION;
    float2 TexCoord : TEXCOORD0;
    float4 Color : COLOR0;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    float4 viewPosition = mul(float4(input.Center, 1.0f), ViewMatrix);
    viewPosition.xy += input.Corner * input.Size;
    output.Position = mul(viewPosition, ProjectionMatrix);
    output.TexCoord = input.TexCoord;
    output.Color = input.Color;
    return output;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
    // Texture色と粒子ごとの色・Alphaを乗算して、選択中のBlend Stateへ渡す。
    // 粒子の色はsRGBで決めてあるので、HDRの画像へ書く前にリニアへ直す。
    return DiffuseTexture.Sample(TextureSampler, input.TexCoord) * SrgbToLinear(input.Color);
}
