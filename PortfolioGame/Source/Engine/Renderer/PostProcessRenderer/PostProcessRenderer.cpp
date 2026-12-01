#include "PostProcessRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include "../GraphicsSettings/GraphicsSettings.h"
#include "../Renderer.h"
#include "../../Utility/Debug/Debug.h"

using Microsoft::WRL::ComPtr;

namespace Engine {
    namespace {
        // HLSLのScreenEffectBuffer(b11)と同じ並び。
        struct ScreenEffectConstants {
            float Damage;
            float Flash;
            float Desaturation;
            float Pulse;
            float Fade;
            float EdgeWidth;
            float OverlayWeight;
            float DirectionStrength;
            float DirectionX;
            float DirectionY;
            float Enabled;		// 1なら効果を掛ける。0なら何もしない（シェーダーは最初の分岐で抜ける）
            float OverlaySpread;
            float Tint;
            float EdgeStrength;
            float EdgeReach;
            float Padding;
        };
        static_assert(sizeof(ScreenEffectConstants) % 16 == 0, "定数バッファの大きさは16の倍数にします。");
        float Clamp01(float value) noexcept
        {
            return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.0f;
        }

        // トーンマップ（画面全体の三角形のシェーダー）。MSAAの画像は、標本ごとにトーンマップしてから平均する別のピクセルシェーダーで写す。
        ComPtr<ID3D11VertexShader> s_toneMapVertexShader;
        ComPtr<ID3D11PixelShader> s_toneMapPixelShader;
        ComPtr<ID3D11PixelShader> s_toneMapMultisamplePixelShader;
        // FXAA（トーンマップした後の画像の縁を見つけて、ぼかす）。
        ComPtr<ID3D11PixelShader> s_fxaaPixelShader;
        ComPtr<ID3D11SamplerState> s_postSampler;	// なめらかに読む・端で折り返さない（s3。FXAAが使う）
        // 画面全体へ掛ける効果（b11・t7・s4。トーンマップのシェーダーが読む）。重ねる画像が無い時は、1×1の透明な画像を付ける。
        ScreenEffect s_screenEffect;
        ComPtr<ID3D11Buffer> s_screenEffectBuffer;
        ComPtr<ID3D11SamplerState> s_screenEffectSampler;
        ComPtr<ID3D11ShaderResourceView> s_screenEffectTexture;
        ComPtr<ID3D11ShaderResourceView> s_screenEffectEmptyTexture;

        ID3D11Device* Device() noexcept { return Renderer::GetDevice(); }
        ID3D11DeviceContext* Context() noexcept { return Renderer::GetDeviceContext(); }

