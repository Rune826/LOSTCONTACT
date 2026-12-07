#include "ColorSpace.hlsli"
#include "ShaderSlots.hlsli"

// Rendererが設定する平行光源（CB_SLOT_LIGHT）。光の強さ（Diffuse・Ambient）は、リニアの倍率。C++側のLIGHT構造体と同じ並びで宣言する。
cbuffer LightBuffer : register(CB_SLOT(CB_SLOT_LIGHT))
{
    bool LightEnable;
    bool3 LightDummy;
    float4 LightDirection;
    float4 LightDiffuse;
    float4 LightAmbient;       // 環境光（上から来る分）
    float4 LightAmbientGround; // 環境光（下から来る分）
}

// Rendererが設定する、平行光源の影の値（CB_SLOT_SHADOW）。C++側のShadowConstantsと同じ並びで宣言する。
cbuffer ShadowBuffer : register(CB_SLOT(CB_SLOT_SHADOW))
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

// Rendererが設定する（CB_SLOT_LOCAL_LIGHT）、場所ごとの明かり（点光源・スポットライト）。C++側のLocalLightConstantsと同じ並びで宣言する。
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
cbuffer LocalLightBuffer : register(CB_SLOT(CB_SLOT_LOCAL_LIGHT))
{
    int LocalLightCount;
    int3 LocalLightPadding;
    LocalLight LocalLights[MAX_LOCAL_LIGHTS];
}

// Rendererが物を描くたびに1回送る、物ごとの値（CB_SLOT_OBJECT）。C++側のObjectConstantsと同じ並びで宣言する。
// 頂点シェーダーがワールド行列を、ピクセルシェーダーが届く明かりの番号と補助光を読む。
// 明かりの数が負の時は、送った全部の明かりを調べる。
// 後ろの2つは、この物だけを照らす補助光（影なしの平行光。床や壁には0が送られる）。
cbuffer ObjectBuffer : register(CB_SLOT(CB_SLOT_OBJECT))
{
    matrix WorldMatrix;
    int ObjectLightCount;
    int3 ObjectLightPadding;
    int4 ObjectLightIndices[2];
    float4 ObjectFillDirection; // xyz: 面から光への向き（正規化済み）
    float4 ObjectFillRadiance;  // rgb: 色 × 明るさ（0なら照らさない）
}

// 明かりごとの影の地図（明かり1つにつき1層）。比較用のサンプラーは、平行光源の影と同じ物（s1）を使う。
// 地図1画素の幅と、縁をならす数は、平行光源の影と同じ定数バッファ（CB_SLOT_SHADOW）から読む。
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

// --- 画面の奥行きから求めた環境光の遮蔽（SSAO。AmbientOcclusionRenderer） ---

// 不透明な物を描く前に、カメラから見た深度だけを先に描き、そこから「角・継ぎ目・物の根元」を見つけた画像。
// 1：遮られていない、0 に近いほど遮られている。環境光（上下2色と反射のプローブ）だけに掛ける。
cbuffer ScreenOcclusionBuffer : register(CB_SLOT(CB_SLOT_SCREEN_OCCLUSION))
{
    float ScreenOcclusionEnabled; // 1：t8 を読む。0：使わない（半透明の物・反射のプローブを撮る時・用意できなかった時）。
                                  // 2：t8 を読み、光の計算の代わりに遮蔽の値だけを描く（調整用）
    float3 ScreenOcclusionPadding;
}
Texture2D<float> ScreenOcclusionMap : register(t8);

// 画素の位置（SV_Position の xy）の遮蔽。画像は画面と同じ大きさなので、同じ画素をそのまま読む。
float GetScreenOcclusion(float2 pixelPosition)
{
    if (ScreenOcclusionEnabled < 0.5f)
    {
        return 1.0f;
    }
    return ScreenOcclusionMap.Load(int3(pixelPosition, 0));
}

// 遮蔽の値だけを描く切り替えが入っているか（調整用。起動引数 --aoview・エディタの描画設定）。
bool IsScreenOcclusionView()
{
    return ScreenOcclusionEnabled > 1.5f;
}

