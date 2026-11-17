#include "ColorSpace.hlsli"

// Rendererがb4へ設定する平行光源。光の強さ（Diffuse・Ambient）は、リニアの倍率。C++側のLIGHT構造体と同じ並びで宣言する。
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
    float ShadowFilterTaps;      // 影の縁をならすために比べる数（1・4・9。描画設定）
    float ShadowFilterFadeDistance; // カメラからこれより遠い画素は1か所だけ比べる（0なら減らさない。描画設定）
    float LocalShadowTexelSize;  // 明かりごとの影の地図1画素の幅（UVで）
    float LocalShadowFilterTaps; // 明かりごとの影で、縁をならすために比べる数（1・4。描画設定）
    float3 ShadowCameraPosition; // カメラの位置（遠い画素のならしを減らすために、距離を測る）
}

// 影の縁をならすために、1辺に並べて比べる数（1・2・3）。比べる数（1・4・9）から決める。
// カメラから遠い画素は、描画設定の距離を超えたら1か所だけにする（遠くでは、ならした差がほとんど見えない）。
int GetShadowFilterSide(float taps, float3 worldPosition)
{
    if (ShadowFilterFadeDistance > 0.0f && distance(worldPosition, ShadowCameraPosition) > ShadowFilterFadeDistance)
    {
        return 1;
    }
    return taps >= 8.5f ? 3 : (taps >= 3.5f ? 2 : 1);
}

// シャドウマップ（光から見た距離）と、比較用のサンプラー。
Texture2D ShadowMap : register(t1);
SamplerComparisonState ShadowSampler : register(s1);

// その位置に平行光源の光が届く割合（1で全部届く、0で影の中）。
// 光から見た位置を求め、その距離がシャドウマップの距離より遠ければ、手前に何かがあるので影。
// 輪郭のギザギザを和らげるため、周りの何か所か（描画設定。初期値は3×3）で比べて平均する。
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
    // 1辺に並べる数が3なら、ずらす量は -1・0・+1 画素、2なら ±0.5 画素、1ならずらさない。
    int side = GetShadowFilterSide(ShadowFilterTaps, worldPosition);
    float center = (side - 1) * 0.5f;
    float visibility = 0.0f;
    for (int y = 0; y < side; ++y)
    {
        for (int x = 0; x < side; ++x)
        {
            visibility += ShadowMap.SampleCmpLevelZero(
                ShadowSampler, uv + (float2(x, y) - center) * ShadowTexelSize, compareDepth);
        }
    }
    visibility /= (float) (side * side);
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
    matrix ShadowViewProjection; // ワールドの位置を、この明かりから見た画面の位置へ直す行列
    float4 ShadowParams;      // x: 影の地図の番号（負なら影なし）、y・z: 影を描いた時の近い面・遠い面の距離
};
cbuffer LocalLightBuffer : register(b7)
{
    int LocalLightCount;
    int3 LocalLightPadding;
    LocalLight LocalLights[MAX_LOCAL_LIGHTS];
}

// Rendererがb8へ設定する、今描いている物へ光が届く明かりの番号。C++側のObjectLightConstantsと同じ並びで宣言する。
// 数が負の時は、送った全部の明かりを調べる。
cbuffer ObjectLightBuffer : register(b8)
{
    int ObjectLightCount;
    int3 ObjectLightPadding;
    int4 ObjectLightIndices[2];
}

// 明かりごとの影の地図（明かり1つにつき1層）。比較用のサンプラーは、平行光源の影と同じ物（s1）を使う。
// 地図1画素の幅と、縁をならす数は、平行光源の影と同じ定数バッファ（b6）から読む。
Texture2DArray LocalShadowMaps : register(t2);
// 自分の面を自分の影にしないための余裕（ワールド単位）。面の外向きへずらす距離と、比べる距離から引く量。
#define LOCAL_SHADOW_NORMAL_OFFSET 1.5f
#define LOCAL_SHADOW_DEPTH_BIAS 1.5f

// その位置に、この明かりの光が届く割合（1で全部届く、0で影の中）。
// 明かりから見た位置を求め、その距離が影の地図の距離より遠ければ、手前に壁や物があるので影。周り4か所で比べてならす。
float GetLocalShadowVisibility(LocalLight light, float3 worldPosition, float3 normal)
{
    if (light.ShadowParams.x < 0.0f)
    {
        return 1.0f;
    }
    float4 lightPosition = mul(float4(worldPosition + normal * LOCAL_SHADOW_NORMAL_OFFSET, 1.0f), light.ShadowViewProjection);
    // 明かりの後ろ側は、照らす範囲の外。
    if (lightPosition.w <= 0.0f)
    {
        return 1.0f;
    }
    float3 projected = lightPosition.xyz / lightPosition.w;
    float2 uv = float2(projected.x * 0.5f + 0.5f, -projected.y * 0.5f + 0.5f);
    if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f || projected.z > 1.0f)
    {
        return 1.0f;
    }
    // 遠近のある投影では、同じ距離の差でも、遠くほど深度の値の差が小さくなる。ワールド単位の余裕を、その場所の深度の値へ直す。
    float nearDistance = light.ShadowParams.y;
    float farDistance = light.ShadowParams.z;
    float bias = LOCAL_SHADOW_DEPTH_BIAS * nearDistance * farDistance /
        ((farDistance - nearDistance) * lightPosition.w * lightPosition.w);
    float compareDepth = projected.z - bias;
    // 1辺に並べる数が2なら、ずらす量は ±0.5 画素、1ならずらさない（地図の大きさと数は、描画設定）。
    int side = min(GetShadowFilterSide(LocalShadowFilterTaps, worldPosition), 2);
    float center = (side - 1) * 0.5f;
    float visibility = 0.0f;
    for (int y = 0; y < side; ++y)
    {
        for (int x = 0; x < side; ++x)
        {
            float2 offset = (float2(x, y) - center) * LocalShadowTexelSize;
            visibility += LocalShadowMaps.SampleCmpLevelZero(
                ShadowSampler, float3(uv + offset, light.ShadowParams.x), compareDepth);
        }
    }
    return visibility / (float) (side * side);
}

// 場所ごとの明かりが、その位置の面へ足す明るさ（色つき）の合計。影を落とす明かりは、壁や物の向こうを照らさない。
float3 GetLocalLighting(float3 worldPosition, float3 normal)
{
    float3 total = float3(0.0f, 0.0f, 0.0f);
    // 今描いている物へ光が届く明かりだけを調べる（Rendererが物ごとに選んで渡す）。選んでいない時は、全部を調べる。
    int count = ObjectLightCount < 0 ? LocalLightCount : ObjectLightCount;
    for (int entry = 0; entry < count; ++entry)
    {
        int index = ObjectLightCount < 0 ? entry : ObjectLightIndices[entry >> 2][entry & 3];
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
        float strength = facing * falloff * cone;
        if (strength <= 0.0f)
        {
            continue;
        }
        total += light.Color.rgb * (strength * GetLocalShadowVisibility(light, worldPosition, normal));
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