        bool CreateToneMapResources()
        {
            // 画面全体を覆う三角形を1枚描き、画素ごとにHDRの色を読んで、露出 → Hableの曲線（Uncharted 2）→ sRGB の順に直す。
            // 曲線は、ACESの近似式（Narkowicz 2015）より暗い所の締めが弱い物を選んだ。黒いスーツの主人公や、影の中の警備兵が
            // つぶれて黒い影絵にならないように（ACESでは、影の中の暗い色の物がほぼ黒になった。2026-11-17 に撮り比べて決めた）。
            // MSAAの画像（MULTISAMPLE）は、標本ごとにトーンマップしてから平均する。先に平均すると（ResolveSubresource）、
            // 明るい照明の前の縁は、平均した値もトーンマップで白へ飛び、ギザギザが残る。sRGBへ直すのは、平均した後。
            static const char source[] =
                "cbuffer CameraBuffer : register(b9) { float3 CameraPosition; float Exposure; }\n"
                "cbuffer ScreenEffectBuffer : register(b11) {\n"
                "    float EffectDamage; float EffectFlash; float EffectDesaturation; float EffectPulse;\n"
                "    float EffectFade; float EffectEdgeWidth; float EffectOverlayWeight; float EffectDirectionStrength;\n"
                "    float2 EffectDirection; float EffectEnabled; float EffectOverlaySpread;\n"
                "    float EffectTint; float EffectEdgeStrength; float EffectEdgeReach; float EffectPadding;\n"
                "}\n"
                "#if MULTISAMPLE\n"
                "Texture2DMS<float4> SceneColor : register(t0);\n"
                "#else\n"
                "Texture2D<float4> SceneColor : register(t0);\n"
                "#endif\n"
                "Texture2D<float4> EffectOverlay : register(t7);\n"
                "SamplerState EffectSampler : register(s4);\n"
                "float4 VS(uint id : SV_VertexID) : SV_Position {\n"
                "    float2 uv = float2((id << 1) & 2, id & 2);\n"
                "    return float4(uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);\n"
                "}\n"
                "float3 HableCurve(float3 x) {\n"
                "    const float A = 0.15f, B = 0.50f, C = 0.10f, D = 0.20f, E = 0.02f, F = 0.30f;\n"
                "    return ((x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F)) - E / F;\n"
                "}\n"
                "float3 ToneMap(float3 x) {\n"
                "    const float WhitePoint = 11.2f;\n"
                "    return saturate(HableCurve(x) / HableCurve(WhitePoint.xxx));\n"
                "}\n"
                "float3 LinearToSrgb(float3 c) {\n"
                "    float3 low = c * 12.92f;\n"
                "    float3 high = 1.055f * pow(max(c, 0.0f), 1.0f / 2.4f) - 0.055f;\n"
                "    return c <= 0.0031308f ? low : high;\n"
                "}\n"
                // 画面全体へ掛ける効果。colorは、明るさを画面に収めた後のリニアの色（0〜1）。uvは画面の左上が(0,0)。
                // 1. 縁の赤み：中央からの距離で決める。Damageが大きいほど、赤みの始まる所が中央へ寄る（どこまで寄るかはEdgeReach。小さければ、中央は最後まで元の絵のまま見える）。撃たれた向きの側は、さらに内側まで。
                // 2. 色あせと赤み：全体の色を、明るさだけへ寄せ、Tintの分だけ全体を赤へ寄せる。
                //    赤へ寄せるのは、緑と青を弱めて赤を少し足すだけ（色を掛ける）。明暗の差はそのまま残るので、物の形は見え続ける。
                // 3. 血：重ねる画像の透明度を「現れる順」として使う。濃い所（縁の大きな染み）から現れ、Damageが増えると薄い所（内側の飛沫）まで出る（どこまで出すかはOverlaySpread）。
                //    現れた所は、画像の透明度のまま重ねる（薄い所は、下の絵が透ける）。
                // 4. 赤い光：撃たれた瞬間、縁へ足す。中央にはほとんど足さない（撃たれている最中こそ、周りが見えなければ逃げられない）。
                // 5. 暗い赤：倒れた時、全体を明るさだけ残した暗い赤へ沈める。
                "float3 ApplyScreenEffect(float3 color, float2 uv) {\n"
                "    if (EffectEnabled <= 0.0f) { return color; }\n"
                "    float2 centered = uv * 2.0f - 1.0f;\n"
                "    float radius = length(centered * float2(0.92f, 1.0f));\n"
                "    float2 outward = centered / max(length(centered), 1.0e-4f);\n"
                "    float toward = saturate(dot(outward, EffectDirection)) * EffectDirectionStrength;\n"
                "    float damage = saturate(EffectDamage + toward * 0.35f * saturate(EffectDamage * 4.0f + EffectFlash));\n"
                "    float inner = lerp(1.35f, lerp(1.1f, 0.3f, EffectEdgeReach), damage);\n"
                "    float vignette = smoothstep(inner, inner + max(EffectEdgeWidth, 0.05f), radius) * saturate(damage * 4.0f);\n"
                "    vignette = saturate(vignette * (1.0f + EffectPulse * 0.35f));\n"
                "    float luma = dot(color, float3(0.2126f, 0.7152f, 0.0722f));\n"
                "    color = lerp(color, luma.xxx, saturate(EffectDesaturation * EffectDamage));\n"
                "    float tint = saturate(EffectTint * EffectDamage);\n"
                "    color = float3(color.r * (1.0f + 0.2f * tint) + 0.025f * tint, color.g * (1.0f - 0.55f * tint), color.b * (1.0f - 0.6f * tint));\n"
                "    float3 reddened = float3(luma * 0.6f + 0.14f, luma * 0.05f, luma * 0.04f);\n"
                "    color = lerp(color, reddened, saturate(vignette * EffectEdgeStrength));\n"
                "    float4 blood = EffectOverlay.SampleLevel(EffectSampler, uv, 0.0f);\n"
                "    float threshold = 1.0f - saturate(EffectDamage * EffectOverlaySpread + toward * 0.2f);\n"
                "    float reveal = smoothstep(threshold, threshold + 0.22f, blood.a) * saturate(EffectDamage * 6.0f) * EffectOverlayWeight;\n"
                "    color = lerp(color, blood.rgb * (0.7f + 0.3f * luma), saturate(reveal) * saturate(blood.a * 1.15f));\n"
                "    float flashShape = 0.08f + 0.92f * smoothstep(0.45f, 1.3f, radius) + toward * 0.4f * smoothstep(0.3f, 1.0f, radius);\n"
                "    color += float3(0.4f, 0.02f, 0.015f) * (EffectFlash * flashShape);\n"
                "    luma = dot(color, float3(0.2126f, 0.7152f, 0.0722f));\n"
                "    color = lerp(color, float3(luma * 0.30f + 0.015f, 0.0f, 0.0f), EffectFade);\n"
                "    return saturate(color);\n"
                "}\n"
                "float4 PS(float4 position : SV_Position) : SV_Target {\n"
                "#if MULTISAMPLE\n"
                "    uint width, height, samples;\n"
                "    SceneColor.GetDimensions(width, height, samples);\n"
                "    float3 mapped = 0.0f;\n"
                "    [loop] for (uint i = 0; i < samples; ++i) {\n"
                "        mapped += ToneMap(max(SceneColor.Load(int2(position.xy), i).rgb, 0.0f) * Exposure);\n"
                "    }\n"
                "    mapped /= (float)samples;\n"
                "#else\n"
                "    uint width, height;\n"
                "    SceneColor.GetDimensions(width, height);\n"
                "    float3 mapped = ToneMap(max(SceneColor.Load(int3(position.xy, 0)).rgb, 0.0f) * Exposure);\n"
                "#endif\n"
                "    mapped = ApplyScreenEffect(mapped, position.xy / float2(width, height));\n"
                "    return float4(LinearToSrgb(mapped), 1.0f);\n"
                "}\n";
            ComPtr<ID3DBlob> vertexBlob;
            ComPtr<ID3DBlob> pixelBlob;
            ComPtr<ID3DBlob> errorBlob;
            const D3D_SHADER_MACRO singleSample[] = { { "MULTISAMPLE", "0" }, { nullptr, nullptr } };
            const D3D_SHADER_MACRO multisample[] = { { "MULTISAMPLE", "1" }, { nullptr, nullptr } };
            const auto reportError = [&errorBlob](const char* what) {
                std::string message = what;
                if (errorBlob && errorBlob->GetBufferPointer()) {
                    message.append(static_cast<const char*>(errorBlob->GetBufferPointer()), errorBlob->GetBufferSize());
                }
                LogError(message);
            };
            const bool isCreated =
                SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "ToneMap", singleSample, nullptr, "VS", "vs_5_0", 0, 0,
                    vertexBlob.GetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) &&
                SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "ToneMap", singleSample, nullptr, "PS", "ps_5_0", 0, 0,
                    pixelBlob.GetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) &&
                SUCCEEDED(Device()->CreateVertexShader(vertexBlob->GetBufferPointer(), vertexBlob->GetBufferSize(), nullptr,
                    s_toneMapVertexShader.GetAddressOf())) &&
                SUCCEEDED(Device()->CreatePixelShader(pixelBlob->GetBufferPointer(), pixelBlob->GetBufferSize(), nullptr,
                    s_toneMapPixelShader.GetAddressOf()));
            if (!isCreated) {
                reportError("トーンマップのシェーダーを作れませんでした。");
                s_toneMapPixelShader.Reset();
                return false;
            }
            // MSAAの方は、作れなくても描ける（GetSceneSampleCountが1を返し、MSAAなしで描く）。
            ComPtr<ID3DBlob> multisampleBlob;
            if (FAILED(D3DCompile(source, sizeof(source) - 1, "ToneMapMultisample", multisample, nullptr, "PS", "ps_5_0", 0, 0,
                    multisampleBlob.GetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) ||
                FAILED(Device()->CreatePixelShader(multisampleBlob->GetBufferPointer(), multisampleBlob->GetBufferSize(), nullptr,
                    s_toneMapMultisamplePixelShader.GetAddressOf()))) {
                reportError("MSAAのトーンマップのシェーダーを作れませんでした。MSAAなしで描きます。");
                s_toneMapMultisamplePixelShader.Reset();
            }
            // 画面全体へ掛ける効果が読む物：なめらかに読んで端で折り返さないサンプラーと、重ねる画像が無い時の1×1の透明な画像。
            // 作れなくても描ける（シェーダーは何も付いていない画像を0として読むので、重ねる画像が出ないだけ）。
            D3D11_SAMPLER_DESC samplerDesc{};
            samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
            samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
            samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
            if (FAILED(Device()->CreateSamplerState(&samplerDesc, s_screenEffectSampler.GetAddressOf()))) {
                LogError("画面効果のサンプラーを作れませんでした。");
            }
            D3D11_TEXTURE2D_DESC emptyDesc{};
            emptyDesc.Width = 1;
            emptyDesc.Height = 1;
            emptyDesc.MipLevels = 1;
            emptyDesc.ArraySize = 1;
            emptyDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            emptyDesc.SampleDesc.Count = 1;
            emptyDesc.Usage = D3D11_USAGE_IMMUTABLE;
            emptyDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            const std::uint32_t transparent = 0;
            D3D11_SUBRESOURCE_DATA emptyData{};
            emptyData.pSysMem = &transparent;
            emptyData.SysMemPitch = sizeof(transparent);
            ComPtr<ID3D11Texture2D> emptyTexture;
            if (FAILED(Device()->CreateTexture2D(&emptyDesc, &emptyData, emptyTexture.GetAddressOf())) ||
                FAILED(Device()->CreateShaderResourceView(emptyTexture.Get(), nullptr, s_screenEffectEmptyTexture.GetAddressOf()))) {
                LogError("画面効果の、代わりの透明な画像を作れませんでした。");
            }
            return true;
        }