// --- 物理ベースの光の計算（Cook-Torrance。金属・粗さの表し方） ---

// Rendererが設定する（CB_SLOT_CAMERA）、このフレームのカメラ。C++側のCameraConstantsと同じ並び（トーンマップも同じ物を読む）。
cbuffer CameraBuffer : register(CB_SLOT(CB_SLOT_CAMERA))
{
    float3 CameraPosition; // カメラの位置（ワールド）。反射の向きを求めるのに使う
    float CameraExposure;  // 露出（トーンマップだけが使う）
}

#define PBR_PI 3.14159265f
// 粗さの下限。0に近いと光の点が1画素より小さくなり、ちらつく。
#define PBR_MIN_ROUGHNESS 0.045f
// 非金属の、正面から見た時の反射の強さ（ほとんどの非金属は約4%）。
#define PBR_DIELECTRIC_F0 0.04f

// 光の計算に使う、画素1つぶんの面の性質。
struct SurfaceData
{
    float3 Albedo;        // 面の色（リニア）。非金属では拡散の色、金属では反射の色
    float Metallic;       // 0で非金属、1で金属
    float Roughness;      // 0で鏡、1でざらざら（見た目の粗さ。計算では2乗して使う）。周りの光（環境光と映り込み）に使う
    float LightRoughness; // 照明の光（平行光源・場所ごとの明かり）に使う粗さ。Roughnessを、ちらつき対策で上げた物
                          // （→ FilterRoughnessByNormal）。映り込みには使わない（ぼけた段を読んで、映り込みがにじむため）
    float Occlusion;      // 光の届きにくさ（1で届く。環境光だけに掛ける）
    float3 Normal;        // 光の計算に使う法線（正規化済み）
    float3 GeometryNormal; // 頂点から補間した面の法線（影の地図と比べる位置をずらすのに使う）
    float3 ViewDirection; // 面からカメラへの向き（正規化済み）
    float3 Position;      // ワールドでの位置
};

// 法線の向きの分布（GGX / Trowbridge-Reitz）。粗いほど、反射の点が広く弱くなる。
float DistributionGgx(float nh, float alpha)
{
    float alpha2 = alpha * alpha;
    float d = nh * nh * (alpha2 - 1.0f) + 1.0f;
    return alpha2 / (PBR_PI * d * d);
}

// 面の細かな凹凸が、光と視線をさえぎる割合（高さ相関のSmith。4・N·L・N·Vで割る分を含む）。
float VisibilitySmithGgx(float nv, float nl, float alpha)
{
    float alpha2 = alpha * alpha;
    float viewTerm = nl * sqrt(nv * nv * (1.0f - alpha2) + alpha2);
    float lightTerm = nv * sqrt(nl * nl * (1.0f - alpha2) + alpha2);
    return 0.5f / max(viewTerm + lightTerm, 1.0e-5f);
}

// 見る角度で反射が強くなる割合（Schlickの近似）。
float3 FresnelSchlick(float3 f0, float cosine)
{
    float t = 1.0f - saturate(cosine);
    float t2 = t * t;
    return f0 + (1.0f - f0) * (t2 * t2 * t);
}

// 正面から見た時の反射の色。非金属は4%の白、金属は面の色そのもの。
float3 GetSpecularColor(SurfaceData surface)
{
    return lerp(PBR_DIELECTRIC_F0.xxx, surface.Albedo, surface.Metallic);
}

// 1つの光（向きtoLight、強さradiance）が、面からカメラへ返す明るさ。
// 拡散は今までの光の強さの約束（面の色 × N·L × 強さ。1/πを掛けない）にそろえるため、式全体にπを掛ける。
float3 EvaluateLight(SurfaceData surface, float3 toLight, float3 radiance)
{
    float nl = saturate(dot(surface.Normal, toLight));
    if (nl <= 0.0f)
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    float3 halfVector = normalize(toLight + surface.ViewDirection);
    float nv = max(dot(surface.Normal, surface.ViewDirection), 1.0e-4f);
    float nh = saturate(dot(surface.Normal, halfVector));
    float vh = saturate(dot(surface.ViewDirection, halfVector));
    // 照明の光は、ちらつき対策で上げた粗さで計算する（細い光の筋が、画素ごとに点いたり消えたりしないように）。
    float roughness = max(surface.LightRoughness, PBR_MIN_ROUGHNESS);
    float alpha = roughness * roughness;

    float3 fresnel = FresnelSchlick(GetSpecularColor(surface), vh);
    float3 specular = DistributionGgx(nh, alpha) * VisibilitySmithGgx(nv, nl, alpha) * fresnel;
    // 反射した分は拡散に回らない。金属は拡散しない。
    float3 diffuse = (1.0f - fresnel) * (1.0f - surface.Metallic) * surface.Albedo / PBR_PI;
    return (diffuse + specular) * radiance * (nl * PBR_PI);
}

