#include "ColorSpace.hlsli"
#include "ShaderSlots.hlsli"

// Engine内蔵の粒子描画。Centerはワールド座標、CornerとSizeはビュー空間で適用する。
cbuffer ViewBuffer : register(CB_SLOT(CB_SLOT_VIEW))
{
    matrix ViewMatrix;
}

cbuffer ProjectionBuffer : register(CB_SLOT(CB_SLOT_PROJECTION))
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
    // Corner.y（-0.5〜0.5）で帯の端から端まで、Corner.x で太さの向きへ広げる。両端は太さの半分だけ丸く張り出す。
    float3 viewAxis = mul(float4(input.Axis, 0.0f), ViewMatrix).xyz;
    viewPosition.xyz += viewAxis * (input.Corner.y * 2.0f);
    // 伸ばす向き（along）と、太さの向き（side）を作る。伸ばさない板は、上向きと右向き（今までの四角）。
    float3 along = float3(0.0f, 1.0f, 0.0f);
    float3 side = float3(1.0f, 0.0f, 0.0f);
    float axisLength = length(viewAxis);
    if (axisLength > 1.0e-4f)
    {
        along = viewAxis / axisLength;
        // 太さの向きは、伸ばす向きと、カメラからその頂点を見る向きの両方に直交させる。ビュー空間のxyだけで決めると、
        // 奥行きの向きへ伸びる帯（カメラの方へ飛んで来る弾の筋など）で、画面の上の帯の向きと直交せず、細く見えたり消えたりする。
        // この向きは、帯の両端で同じになる（端の位置は、伸ばす向きに沿って動いただけなので）。
        float3 across = cross(along, viewPosition.xyz);
        float acrossLength = length(across);
        // 帯をほぼ端から（真正面に）見ている時は、向きが決まらないので、画面の右向きのままにする。
        if (acrossLength > 1.0e-3f * max(length(viewPosition.xyz), 1.0f))
        {
            side = across / acrossLength;
        }
    }
    viewPosition.xyz += (side * input.Corner.x + along * input.Corner.y) * input.Size;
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