        // FXAA（トーンマップした後の画像の縁を見つけて、ぼかす）のシェーダーとサンプラー。作れなくても描ける（FXAAなしになる）。
        void CreateFxaaResources()
        {
            // トーンマップした後の画像（sRGBの値）を読み、明るさの差で縁を見つけてぼかす（FXAA 3.11 と同じ考え方を、自前で書いた物）。
            // 1. 上下左右と真ん中の明るさの幅が小さい画素（縁でない）は、そのまま出す。
            // 2. 縁が横向きか縦向きかを、周りの8画素の明るさの変わり方で決め、縁のどちら側へずらすかを決める。
            // 3. 縁に沿って両側へ、明るさが変わる所（縁の端）まで探す。近い方の端からの距離で、ずらして読む量を決める
            //    （端の近くは大きく、縁の真ん中は小さく。階段の段が、なだらかな坂になる）。
            // 4. 1画素だけの細い物（細い線・点）は、周りの平均との差から、ぼかす量を足す（ちらつきを抑える）。
            static const char source[] =
                "Texture2D<float4> Source : register(t0);\n"
                "SamplerState LinearClamp : register(s3);\n"
                "static const float EdgeThreshold = 0.125f;\n"		// 縁と見なす、明るさの幅の割合
                "static const float EdgeThresholdMin = 0.0312f;\n"	// 暗い所で、縁と見なす明るさの幅の最小
                "static const float SubpixelQuality = 0.75f;\n"		// 細い物をぼかす強さ
                "static const int SearchSteps = 12;\n"
                "static const float StepScale[12] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.5f, 2.0f, 2.0f, 2.0f, 2.0f, 4.0f, 8.0f };\n"
                "float Luma(float3 c) { return dot(c, float3(0.299f, 0.587f, 0.114f)); }\n"
                "float LumaAt(float2 uv) { return Luma(Source.SampleLevel(LinearClamp, uv, 0.0f).rgb); }\n"
                "float4 PS(float4 position : SV_Position) : SV_Target {\n"
                "    uint width, height;\n"
                "    Source.GetDimensions(width, height);\n"
                "    float2 texel = 1.0f / float2(width, height);\n"
                "    float2 uv = position.xy * texel;\n"
                "    float3 colorM = Source.SampleLevel(LinearClamp, uv, 0.0f).rgb;\n"
                "    float lumaM = Luma(colorM);\n"
                "    float lumaN = LumaAt(uv + float2(0.0f, -texel.y));\n"
                "    float lumaS = LumaAt(uv + float2(0.0f, texel.y));\n"
                "    float lumaE = LumaAt(uv + float2(texel.x, 0.0f));\n"
                "    float lumaW = LumaAt(uv + float2(-texel.x, 0.0f));\n"
                "    float lumaMax = max(lumaM, max(max(lumaN, lumaS), max(lumaE, lumaW)));\n"
                "    float lumaMin = min(lumaM, min(min(lumaN, lumaS), min(lumaE, lumaW)));\n"
                "    float range = lumaMax - lumaMin;\n"
                "    if (range < max(EdgeThresholdMin, lumaMax * EdgeThreshold)) {\n"
                "        return float4(colorM, 1.0f);\n"
                "    }\n"
                "    float lumaNW = LumaAt(uv + float2(-texel.x, -texel.y));\n"
                "    float lumaNE = LumaAt(uv + float2(texel.x, -texel.y));\n"
                "    float lumaSW = LumaAt(uv + float2(-texel.x, texel.y));\n"
                "    float lumaSE = LumaAt(uv + float2(texel.x, texel.y));\n"
                // 横向きの縁は、上下で明るさが変わる（縦の2階差分が大きい）。
                "    float edgeHorizontal = abs(lumaNW + lumaNE - 2.0f * lumaN) + 2.0f * abs(lumaW + lumaE - 2.0f * lumaM) +\n"
                "        abs(lumaSW + lumaSE - 2.0f * lumaS);\n"
                "    float edgeVertical = abs(lumaNW + lumaSW - 2.0f * lumaW) + 2.0f * abs(lumaN + lumaS - 2.0f * lumaM) +\n"
                "        abs(lumaNE + lumaSE - 2.0f * lumaE);\n"
                "    bool isHorizontal = edgeHorizontal >= edgeVertical;\n"
                // 縁の向こう側（明るさが大きく変わる側）へ、半画素ずれた所が縁の線。
                "    float luma1 = isHorizontal ? lumaN : lumaW;\n"
                "    float luma2 = isHorizontal ? lumaS : lumaE;\n"
                "    float gradient1 = luma1 - lumaM;\n"
                "    float gradient2 = luma2 - lumaM;\n"
                "    bool isSide1 = abs(gradient1) >= abs(gradient2);\n"
                "    float gradientScaled = 0.25f * max(abs(gradient1), abs(gradient2));\n"
                "    float stepLength = isHorizontal ? texel.y : texel.x;\n"
                "    float lumaLocalAverage = 0.5f * ((isSide1 ? luma1 : luma2) + lumaM);\n"
                "    if (isSide1) { stepLength = -stepLength; }\n"
                "    float2 edgeUv = uv;\n"
                "    if (isHorizontal) { edgeUv.y += stepLength * 0.5f; } else { edgeUv.x += stepLength * 0.5f; }\n"
                // 縁に沿って両側へ、端を探す。
                "    float2 offset = isHorizontal ? float2(texel.x, 0.0f) : float2(0.0f, texel.y);\n"
                "    float2 uv1 = edgeUv - offset;\n"
                "    float2 uv2 = edgeUv + offset;\n"
                "    float lumaEnd1 = LumaAt(uv1) - lumaLocalAverage;\n"
                "    float lumaEnd2 = LumaAt(uv2) - lumaLocalAverage;\n"
                "    bool reached1 = abs(lumaEnd1) >= gradientScaled;\n"
                "    bool reached2 = abs(lumaEnd2) >= gradientScaled;\n"
                "    [loop] for (int i = 1; i < SearchSteps && !(reached1 && reached2); ++i) {\n"
                "        if (!reached1) { uv1 -= offset * StepScale[i]; lumaEnd1 = LumaAt(uv1) - lumaLocalAverage; reached1 = abs(lumaEnd1) >= gradientScaled; }\n"
                "        if (!reached2) { uv2 += offset * StepScale[i]; lumaEnd2 = LumaAt(uv2) - lumaLocalAverage; reached2 = abs(lumaEnd2) >= gradientScaled; }\n"
                "    }\n"
                "    float distance1 = isHorizontal ? (uv.x - uv1.x) : (uv.y - uv1.y);\n"
                "    float distance2 = isHorizontal ? (uv2.x - uv.x) : (uv2.y - uv.y);\n"
                "    bool isNearer1 = distance1 < distance2;\n"
                "    float edgeLength = distance1 + distance2;\n"
                "    float pixelOffset = 0.5f - min(distance1, distance2) / edgeLength;\n"
                // 近い方の端で、明るさの変わり方が真ん中と逆向きの時だけずらす（縁の外側へにじませない）。
                "    bool isCenterSmaller = lumaM < lumaLocalAverage;\n"
                "    bool isCorrectVariation = ((isNearer1 ? lumaEnd1 : lumaEnd2) < 0.0f) != isCenterSmaller;\n"
                "    float finalOffset = isCorrectVariation ? pixelOffset : 0.0f;\n"
                // 細い物：周りの平均との差が大きいほど、ぼかす量を足す。
                "    float lumaAverage = (2.0f * (lumaN + lumaS + lumaE + lumaW) + lumaNW + lumaNE + lumaSW + lumaSE) / 12.0f;\n"
                "    float subpixel = smoothstep(0.0f, 1.0f, saturate(abs(lumaAverage - lumaM) / range));\n"
                "    finalOffset = max(finalOffset, subpixel * subpixel * SubpixelQuality);\n"
                "    float2 finalUv = uv;\n"
                "    if (isHorizontal) { finalUv.y += finalOffset * stepLength; } else { finalUv.x += finalOffset * stepLength; }\n"
                "    return float4(Source.SampleLevel(LinearClamp, finalUv, 0.0f).rgb, 1.0f);\n"
                "}\n";
            ComPtr<ID3DBlob> pixelBlob;
            ComPtr<ID3DBlob> errorBlob;
            if (FAILED(D3DCompile(source, sizeof(source) - 1, "Fxaa", nullptr, nullptr, "PS", "ps_5_0", 0, 0,
                    pixelBlob.GetAddressOf(), errorBlob.GetAddressOf())) ||
                FAILED(Device()->CreatePixelShader(pixelBlob->GetBufferPointer(), pixelBlob->GetBufferSize(), nullptr,
                    s_fxaaPixelShader.GetAddressOf()))) {
                std::string message = "FXAAのシェーダーを作れませんでした。FXAAなしで描きます。";
                if (errorBlob && errorBlob->GetBufferPointer()) {
                    message.append(static_cast<const char*>(errorBlob->GetBufferPointer()), errorBlob->GetBufferSize());
                }
                LogError(message);
                s_fxaaPixelShader.Reset();
                return;
            }
            D3D11_SAMPLER_DESC samplerDesc{};
            samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
            samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
            samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
            if (FAILED(Device()->CreateSamplerState(&samplerDesc, s_postSampler.GetAddressOf()))) {
                LogError("FXAAのサンプラーを作れませんでした。FXAAなしで描きます。");
                s_fxaaPixelShader.Reset();
            }
        }
    }

    bool PostProcessRenderer::Init()
    {
        if (!Device() || !Context()) {
            return false;
        }
        bool succeeded = true;
        // トーンマップのシェーダーが読む、画面全体へ掛ける効果の値。使っていない間も付けておく（中身は0）。
        D3D11_BUFFER_DESC bufferDesc{};
        bufferDesc.ByteWidth = sizeof(ScreenEffectConstants);
        bufferDesc.Usage = D3D11_USAGE_DEFAULT;
        bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bufferDesc.StructureByteStride = sizeof(float);
        if (FAILED(Device()->CreateBuffer(&bufferDesc, nullptr, s_screenEffectBuffer.GetAddressOf()))) {
            LogError("Rendererの初期化で作れませんでした: 定数バッファ（ScreenEffect）");
            succeeded = false;
        }
        if (!CreateToneMapResources()) {
            succeeded = false;
        }
        CreateFxaaResources();
        return succeeded;
    }

    void PostProcessRenderer::Dispose() noexcept
    {
        s_toneMapVertexShader.Reset();
        s_toneMapPixelShader.Reset();
        s_toneMapMultisamplePixelShader.Reset();
        s_fxaaPixelShader.Reset();
        s_postSampler.Reset();
        s_screenEffect = ScreenEffect{};
        s_screenEffectBuffer.Reset();
        s_screenEffectSampler.Reset();
        s_screenEffectTexture.Reset();
        s_screenEffectEmptyTexture.Reset();
    }

    bool PostProcessRenderer::IsAvailable() noexcept
    {
        return s_toneMapPixelShader != nullptr;
    }

    bool PostProcessRenderer::IsMultisampleAvailable() noexcept
    {
        return s_toneMapMultisamplePixelShader != nullptr;
    }

    void PostProcessRenderer::Resolve(ID3D11ShaderResourceView* source, bool isMultisampled, HdrColorTarget* sourceOwner,
        ID3D11RenderTargetView* destination, ID3D11DepthStencilView* depth)
    {
        // FXAAの時は、トーンマップした後の画像へいったん書き、それを読んで縁をぼかしながら写す先へ書く。
        // MSAAの画像（標本が複数）には使わない（描画設定はどちらか一方）。途中の画像を作れない時は、FXAAなしで写す。
        const bool useFxaa = GraphicsSettings::Instance().Get().AntiAliasing == AntiAliasingMode::Fxaa &&
            !isMultisampled && s_fxaaPixelShader && s_postSampler && sourceOwner &&
            sourceOwner->EnsurePostImage();
        ID3D11RenderTargetView* toneMapTarget = useFxaa ? sourceOwner->PostRenderTargetView.Get() : destination;
        // 写す先へ切り替え、頂点の無い三角形を1枚描く（大きさは同じなので、ビューポートはそのまま）。
        Context()->OMSetRenderTargets(1, &toneMapTarget, useFxaa ? nullptr : depth);
        Renderer::PrepareFullscreenPass();
        Context()->VSSetShader(s_toneMapVertexShader.Get(), nullptr, 0);
        Context()->PSSetShader(
            isMultisampled ? s_toneMapMultisamplePixelShader.Get() : s_toneMapPixelShader.Get(), nullptr, 0);
        Context()->PSSetShaderResources(0, 1, &source);
        // 画面全体へ掛ける効果の値と、重ねる画像（無ければ透明な画像）を付ける。効果が無い間は、シェーダーが最初の分岐で抜ける。
        if (s_screenEffectBuffer) {
            ScreenEffectConstants effect{};
            effect.Damage = s_screenEffect.Damage;
            effect.Flash = s_screenEffect.Flash;
            effect.Desaturation = s_screenEffect.Desaturation;
            effect.Pulse = s_screenEffect.Pulse;
            effect.Fade = s_screenEffect.Fade;
            effect.EdgeWidth = s_screenEffect.EdgeWidth;
            effect.OverlayWeight = s_screenEffect.OverlayWeight;
            effect.DirectionStrength = s_screenEffect.DirectionStrength;
            effect.DirectionX = s_screenEffect.DirectionX;
            effect.DirectionY = s_screenEffect.DirectionY;
            effect.Enabled = s_screenEffect.IsActive() ? 1.0f : 0.0f;
            effect.OverlaySpread = s_screenEffect.OverlaySpread;
            effect.Tint = s_screenEffect.Tint;
            effect.EdgeStrength = s_screenEffect.EdgeStrength;
            effect.EdgeReach = s_screenEffect.EdgeReach;
            Context()->UpdateSubresource(s_screenEffectBuffer.Get(), 0, nullptr, &effect, 0, 0);
            Context()->PSSetConstantBuffers(11, 1, s_screenEffectBuffer.GetAddressOf());
        }
        ID3D11ShaderResourceView* overlay =
            s_screenEffectTexture ? s_screenEffectTexture.Get() : s_screenEffectEmptyTexture.Get();
        Context()->PSSetShaderResources(7, 1, &overlay);
        if (s_screenEffectSampler) {
            Context()->PSSetSamplers(4, 1, s_screenEffectSampler.GetAddressOf());
        }
        Context()->Draw(3, 0);
        ID3D11ShaderResourceView* none = nullptr;
        Context()->PSSetShaderResources(7, 1, &none);
        if (useFxaa) {
            // トーンマップした後の画像を描画先から外してから読む（同じ画像を、描画先と読む物に同時に付けられない）。
            Context()->PSSetShaderResources(0, 1, &none);
            Context()->OMSetRenderTargets(1, &destination, depth);
            ID3D11ShaderResourceView* postImage = sourceOwner->PostShaderResourceView.Get();
            Context()->PSSetShader(s_fxaaPixelShader.Get(), nullptr, 0);
            Context()->PSSetSamplers(3, 1, s_postSampler.GetAddressOf());
            Context()->PSSetShaderResources(0, 1, &postImage);
            Context()->Draw(3, 0);
        }
        // 次のフレームで描画先にできるよう、読んだ画像を外す。
        ID3D11ShaderResourceView* released = nullptr;
        Context()->PSSetShaderResources(0, 1, &released);
    }

    void PostProcessRenderer::SetScreenEffect(const ScreenEffect& effect) noexcept
    {
        s_screenEffect.Damage = Clamp01(effect.Damage);
        s_screenEffect.Flash = Clamp01(effect.Flash);
        s_screenEffect.Desaturation = Clamp01(effect.Desaturation);
        s_screenEffect.Pulse = Clamp01(effect.Pulse);
        s_screenEffect.Fade = Clamp01(effect.Fade);
        s_screenEffect.EdgeWidth = std::isfinite(effect.EdgeWidth) ? std::clamp(effect.EdgeWidth, 0.05f, 2.0f) : 0.6f;
        s_screenEffect.OverlayWeight = Clamp01(effect.OverlayWeight);
        s_screenEffect.OverlaySpread = Clamp01(effect.OverlaySpread);
        s_screenEffect.Tint = Clamp01(effect.Tint);
        s_screenEffect.EdgeStrength = Clamp01(effect.EdgeStrength);
        s_screenEffect.EdgeReach = Clamp01(effect.EdgeReach);
        s_screenEffect.DirectionStrength = Clamp01(effect.DirectionStrength);
        // 向きは長さ1にそろえる。向きが無い（長さ0・数でない）時は、向きの効果を切る。
        const float length = std::sqrt(effect.DirectionX * effect.DirectionX + effect.DirectionY * effect.DirectionY);
        if (std::isfinite(length) && length > 1.0e-4f) {
            s_screenEffect.DirectionX = effect.DirectionX / length;
            s_screenEffect.DirectionY = effect.DirectionY / length;
        }
        else {
            s_screenEffect.DirectionX = 0.0f;
            s_screenEffect.DirectionY = 0.0f;
            s_screenEffect.DirectionStrength = 0.0f;
        }
    }

    void PostProcessRenderer::SetScreenEffectTexture(ID3D11ShaderResourceView* texture) noexcept
    {
        s_screenEffectTexture = texture;
    }

    void PostProcessRenderer::ClearScreenEffect() noexcept
    {
        s_screenEffect = ScreenEffect{};
    }

    const ScreenEffect& PostProcessRenderer::GetScreenEffect() noexcept
    {
        return s_screenEffect;
    }
} // namespace Engine
