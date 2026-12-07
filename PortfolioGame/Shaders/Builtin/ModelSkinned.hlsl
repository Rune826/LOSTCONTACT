// 骨で動かすモデル（スキンメッシュ）の描画。頂点シェーダーで、頂点を最大4本の骨の行列で動かしてから描く。
// 定数バッファと色の決め方はModelLit.hlslと同じ。ボーン行列の箱だけが増える（番号は ShaderSlots.hlsli）。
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
    // ModelLitと同じ定数バッファ配置。ここでは使わない。
    float2 EffectHeightBounds;
    float4 EffectParameters;
    // x=金属、y=粗さ、z=法線の画像の強さ、w=遮蔽の画像の強さ。
    float4 MaterialSurface;
}

// Renderer::SetBoneMatricesが送る、骨ごとのスキン行列（頂点をバインド姿勢の骨の座標へ移してから、今の姿勢の骨で戻す）。
// 数はC++側のRenderer::MaxBoneMatricesと一致させる。
#define MAX_BONE_MATRICES 128
cbuffer BoneBuffer : register(CB_SLOT(CB_SLOT_BONE))
{
    matrix BoneMatrices[MAX_BONE_MATRICES];
}

Texture2D DiffuseTexture : register(t0);
SamplerState TextureSampler : register(s0);

struct VSInput
{
    // SkinnedModelResource::SkinnedVertexと同じ並び。
    float3 Position : POSITION;
    float3 Normal : NORMAL;
    float2 TexCoord : TEXCOORD0;
    float4 Tangent : TANGENT;
    uint4 BoneIndices : BLENDINDICES;
    float4 BoneWeights : BLENDWEIGHT;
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

    // 骨ごとに動かした結果を、重みで足し合わせる（重みの合計は1）。重み0の骨は足しても変わらない。
    float4 localPosition = float4(input.Position, 1.0f);
    float4 localNormal = float4(input.Normal, 0.0f);
    float4 skinnedPosition = float4(0.0f, 0.0f, 0.0f, 0.0f);
    float3 skinnedNormal = float3(0.0f, 0.0f, 0.0f);
    float3 skinnedTangent = float3(0.0f, 0.0f, 0.0f);
    for (int i = 0; i < 4; ++i)
    {
        matrix bone = BoneMatrices[input.BoneIndices[i]];
        skinnedPosition += mul(localPosition, bone) * input.BoneWeights[i];
        skinnedNormal += mul(localNormal, bone).xyz * input.BoneWeights[i];
        skinnedTangent += mul(float4(input.Tangent.xyz, 0.0f), bone).xyz * input.BoneWeights[i];
    }
    skinnedPosition.w = 1.0f;

    // 骨で動かした後は、静的モデルと同じくワールド、ビュー、画面座標の順で変換する。
    float4 position = mul(skinnedPosition, WorldMatrix);
    output.WorldPosition = position.xyz;
    position = mul(position, ViewMatrix);
    output.Position = mul(position, ProjectionMatrix);
    output.TexCoord = input.TexCoord;
    // 骨の行列は回転と一様な拡大だけなので、法線も同じ行列で回して正規化すれば向きが保たれる。
    output.WorldNormal = normalize(mul(float4(skinnedNormal, 0.0f), WorldMatrix).xyz);
    output.WorldTangent = float4(normalize(mul(float4(skinnedTangent, 0.0f), WorldMatrix).xyz), input.Tangent.w);
    return output;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
    // 材質の色はsRGBで決めてあるのでリニアへ直す。画像はsRGBの形式で読んであり、読む時にGPUがリニアへ直す。
    float4 surfaceColor = SrgbToLinear(MaterialDiffuse);
    if (MaterialTextureEnable & MATERIAL_TEXTURE_DIFFUSE)
    {
        surfaceColor *= DiffuseTexture.Sample(TextureSampler, input.TexCoord);
    }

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
