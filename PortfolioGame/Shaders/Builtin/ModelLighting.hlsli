// Rendererがb4へ設定する平行光源。C++側のLIGHT構造体と同じ並びで宣言する。
cbuffer LightBuffer : register(b4)
{
    bool LightEnable;
    bool3 LightDummy;
    float4 LightDirection;
    float4 LightDiffuse;
    float4 LightAmbient;
}

// Rendererがb6へ設定する、平行光源の影の値。C++側のShadowConstantsと同じ並びで宣言する。
cbuffer ShadowBuffer : register(b6)
{
    matrix ShadowViewProjection; // ワールドの位置を、光から見た画面の位置へ直す行列
    float ShadowEnable;          // 1なら影を付ける
    float ShadowStrength;        // 影の濃さ（0〜1）
    float ShadowTexelSize;       // シャドウマップ1画素の幅（UVで）
    float ShadowDepthBias;       // 自分の面を自分の影にしないための、距離の余裕
    float ShadowNormalOffset;    // 比べる位置を、面の外向きへずらす距離
    float3 ShadowPadding;
}

// シャドウマップ（光から見た距離）と、比較用のサンプラー。
Texture2D ShadowMap : register(t1);
SamplerComparisonState ShadowSampler : register(s1);

// その位置に平行光源の光が届く割合（1で全部届く、0で影の中）。
// 光から見た位置を求め、その距離がシャドウマップの距離より遠ければ、手前に何かがあるので影。
// 輪郭のギザギザを和らげるため、周り3×3か所で比べて平均する。
float GetShadowVisibility(float3 worldPosition, float3 worldNormal)
{
    if (ShadowEnable == 0.0f)
    {
        return 1.0f;
    }

    // 面を少し外へ浮かせた位置で比べる（斜めから光が当たる面が、自分の影で縞にならないように）。
    float4 lightPosition = mul(float4(worldPosition + worldNormal * ShadowNormalOffset, 1.0f), ShadowViewProjection);
    float3 projected = lightPosition.xyz / lightPosition.w;
    float2 uv = float2(projected.x * 0.5f + 0.5f, -projected.y * 0.5f + 0.5f);
    // シャドウマップの外は、影を落とす範囲の外。影にしない。
    if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f || projected.z > 1.0f)
    {
        return 1.0f;
    }

    float compareDepth = projected.z - ShadowDepthBias;
    float visibility = 0.0f;
    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            visibility += ShadowMap.SampleCmpLevelZero(
                ShadowSampler, uv + float2(x, y) * ShadowTexelSize, compareDepth);
        }
    }
    visibility /= 9.0f;
    return lerp(1.0f, visibility, ShadowStrength);
}

// Rendererがb7へ設定する、場所ごとの明かり（点光源・スポットライト）。C++側のLocalLightConstantsと同じ並びで宣言する。
#define MAX_LOCAL_LIGHTS 32
struct LocalLight
{
    float4 PositionRange;     // xyz: 位置、w: 届く距離
    float4 Color;             // rgb: 色 × 明るさ
    float4 DirectionCosOuter; // xyz: 照らす向き（スポット）、w: 縁の角度のcos
    float4 Params;            // x: ぼかしが始まる角度のcos、y: 1ならスポット・0なら点光源
};
cbuffer LocalLightBuffer : register(b7)
{
    int LocalLightCount;
    int3 LocalLightPadding;
    LocalLight LocalLights[MAX_LOCAL_LIGHTS];
}

// 場所ごとの明かりが、その位置の面へ足す明るさ（色つき）の合計。影は見ない（壁の向こうも照らす）。
float3 GetLocalLighting(float3 worldPosition, float3 normal)
{
    float3 total = float3(0.0f, 0.0f, 0.0f);
    for (int index = 0; index < LocalLightCount; ++index)
    {
        LocalLight light = LocalLights[index];
        float3 toLight = light.PositionRange.xyz - worldPosition;
        float distance = length(toLight);
        float range = light.PositionRange.w;
        if (distance >= range || distance <= 0.0001f)
        {
            continue;
        }
        toLight /= distance;
        float facing = saturate(dot(normal, toLight));
        if (facing <= 0.0f)
        {
            continue;
        }
        // 距離で弱める：近くではほぼそのまま、届く距離でちょうど0になる、なだらかな曲線。
        float falloff = saturate(1.0f - (distance * distance) / (range * range));
        falloff *= falloff;
        // スポットは、照らす向きからの角度で絞る（ぼかしが始まる角度から縁までで、なだらかに0へ）。
        float cone = 1.0f;
        if (light.Params.y > 0.5f)
        {
            float cosAngle = dot(-toLight, light.DirectionCosOuter.xyz);
            cone = smoothstep(light.DirectionCosOuter.w, light.Params.x, cosAngle);
        }
        total += light.Color.rgb * (facing * falloff * cone);
    }
    return total;
}

// 面の向きで明暗を付け、影の中では平行光源の光を弱め（環境光は残る）、場所ごとの明かりを足す。
// 無効時は素材色をそのまま返し、Unlitと同じ見た目に戻す。
// 自己発光や演出の縁は光の影響を受けないよう、呼び出し側でこの後に足す。
float3 ApplyLighting(float3 color, float3 worldNormal, float3 worldPosition)
{
    if (!LightEnable)
    {
        return color;
    }

    float3 normal = normalize(worldNormal);
    float3 toLight = -normalize(LightDirection.xyz);
    float diffuse = saturate(dot(normal, toLight));
    // 光に背を向けた面は、もともと光が当たらないので、シャドウマップを読まない。
    if (diffuse > 0.0f)
    {
        diffuse *= GetShadowVisibility(worldPosition, normal);
    }
    return color * (LightAmbient.rgb + LightDiffuse.rgb * diffuse + GetLocalLighting(worldPosition, normal));
}