// 周りから一様に来る光（環境光）の反射の割合の近似（Karis 2014, Mobile）。前もって計算した表の代わりの式。
float3 EnvironmentBrdfApprox(float3 f0, float roughness, float nv)
{
    const float4 c0 = float4(-1.0f, -0.0275f, -0.572f, 0.022f);
    const float4 c1 = float4(1.0f, 0.0425f, 1.04f, -0.04f);
    float4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28f * nv)) * r.x + r.y;
    float2 ab = float2(-1.04f, 1.04f) * a004 + r.zw;
    return f0 * ab.x + ab.y;
}

// --- 反射のプローブ（IBL）。ReflectionProbeRenderer が撮って渡す ---
// 1つのプローブ。C++の ReflectionProbeRenderer::ProbeData と同じ並び。
#define MAX_REFLECTION_PROBES 16
struct ReflectionProbe
{
    float4 CenterIntensity; // xyz: 撮った位置（箱の中心）、w: 明るさの倍率
    float4 ExtentsBlend;    // xyz: 箱の半分の大きさ、w: 箱の縁で混ぜる幅
    float4 Params;          // x: 配列の中の番号
};
cbuffer ProbeBuffer : register(CB_SLOT(CB_SLOT_PROBE))
{
    int ProbeCount;
    float ProbeMaxMip; // 一番ぼけた段（粗さ1）の番号
    float2 ProbePadding;
    ReflectionProbe Probes[MAX_REFLECTION_PROBES];
}
// 撮った景色。段 m に、粗さ m ÷ ProbeMaxMip でぼかした物が入っている。
TextureCubeArray ProbeMaps : register(t6);
SamplerState ProbeSampler : register(s2);

// その位置が、プローブの箱のどれだけ内側か（0：箱の外か縁、1：縁から混ぜる幅より内側）。
float GetProbeWeight(ReflectionProbe probe, float3 position)
{
    float3 inside = probe.ExtentsBlend.xyz - abs(position - probe.CenterIntensity.xyz);
    return saturate(min(inside.x, min(inside.y, inside.z)) / probe.ExtentsBlend.w);
}

// 映り込みの向きを、箱に合わせて直す。撮った位置から見た向きではなく、「この位置から direction へ進んで、箱の壁に当たった所」を
// 撮った位置から見た向きにする（部屋の壁に映った物が、正しい位置に見える。Box Projection）。
float3 ProjectToProbeBox(ReflectionProbe probe, float3 position, float3 direction)
{
    float3 boxMin = probe.CenterIntensity.xyz - probe.ExtentsBlend.xyz;
    float3 boxMax = probe.CenterIntensity.xyz + probe.ExtentsBlend.xyz;
    float3 toMax = (boxMax - position) / direction;
    float3 toMin = (boxMin - position) / direction;
    float3 farthest = max(toMax, toMin);
    float distance = min(farthest.x, min(farthest.y, farthest.z));
    return position + direction * distance - probe.CenterIntensity.xyz;
}

// 向き direction（正規化済み）から来る環境光の色。真上で上の色、真下で下の色、その間はなだらかに混ぜる。
float3 GetHemisphereAmbient(float3 direction)
{
    return lerp(LightAmbientGround.rgb, LightAmbient.rgb, direction.y * 0.5f + 0.5f);
}

