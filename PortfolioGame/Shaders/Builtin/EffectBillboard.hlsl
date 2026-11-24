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
    float3 Axis : TEXCOORD3;      // 板を伸ばす向きと長さの半分（ワールド）。0なら四角い板
    float Intensity : TEXCOORD4;  // 色に掛ける明るさ
};

struct VSOutput
{
    float4 Position : SV_POSITION;
    float2 TexCoord : TEXCOORD0;
    float4 Color : COLOR0;
    float Intensity : TEXCOORD1;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    float4 viewPosition = mul(float4(input.Center, 1.0f), ViewMatrix);
    // 伸ばす向きを画面の上で見た向き（along）と、それに直交する向き（side）を作る。伸ばさない板は、上向きと右向き（今までの四角）。
    float3 viewAxis = mul(float4(input.Axis, 0.0f), ViewMatrix).xyz;
    float axisLength = length(viewAxis.xy);
    float2 along = axisLength > 1.0e-4f ? viewAxis.xy / axisLength : float2(0.0f, 1.0f);
    float2 side = float2(along.y, -along.x);
    // Corner.y（-0.5〜0.5）で帯の端から端まで、Corner.x で太さの向きへ広げる。両端は太さの半分だけ丸く張り出す。
    viewPosition.xyz += viewAxis * (input.Corner.y * 2.0f);
    viewPosition.xy += (side * input.Corner.x + along * input.Corner.y) * input.Size;
    output.Position = mul(viewPosition, ProjectionMatrix);
    output.TexCoord = input.TexCoord;
    output.Color = input.Color;
    output.Intensity = input.Intensity;
    return output;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
    // Texture色と粒子ごとの色・Alphaを乗算して、選択中のBlend Stateへ渡す。
    // 粒子の色はsRGBで決めてあるので、HDRの画像へ書く前にリニアへ直す。明るさは色だけに掛ける（不透明さは変えない）。
    float4 color = DiffuseTexture.Sample(TextureSampler, input.TexCoord) * SrgbToLinear(input.Color);
    color.rgb *= input.Intensity;
    return color;
}
