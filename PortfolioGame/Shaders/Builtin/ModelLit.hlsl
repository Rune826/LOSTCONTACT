// Rendererが設定する行列・材質・平行光源。register番号は ShaderSlots.hlsli の番号表で決める（C++側も同じ表を読む）。
#include "ModelLighting.hlsli"

cbuffer WorldBuffer : register(CB_SLOT(CB_SLOT_WORLD))
{
    matrix WorldMatrix;
}

cbuffer ViewBuffer : register(CB_SLOT(CB_SLOT_VIEW))
{
    matrix ViewMatrix;
}

cbuffer ProjectionBuffer : register(CB_SLOT(CB_SLOT_PROJECTION))
{
    matrix ProjectionMatrix;
}

cbuffer MaterialBuffer : register(CB_SLOT(CB_SLOT_MATERIAL))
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
    // x=金属、y=粗さ、z=法線の画像の強さ、w=遮蔽の画像の強さ。
    float4 MaterialSurface;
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
    // xyz: 画像の横（U）が増える向き、w: 縦（V）の向き（法線×接線と同じなら1、逆なら-1）。
    float4 Tangent : TANGENT;
};

struct VSOutput
{
    float4 Position : SV_POSITION;
    float2 TexCoord : TEXCOORD0;
    float3 WorldNormal : TEXCOORD1;
    // 影の判定に使う、ワールドでの位置。
    float3 WorldPosition : TEXCOORD2;
    // 法線の画像を使うための、ワールドでの接線（wはそのまま）。
    float4 WorldTangent : TEXCOORD3;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;

    // モデルの頂点をワールド、ビュー、画面座標の順で変換する。
    float4 position = mul(float4(input.Position, 1.0f), WorldMatrix);
    output.WorldPosition = position.xyz;
    position = mul(position, ViewMatrix);
    output.Position = mul(position, ProjectionMatrix);
    output.TexCoord = input.TexCoord;
    // 部屋の部材は軸に沿った箱なので、XYZで違うScaleでもnormalizeだけで向きが保たれる。
    output.WorldNormal = normalize(mul(float4(input.Normal, 0.0f), WorldMatrix).xyz);
    output.WorldTangent = float4(normalize(mul(float4(input.Tangent.xyz, 0.0f), WorldMatrix).xyz), input.Tangent.w);
    return output;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
	// Textureが無いMeshでも描けるよう、Material色を基準に必要な場合だけ画像色を掛ける。
    // 材質の色はsRGBで決めてあるのでリニアへ直す。画像はsRGBの形式で読んであり、読む時にGPUがリニアへ直す。
    float4 surfaceColor = SrgbToLinear(MaterialDiffuse);
    if (MaterialTextureEnable & MATERIAL_TEXTURE_DIFFUSE)
    {
        surfaceColor *= DiffuseTexture.Sample(TextureSampler, input.TexCoord);
    }

    // 光を計算してから、光の影響を受けない自己発光を足す。
    // 金属・粗さ（材質のSurfaceのx・y）を合わせて、物理ベースの式で光を計算する。
    // 法線・ORMの画像があれば、面の向きと金属・粗さ・遮蔽に使う。
    SurfaceData surface = MakeSurface(
        surfaceColor.rgb, MaterialSurface, MaterialTextureEnable, input.TexCoord, TextureSampler,
        input.WorldNormal, input.WorldTangent, input.WorldPosition);
    // 画面の奥行きから求めた遮蔽（SSAO）を、材質の遮蔽に掛ける。遮蔽は環境光だけに効く（直接光と自己発光は暗くならない）。
    float screenOcclusion = GetScreenOcclusion(input.Position.xy);
    if (IsScreenOcclusionView())
    {
        return float4(screenOcclusion, screenOcclusion, screenOcclusion, 1.0f);
    }
    surface.Occlusion *= screenOcclusion;
    float3 litColor = ApplyLighting(surface);
    // HDRの画像へ書くので、明るさは1で頭打ちにしない（画面に収めるのはトーンマップ）。極端な値だけを止める（ClampHdr）。
    return float4(
        ClampHdr(litColor + GetEmission(MaterialEmission.rgb, MaterialTextureEnable, input.TexCoord, TextureSampler)),
        saturate(surfaceColor.a));
}