// 場所ごとの明かりが、その面からカメラへ返す明るさの合計。影を落とす明かりは、壁や物の向こうを照らさない。
float3 GetLocalLighting(SurfaceData surface)
{
    float3 total = float3(0.0f, 0.0f, 0.0f);
    // 今描いている物へ光が届く明かりだけを調べる（Rendererが物ごとに選んで渡す）。選んでいない時は、全部を調べる。
    int count = ObjectLightCount < 0 ? LocalLightCount : ObjectLightCount;
    for (int entry = 0; entry < count; ++entry)
    {
        int index = ObjectLightCount < 0 ? entry : ObjectLightIndices[entry >> 2][entry & 3];
        LocalLight light = LocalLights[index];
        float3 toLight = light.PositionRange.xyz - surface.Position;
        float distance = length(toLight);
        float range = light.PositionRange.w;
        if (distance >= range || distance <= 0.0001f)
        {
            continue;
        }
        toLight /= distance;
        if (dot(surface.Normal, toLight) <= 0.0f)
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
        float strength = falloff * cone;
        if (strength <= 0.0f)
        {
            continue;
        }
        strength *= GetLocalShadowVisibility(light, surface.Position, surface.GeometryNormal);
        total += EvaluateLight(surface, toLight, light.Color.rgb * strength);
    }
    return total;
}

// 面からカメラへ返る明るさ：環境光（拡散と反射）＋平行光源（影の中では届かない）＋場所ごとの明かり。
// 無効時は面の色をそのまま返し、Unlitと同じ見た目に戻す。
// 自己発光や演出の縁は光の影響を受けないよう、呼び出し側でこの後に足す。
float3 ApplyLighting(SurfaceData surface)
{
    if (!LightEnable)
    {
        return surface.Albedo;
    }

    // 環境光：拡散する分と、周りを映す分（反射の割合は近似式）。遮蔽の画像で、届きにくい所を暗くする。
    // 拡散する分は、面の向きから来る色。周りを映す分は、映る向き（視線を面で返した向き）から来る色。
    // 粗いほど映り込みがぼけて、面の向きの色に近づく。
    float nv = max(dot(surface.Normal, surface.ViewDirection), 1.0e-4f);
    float3 reflected = reflect(-surface.ViewDirection, surface.Normal);
    float3 diffuseAmbient = GetHemisphereAmbient(surface.Normal);
    float3 specularAmbient = lerp(GetHemisphereAmbient(reflected), diffuseAmbient, surface.Roughness * surface.Roughness);
    // 反射のプローブ：この位置を含む箱のプローブから、拡散（一番ぼけた段を面の向きで）と映り込み（粗さの段を映る向きで）を読む。
    // 箱の縁では重みが下がり、隣のプローブと混ざる。重みの合計が1に届かない分は、上下2色の環境光のまま。
    float3 probeDiffuse = float3(0.0f, 0.0f, 0.0f);
    float3 probeSpecular = float3(0.0f, 0.0f, 0.0f);
    float probeWeight = 0.0f;
    for (int index = 0; index < ProbeCount; ++index)
    {
        ReflectionProbe probe = Probes[index];
        float weight = GetProbeWeight(probe, surface.Position);
        if (weight <= 0.0f)
        {
            continue;
        }
        float slice = probe.Params.x;
        float intensity = probe.CenterIntensity.w;
        float3 direction = ProjectToProbeBox(probe, surface.Position, reflected);
        probeSpecular += weight * intensity *
            ProbeMaps.SampleLevel(ProbeSampler, float4(direction, slice), surface.Roughness * ProbeMaxMip).rgb;
        probeDiffuse += weight * intensity *
            ProbeMaps.SampleLevel(ProbeSampler, float4(surface.Normal, slice), ProbeMaxMip).rgb;
        probeWeight += weight;
    }
    if (probeWeight > 1.0f)
    {
        probeDiffuse /= probeWeight;
        probeSpecular /= probeWeight;
        probeWeight = 1.0f;
    }
    diffuseAmbient = probeDiffuse + diffuseAmbient * (1.0f - probeWeight);
    specularAmbient = probeSpecular + specularAmbient * (1.0f - probeWeight);
    float3 environmentSpecular = EnvironmentBrdfApprox(GetSpecularColor(surface), surface.Roughness, nv);
    float3 environmentDiffuse = surface.Albedo * (1.0f - surface.Metallic);
    float3 color = (diffuseAmbient * environmentDiffuse + specularAmbient * environmentSpecular) * surface.Occlusion;

    // 平行光源。光に背を向けた面は、もともと光が当たらないので、シャドウマップを読まない。
    float3 toLight = -normalize(LightDirection.xyz);
    if (dot(surface.Normal, toLight) > 0.0f)
    {
        float shadow = GetShadowVisibility(surface.Position, surface.GeometryNormal);
        color += EvaluateLight(surface, toLight, LightDiffuse.rgb * shadow);
    }
    // この物だけを照らす補助光（プレイヤーを暗い所でも見えるようにする）。影は落とさず、遮蔽も掛けない（直接光と同じ）。
    if (any(ObjectFillRadiance.rgb > 0.0f))
    {
        color += EvaluateLight(surface, ObjectFillDirection.xyz, ObjectFillRadiance.rgb);
    }
    return color + GetLocalLighting(surface);
}

// --- 材質の画像（色の画像 t0 に添える物） ---
// どの画像を貼ったかは、材質のTextureEnable（C++の MaterialData::Texture*Bit）のビットで分かる。
#define MATERIAL_TEXTURE_DIFFUSE 1
#define MATERIAL_TEXTURE_NORMAL 2
#define MATERIAL_TEXTURE_ORM 4
#define MATERIAL_TEXTURE_EMISSIVE 8
Texture2D NormalTexture : register(t3);   // 接線の空間の法線（OpenGL式：緑が画像の上向き）
Texture2D OrmTexture : register(t4);      // R 遮蔽・G 粗さ・B 金属
Texture2D EmissiveTexture : register(t5); // 発光の色（sRGBの形式。読むとリニア）

// 法線の画像の値（0〜1）を、ワールドの法線へ直す。strengthで凹凸の強さを変える（0で平ら）。
// 画像はOpenGL式（緑が上向き）。この形式では、V（縦）は画像の下へ向かって増える（読み込みでUVを上下に返している）ので、緑を逆にする。
// 使うのは赤と緑だけ。青（面から外向きの成分）は、長さが1になるよう作り直す。圧縮した法線の画像（BC5）は赤と緑しか持たないため
// （PNGのまま読んだ時も、同じ作り直しで同じ向きになる）。
float3 ApplyNormalMap(float3 normal, float4 tangent, float2 sampled, float strength)
{
    float3 tangentNormal;
    tangentNormal.xy = sampled * 2.0f - 1.0f;
    tangentNormal.z = sqrt(saturate(1.0f - dot(tangentNormal.xy, tangentNormal.xy)));
    tangentNormal.y = -tangentNormal.y;
    tangentNormal.xy *= strength;
    // 補間で法線と直角でなくなった接線を、直角に直す。
    float3 t = tangent.xyz - normal * dot(normal, tangent.xyz);
    if (dot(t, t) < 1.0e-8f)
    {
        return normal;
    }
    t = normalize(t);
    float3 b = cross(normal, t) * tangent.w;
    return normalize(t * tangentNormal.x + b * tangentNormal.y + normal * max(tangentNormal.z, 1.0e-3f));
}

// 形の丸みで光る所のちらつきを抑える（Geometric Specular Anti-Aliasing。Kaplanyan 2016、Tokuyoshi・Kaplanyan 2019）。
// 遠くの丸い柱や面取りの角では、光の筋が1画素より細くなり、画素の真ん中の1点だけで光を計算するので、カメラが少し動くたびに
// 筋に当たったり外れたりして、点いたり消えたりする（MSAA・FXAAでは直らない。どちらも光の計算は1画素に1回のまま）。
// 画面の隣の画素との法線の違い（ddx・ddy）から、1画素の中で面の向きがどれだけばらつくかを見積もり、その分だけ粗さを上げて、
// 光の筋を1画素に収まる太さへ広げる。平らな面や、近くで大きく見えている丸い物は、隣との違いが小さいので、ほぼ変わらない。
//   分散 = SPECULAR_AA_VARIANCE ×（|ddx 法線|² + |ddy 法線|²）、α = 粗さ²（GGXと同じ）、α'² = α² + min(2 × 分散, SPECULAR_AA_THRESHOLD)
// VARIANCE を上げると効きが強くなる（丸い物が、より早くつや消しっぽくなる）。THRESHOLD は、上げる量の上限（どんなに曲がっていても、
// ここまでしか粗くしない）。値は Filament の初期値と同じ。法線の画像の細かな凹凸は、変換ツールが ORM の縮小画像の粗さへ入れている（Toksvig）。
#define SPECULAR_AA_VARIANCE 0.15f
#define SPECULAR_AA_THRESHOLD 0.2f
float FilterRoughnessByNormal(float roughness, float3 normal)
{
    float3 dx = ddx(normal);
    float3 dy = ddy(normal);
    float variance = SPECULAR_AA_VARIANCE * (dot(dx, dx) + dot(dy, dy));
    float alpha = roughness * roughness;
    float alphaSquared = saturate(alpha * alpha + min(2.0f * variance, SPECULAR_AA_THRESHOLD));
    return sqrt(sqrt(alphaSquared));
}

// 頂点シェーダーから受け取った値と材質（色・金属・粗さ・画像）から、光の計算に使う面の性質を作る。
// surfaceParams は材質のSurface（x 金属・y 粗さ・z 法線の画像の強さ・w 遮蔽の画像の強さ）。ORMの画像があれば、金属・粗さに掛ける。
SurfaceData MakeSurface(float3 albedo, float4 surfaceParams, int textureFlags, float2 uv, SamplerState textureSampler,
    float3 worldNormal, float4 worldTangent, float3 worldPosition)
{
    SurfaceData surface;
    surface.Albedo = albedo;
    surface.Metallic = surfaceParams.x;
    surface.Roughness = surfaceParams.y;
    surface.Occlusion = 1.0f;
    surface.GeometryNormal = normalize(worldNormal);
    surface.Normal = surface.GeometryNormal;
    if (textureFlags & MATERIAL_TEXTURE_NORMAL)
    {
        surface.Normal = ApplyNormalMap(
            surface.GeometryNormal, worldTangent, NormalTexture.Sample(textureSampler, uv).rg, surfaceParams.z);
    }
    if (textureFlags & MATERIAL_TEXTURE_ORM)
    {
        float3 orm = OrmTexture.Sample(textureSampler, uv).rgb;
        surface.Occlusion = lerp(1.0f, orm.r, saturate(surfaceParams.w));
        surface.Roughness *= orm.g;
        surface.Metallic *= orm.b;
    }
    surface.Metallic = saturate(surface.Metallic);
    surface.Roughness = saturate(surface.Roughness);
    // ちらつき対策で上げた粗さは、照明の光にだけ使う（LightRoughness）。映り込みと環境光は、元の粗さのまま読む。
    // 上げた粗さを映り込みにも使うと、反射のプローブのぼけた段を読み、部屋の景色の映り込み全体がにじんでぼやけた。
    // ちらついていたのは、照明が当たった溝や段差の細い光の筋なので、照明の光だけで足りる。
    // 法線の画像を当てた後の向きで見る（形の丸みと、溝のような法線の画像の凹凸の両方に効く）。
    // 材質ごとの分岐（textureFlags）は定数バッファの値で、描く物ごとに全部の画素で同じなので、ddx・ddyは正しく求まる。
    surface.LightRoughness = FilterRoughnessByNormal(surface.Roughness, surface.Normal);
    surface.ViewDirection = normalize(CameraPosition - worldPosition);
    surface.Position = worldPosition;
    return surface;
}

// 光の影響を受けない発光（リニア）。材質の発光の色（sRGB）に、発光の画像があれば掛ける。
float3 GetEmission(float3 emissionColor, int textureFlags, float2 uv, SamplerState textureSampler)
{
    float3 emission = SrgbToLinear(emissionColor);
    if (textureFlags & MATERIAL_TEXTURE_EMISSIVE)
    {
        emission *= EmissiveTexture.Sample(textureSampler, uv).rgb;
    }
    return emission;
}
