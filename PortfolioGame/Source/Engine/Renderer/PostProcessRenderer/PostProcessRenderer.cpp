//! @file PostProcessRenderer.cpp
//! @brief PostProcessRendererの実装

#include "PostProcessRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include "../GraphicsSettings/GraphicsSettings.h"
#include "../Renderer.h"
#include "../ShaderSlots.h"
#include "../../Utility/Debug/Debug.h"

using Microsoft::WRL::ComPtr;

namespace Engine {
    namespace {
        //! 後処理の値（パス用の箱）。HLSLの PostProcessBuffer と同じ並び（POST_PROCESS_BUFFER_HLSL）。
        //! @detail トーンマップのシェーダー（露出・画面全体の効果・にじんだ光を足す強さ）と、
        //! ブルームのシェーダー（露出・しきい値）が読む。後処理のシェーダーは、この箱だけを読む。
        //! 画面全体の効果の値は、ScreenEffect の同じ名前の値を写す。
        struct PostProcessConstants {
            float Damage;               //!< ScreenEffect::Damage
            float Flash;                //!< ScreenEffect::Flash
            float Desaturation;         //!< ScreenEffect::Desaturation
            float Pulse;                //!< ScreenEffect::Pulse
            float Fade;                 //!< ScreenEffect::Fade
            float EdgeWidth;            //!< ScreenEffect::EdgeWidth
            float OverlayWeight;        //!< ScreenEffect::OverlayWeight
            float DirectionStrength;    //!< ScreenEffect::DirectionStrength
            float DirectionX;           //!< ScreenEffect::DirectionX
            float DirectionY;           //!< ScreenEffect::DirectionY
            float Enabled;		//!< 1なら効果を掛ける。0なら何もしない（シェーダーは最初の分岐で抜ける）
            float OverlaySpread;        //!< ScreenEffect::OverlaySpread
            float Tint;                 //!< ScreenEffect::Tint
            float EdgeStrength;         //!< ScreenEffect::EdgeStrength
            float EdgeReach;            //!< ScreenEffect::EdgeReach
            //! トーンマップの前に、にじんだ光を足す強さ（0なら足さない。シェーダーは光を読まずに抜ける）
            float BloomIntensity;
            float BloomThreshold;	//!< にじみ始める明るさ
            float BloomKneeStart;	//!< なめらかにつなぎ始める明るさ（しきい値 − つなぐ幅）
            float BloomKneeWidth;	//!< つなぐ幅の2倍
            float BloomKneeScale;	//!< 0.25 ÷ つなぐ幅
            float Exposure;		//!< HDRの明るさに掛ける倍率（Renderer::GetExposure。カメラが毎フレーム決める）
            float Brightness;	//!< 遊ぶ人が決める明るさ（トーンマップの後に掛けるガンマ。1なら何もしない）
            float Padding[2];   //!< 大きさを16の倍数にそろえる詰め物
        };
        static_assert(sizeof(PostProcessConstants) % 16 == 0, "定数バッファの大きさは16の倍数にします。");
        //! 後処理の値を付けるスロット（パス用の箱。Resolve が描く直前に付ける）。
        constexpr UINT PostProcessConstantSlot = ShaderSlot::Pass;

        //! PostProcessConstants の HLSL の宣言。
        //! @detail トーンマップとブルームのシェーダーの文字列が、同じこの宣言をつなげて使う
        //! （並びを書くのは、C++ の構造体とここの 2 か所だけ）。
#define POST_PROCESS_BUFFER_HLSL \
        "cbuffer PostProcessBuffer : " HLSL_CBUFFER_REGISTER(CB_SLOT_PASS) "\n" \
        "{\n" \
        "    float EffectDamage; float EffectFlash; float EffectDesaturation; float EffectPulse;\n" \
        "    float EffectFade; float EffectEdgeWidth; float EffectOverlayWeight; float EffectDirectionStrength;\n" \
        "    float2 EffectDirection; float EffectEnabled; float EffectOverlaySpread;\n" \
        "    float EffectTint; float EffectEdgeStrength; float EffectEdgeReach; float BloomIntensity;\n" \
        "    float BloomThreshold; float BloomKneeStart; float BloomKneeWidth; float BloomKneeScale;\n" \
        "    float Exposure; float Brightness; float2 PostProcessPadding;\n" \
        "}\n"
        //! にじんだ光を付けるスロット（t9：トーンマップが読む、ブルームの一番上の段）。
        constexpr UINT BloomTextureSlot = 9;

        //----------------------------------------------------------------------------
        //! 値を0〜1へ収める。
        //! @param [in] value 収める値
        //! @return 0〜1へ収めた値。数でない値は0
        //----------------------------------------------------------------------------
        float Clamp01(float value) noexcept
        {
            return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.0f;
        }

        //! トーンマップの頂点シェーダー（画面全体の三角形）。ブルームの各段を描く時も使う。
        ComPtr<ID3D11VertexShader> s_toneMapVertexShader;
        //! トーンマップのピクセルシェーダー（MSAAでない画像用）。
        ComPtr<ID3D11PixelShader> s_toneMapPixelShader;
        //! MSAAの画像用のトーンマップのピクセルシェーダー（標本ごとにトーンマップしてから平均する）。
        ComPtr<ID3D11PixelShader> s_toneMapMultisamplePixelShader;
        //! FXAA（トーンマップした後の画像の縁を見つけて、ぼかす）のピクセルシェーダー。
        ComPtr<ID3D11PixelShader> s_fxaaPixelShader;
        ComPtr<ID3D11SamplerState> s_postSampler;	//!< なめらかに読む・端で折り返さない（s3。FXAAが使う）
        //! 後処理の値（パス用の箱。露出・画面全体の効果・ブルーム）の定数バッファ。
        ComPtr<ID3D11Buffer> s_postProcessBuffer;
        //! 画面全体へ掛ける効果（後処理の値・t7・s4。トーンマップのシェーダーが読む）。
        ScreenEffect s_screenEffect;
        //! 画面全体へ掛ける効果とブルームが使う、なめらかに読む・端で折り返さないサンプラー（s4）。
        ComPtr<ID3D11SamplerState> s_screenEffectSampler;
        //! 効果で重ねる画像（t7）。無ければ s_screenEffectEmptyTexture を付ける。
        ComPtr<ID3D11ShaderResourceView> s_screenEffectTexture;
        //! 重ねる画像が無い時に付ける、1×1の透明な画像。
        ComPtr<ID3D11ShaderResourceView> s_screenEffectEmptyTexture;
        //! ブルーム：明るい所を取り出して半分にするシェーダー（MSAAでない画像用）。
        ComPtr<ID3D11PixelShader> s_bloomPrefilterPixelShader;
        //! ブルーム：明るい所を取り出して半分にするシェーダー（MSAAの画像用）。
        ComPtr<ID3D11PixelShader> s_bloomPrefilterMultisamplePixelShader;
        //! ブルーム：さらに縮小するシェーダー。
        ComPtr<ID3D11PixelShader> s_bloomDownsamplePixelShader;
        //! ブルーム：拡大して混ぜるシェーダー。
        ComPtr<ID3D11PixelShader> s_bloomUpsamplePixelShader;
        ComPtr<ID3D11BlendState> s_bloomBlendState;	//!< 拡大した光を、ブレンド係数（広がり）の割合で混ぜる
        BloomParameters s_bloomParameters;			//!< ブルームの調整値
        float s_brightness = 1.0f;					//!< 遊ぶ人が決める明るさ

        //----------------------------------------------------------------------------
        //! Rendererのデバイスを返す（短く書くため）。
        //! @return Rendererのデバイス
        //----------------------------------------------------------------------------
        ID3D11Device* Device() noexcept { return Renderer::GetDevice(); }
        //----------------------------------------------------------------------------
        //! Rendererのデバイスコンテキストを返す（短く書くため）。
        //! @return Rendererのデバイスコンテキスト
        //----------------------------------------------------------------------------
        ID3D11DeviceContext* Context() noexcept { return Renderer::GetDeviceContext(); }

        //----------------------------------------------------------------------------
        //! トーンマップのシェーダーと、画面全体へ掛ける効果が読む物を作る。
        //! @detail MSAAの画像用のトーンマップ・効果のサンプラー・代わりの透明な画像は、作れなくても描けるので、エラーを記録するだけ。
        //! @retval true  トーンマップ（MSAAでない画像用）を作れた
        //! @retval false 作れなかった
        //----------------------------------------------------------------------------
        bool CreateToneMapResources()
        {
            // 画面全体を覆う三角形を1枚描き、画素ごとにHDRの色を読んで、露出 → Hableの曲線（Uncharted 2）→ sRGB の順に直す。
            // 曲線は、ACESの近似式（Narkowicz 2015）より暗い所の締めが弱い物を選んだ。黒いスーツのPlayerや、影の中のEnemyが
            // つぶれて黒い影絵にならないように（ACESでは、影の中の暗い色の物がほぼ黒になった。2026-11-17 に撮り比べて決めた）。
            // MSAAの画像（MULTISAMPLE）は、標本ごとにトーンマップしてから平均する。先に平均すると（ResolveSubresource）、
            // 明るい照明の前の縁は、平均した値もトーンマップで白へ飛び、ギザギザが残る。sRGBへ直すのは、平均した後。
            static const char source[] =
                POST_PROCESS_BUFFER_HLSL
                "#if MULTISAMPLE\n"
                "Texture2DMS<float4> SceneColor : register(t0);\n"
                "#else\n"
                "Texture2D<float4> SceneColor : register(t0);\n"
                "#endif\n"
                "Texture2D<float4> EffectOverlay : register(t7);\n"
                "Texture2D<float4> BloomImage : register(t9);\n"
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
                // 1. 縁の赤み：中央からの距離で決める。Damageが大きいほど、赤みの始まる所が中央へ寄る
                //    （どこまで寄るかはEdgeReach。小さければ、中央は最後まで元の絵のまま見える）。撃たれた向きの側は、さらに内側まで。
                // 2. 色あせと赤み：全体の色を、明るさだけへ寄せ、Tintの分だけ全体を赤へ寄せる。
                //    赤へ寄せるのは、緑と青を弱めて赤を少し足すだけ（色を掛ける）。明暗の差はそのまま残るので、物の形は見え続ける。
                // 3. 血：重ねる画像の透明度を「現れる順」として使う。濃い所（縁の大きな染み）から現れ、
                //    Damageが増えると薄い所（内側の飛沫）まで出る（どこまで出すかはOverlaySpread）。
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
                // にじんだ光（半分の大きさの画像）は、なめらかに拡大して読み、露出を掛けた後のHDRの値へ足す（もう露出を掛けてある）。
                // MSAAの時は、標本ごとに足してからトーンマップする（足す光は、どの標本でも同じ）。
                "float4 PS(float4 position : SV_Position) : SV_Target {\n"
                "#if MULTISAMPLE\n"
                "    uint width, height, samples;\n"
                "    SceneColor.GetDimensions(width, height, samples);\n"
                "#else\n"
                "    uint width, height;\n"
                "    SceneColor.GetDimensions(width, height);\n"
                "#endif\n"
                "    float2 uv = position.xy / float2(width, height);\n"
                "    float3 bloom = 0.0f;\n"
                "    if (BloomIntensity > 0.0f) { bloom = BloomImage.SampleLevel(EffectSampler, uv, 0.0f).rgb * BloomIntensity; }\n"
                "#if MULTISAMPLE\n"
                "    float3 mapped = 0.0f;\n"
                "    [loop] for (uint i = 0; i < samples; ++i) {\n"
                "        mapped += ToneMap(max(SceneColor.Load(int2(position.xy), i).rgb, 0.0f) * Exposure + bloom);\n"
                "    }\n"
                "    mapped /= (float)samples;\n"
                "#else\n"
                "    float3 mapped = ToneMap(max(SceneColor.Load(int3(position.xy, 0)).rgb, 0.0f) * Exposure + bloom);\n"
                "#endif\n"
                "    mapped = ApplyScreenEffect(mapped, uv);\n"
                // 明るさ：トーンマップした後（0〜1）にガンマを掛ける。暗い所ほど持ち上がり、白い所（1）は変わらない。
                // 1の時は掛けない（絵を変えない）。
                "    if (Brightness != 1.0f) { mapped = pow(saturate(mapped), 1.0f / Brightness); }\n"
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


        //----------------------------------------------------------------------------
        //! FXAA（トーンマップした後の画像の縁を見つけて、ぼかす）のシェーダーとサンプラーを作る。
        //! @detail 作れなくても描ける（FXAAなしになる）。作れなかった時は、エラーを記録する。
        //----------------------------------------------------------------------------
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

        //----------------------------------------------------------------------------
        //! 光のにじみ（ブルーム）のシェーダーと混ぜ方を作る。
        //! @detail 作れなくても描ける（にじませないだけ）。MSAAの画像用の取り出しだけを作れない時は、MSAAの時だけにじませない。
        //! 値の入れ物は、トーンマップと同じ後処理の値を使う。
        //----------------------------------------------------------------------------
        void CreateBloomResources()
        {
            // Call of Duty: Advanced Warfare の方式（Jimenez 2014）に沿って、自前で書いた物。
            // 1. PSPrefilter：3Dを描き終えた画像を半分の大きさへ。2×2画素を、明るい画素ほど軽く数えて平均し（Karisの平均。
            //    1画素だけの強い光が、動くたびにちらつくのを抑える）、しきい値を超えた分だけを残す（しきい値の前後はなめらかにつなぐ）。
            // 2. PSDownsample：さらに半分へ、を段の数だけ繰り返す。周りの13か所を、重みを付けて読む
            //    （縮小で光の点が欠けたり、ちらついたりしない）。
            // 3. PSUpsample：一番小さい段から、1つ上の段へ拡大して混ぜる、を一番上の段まで繰り返す。周りの9か所をテント状の重みで読む。
            //    混ぜる割合は「広がり」（ブレンド係数）。大きいほど、深い段（広くぼけた光）の割合が増え、遠くまでにじむ。
            // 一番上の段が、にじんだ光になる。トーンマップのシェーダーが、なめらかに拡大して読み、露出を掛けた後の値へ足す。
            static const char source[] = R"(
)" POST_PROCESS_BUFFER_HLSL R"(
#if MULTISAMPLE
Texture2DMS<float4> Source : register(t0);
#else
Texture2D<float4> Source : register(t0);
#endif
SamplerState LinearClamp : register(s4);

float4 VS(uint id : SV_VertexID) : SV_Position
{
    float2 uv = float2((id << 1) & 2, id & 2);
    return float4(uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
}
float Luma(float3 c)
{
    return dot(c, float3(0.2126f, 0.7152f, 0.0722f));
}
// 3Dの画像の1画素（MSAAなら標本の平均）に、露出を掛けた値。とても明るい値・数でない値は抑える（ぼかすと画面全体へ広がるので）。
float3 ScenePixel(int2 pixel, int2 last)
{
    pixel = min(pixel, last);
#if MULTISAMPLE
    uint width, height, samples;
    Source.GetDimensions(width, height, samples);
    float3 sum = 0.0f;
    [loop] for (uint i = 0; i < samples; ++i) {
        sum += Source.Load(pixel, i).rgb;
    }
    float3 color = sum / (float)samples;
#else
    float3 color = Source.Load(int3(pixel, 0)).rgb;
#endif
    return min(max(color, 0.0f), 60000.0f) * Exposure;
}
float4 PSPrefilter(float4 position : SV_Position) : SV_Target
{
#if MULTISAMPLE
    uint width, height, samples;
    Source.GetDimensions(width, height, samples);
#else
    uint width, height;
    Source.GetDimensions(width, height);
#endif
    int2 last = int2(width, height) - 1;
    int2 base = int2(position.xy) * 2;
    float3 c0 = ScenePixel(base, last);
    float3 c1 = ScenePixel(base + int2(1, 0), last);
    float3 c2 = ScenePixel(base + int2(0, 1), last);
    float3 c3 = ScenePixel(base + int2(1, 1), last);
    float w0 = 1.0f / (1.0f + Luma(c0));
    float w1 = 1.0f / (1.0f + Luma(c1));
    float w2 = 1.0f / (1.0f + Luma(c2));
    float w3 = 1.0f / (1.0f + Luma(c3));
    float3 color = (c0 * w0 + c1 * w1 + c2 * w2 + c3 * w3) / (w0 + w1 + w2 + w3);
    // しきい値：一番明るい色の成分で決め、色合いは変えずに残す割合を掛ける。しきい値の前後（つなぐ幅）は2次の曲線でつなぐ。
    float brightness = max(color.r, max(color.g, color.b));
    float soft = clamp(brightness - BloomKneeStart, 0.0f, BloomKneeWidth);
    soft = BloomKneeScale * soft * soft;
    color *= max(soft, brightness - BloomThreshold) / max(brightness, 1.0e-4f);
    return float4(color, 1.0f);
}
#if !MULTISAMPLE
float3 Fetch(float2 uv)
{
    return Source.SampleLevel(LinearClamp, uv, 0.0f).rgb;
}
float4 PSDownsample(float4 position : SV_Position) : SV_Target
{
    uint width, height;
    Source.GetDimensions(width, height);
    float2 texel = 1.0f / float2(width, height);
    float2 uv = position.xy * 2.0f * texel;
    // a . b . c
    // . d . e .
    // f . g . h
    // . i . j .
    // k . l . m   （1目盛りが、読む段の1画素）
    float3 a = Fetch(uv + texel * float2(-2.0f, -2.0f));
    float3 b = Fetch(uv + texel * float2( 0.0f, -2.0f));
    float3 c = Fetch(uv + texel * float2( 2.0f, -2.0f));
    float3 d = Fetch(uv + texel * float2(-1.0f, -1.0f));
    float3 e = Fetch(uv + texel * float2( 1.0f, -1.0f));
    float3 f = Fetch(uv + texel * float2(-2.0f,  0.0f));
    float3 g = Fetch(uv);
    float3 h = Fetch(uv + texel * float2( 2.0f,  0.0f));
    float3 i = Fetch(uv + texel * float2(-1.0f,  1.0f));
    float3 j = Fetch(uv + texel * float2( 1.0f,  1.0f));
    float3 k = Fetch(uv + texel * float2(-2.0f,  2.0f));
    float3 l = Fetch(uv + texel * float2( 0.0f,  2.0f));
    float3 m = Fetch(uv + texel * float2( 2.0f,  2.0f));
    // 真ん中の4か所の組に半分、四隅の4つの組（重なる）に1/8ずつ。
    float3 color = (d + e + i + j) * (0.5f / 4.0f);
    color += (a + b + f + g) * (0.125f / 4.0f);
    color += (b + c + g + h) * (0.125f / 4.0f);
    color += (f + g + k + l) * (0.125f / 4.0f);
    color += (g + h + l + m) * (0.125f / 4.0f);
    return float4(color, 1.0f);
}
float4 PSUpsample(float4 position : SV_Position) : SV_Target
{
    uint width, height;
    Source.GetDimensions(width, height);
    float2 texel = 1.0f / float2(width, height);
    float2 uv = position.xy * 0.5f * texel;
    // 1 2 1
    // 2 4 2
    // 1 2 1  （÷16。1目盛りが、読む段の1画素）
    float3 color = Fetch(uv) * 4.0f;
    color += (Fetch(uv + float2(texel.x, 0.0f)) + Fetch(uv - float2(texel.x, 0.0f)) +
        Fetch(uv + float2(0.0f, texel.y)) + Fetch(uv - float2(0.0f, texel.y))) * 2.0f;
    color += Fetch(uv + texel) + Fetch(uv - texel) +
        Fetch(uv + float2(texel.x, -texel.y)) + Fetch(uv + float2(-texel.x, texel.y));
    return float4(color / 16.0f, 1.0f);
}
#endif
)";
            const D3D_SHADER_MACRO singleSample[] = { { "MULTISAMPLE", "0" }, { nullptr, nullptr } };
            const D3D_SHADER_MACRO multisample[] = { { "MULTISAMPLE", "1" }, { nullptr, nullptr } };
            const auto compile = [](const D3D_SHADER_MACRO* macros, const char* entry, ComPtr<ID3D11PixelShader>& shader) {
                ComPtr<ID3DBlob> blob;
                ComPtr<ID3DBlob> errorBlob;
                if (SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "Bloom", macros, nullptr, entry, "ps_5_0", 0, 0,
                        blob.GetAddressOf(), errorBlob.GetAddressOf())) &&
                    SUCCEEDED(Device()->CreatePixelShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr,
                        shader.ReleaseAndGetAddressOf()))) {
                    return true;
                }
                std::string message = std::string("ブルームのシェーダー（") + entry + "）を作れませんでした。";
                if (errorBlob && errorBlob->GetBufferPointer()) {
                    message.append(static_cast<const char*>(errorBlob->GetBufferPointer()), errorBlob->GetBufferSize());
                }
                LogError(message);
                shader.Reset();
                return false;
            };
            bool isCreated =
                compile(singleSample, "PSPrefilter", s_bloomPrefilterPixelShader) &&
                compile(singleSample, "PSDownsample", s_bloomDownsamplePixelShader) &&
                compile(singleSample, "PSUpsample", s_bloomUpsamplePixelShader);
            // MSAAの画像用は、作れなくても、MSAAでない時は使える（MSAAの時だけ、にじませない）。
            compile(multisample, "PSPrefilter", s_bloomPrefilterMultisamplePixelShader);
            // 拡大した光（新しい色）を係数の割合、今の段（描く先）を残りの割合で混ぜる。係数は、描く時に「広がり」を渡す。
            D3D11_BLEND_DESC blendDesc{};
            blendDesc.RenderTarget[0].BlendEnable = TRUE;
            blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_BLEND_FACTOR;
            blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_BLEND_FACTOR;
            blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
            blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
            blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
            blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
            blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
            isCreated = isCreated &&
                SUCCEEDED(Device()->CreateBlendState(&blendDesc, s_bloomBlendState.ReleaseAndGetAddressOf()));
            if (!isCreated) {
                LogError("ブルームを用意できませんでした。にじませずに描きます。");
                s_bloomPrefilterPixelShader.Reset();
                s_bloomPrefilterMultisamplePixelShader.Reset();
                s_bloomDownsamplePixelShader.Reset();
                s_bloomUpsamplePixelShader.Reset();
                s_bloomBlendState.Reset();
            }
        }

        //----------------------------------------------------------------------------
        //! ビューポートを、左上から width × height の全体にする。
        //! @param [in] width  ビューポートの幅（画素）
        //! @param [in] height ビューポートの高さ（画素）
        //----------------------------------------------------------------------------
        void SetViewport(uint32_t width, uint32_t height)
        {
            D3D11_VIEWPORT viewport{};
            viewport.Width = static_cast<float>(width);
            viewport.Height = static_cast<float>(height);
            viewport.MaxDepth = 1.0f;
            Context()->RSSetViewports(1, &viewport);
        }

        //----------------------------------------------------------------------------
        //! にじんだ光を、target のブルームの段へ描く。
        //! @detail 描いた後、ビューポートは target の全体へ戻す（描く先と読む物は、呼ぶ側が付け直す）。
        //! @param [in]     source         3Dを描き終えたHDRの画像
        //! @param [in]     isMultisampled sourceがMSAAの画像か
        //! @param [in,out] target         ブルームの段を借りるHDRの画像
        //! @return 一番上の段（トーンマップが読む）。描けない時はnullptr
        //----------------------------------------------------------------------------
        ID3D11ShaderResourceView* RenderBloom(ID3D11ShaderResourceView* source, bool isMultisampled, HdrColorTarget& target)
        {
            ID3D11PixelShader* prefilter =
                isMultisampled ? s_bloomPrefilterMultisamplePixelShader.Get() : s_bloomPrefilterPixelShader.Get();
            if (!prefilter || !s_bloomBlendState || !target.EnsureBloomImages()) {
                return nullptr;
            }
            ID3D11ShaderResourceView* none = nullptr;
            // 描く先を替える前に、読む物を外す（同じ画像を、描く先と読む物へ同時に付けられない）。
            const auto drawTo = [&](int level, ID3D11ShaderResourceView* input) {
                Context()->PSSetShaderResources(0, 1, &none);
                ID3D11RenderTargetView* view = target.BloomRenderTargetView[level].Get();
                Context()->OMSetRenderTargets(1, &view, nullptr);
                SetViewport(target.BloomWidth[level], target.BloomHeight[level]);
                Context()->PSSetShaderResources(0, 1, &input);
                Context()->Draw(3, 0);
            };
            Renderer::PrepareFullscreenPass();
            Context()->VSSetShader(s_toneMapVertexShader.Get(), nullptr, 0);
            Context()->PSSetSamplers(4, 1, s_screenEffectSampler.GetAddressOf());
            // 1. 明るい所を取り出して半分へ。
            Context()->PSSetShader(prefilter, nullptr, 0);
            drawTo(0, source);
            // 2. 段ごとに半分へ。
            Context()->PSSetShader(s_bloomDownsamplePixelShader.Get(), nullptr, 0);
            for (int level = 1; level < target.BloomLevelCount; ++level) {
                drawTo(level, target.BloomShaderResourceView[level - 1].Get());
            }
            // 3. 小さい段から、1つ上の段へ拡大して混ぜる。
            const float scatter = s_bloomParameters.Scatter;
            const float blendFactor[4] = { scatter, scatter, scatter, scatter };
            Context()->OMSetBlendState(s_bloomBlendState.Get(), blendFactor, 0xffffffff);
            Context()->PSSetShader(s_bloomUpsamplePixelShader.Get(), nullptr, 0);
            for (int level = target.BloomLevelCount - 2; level >= 0; --level) {
                drawTo(level, target.BloomShaderResourceView[level + 1].Get());
            }
            Context()->PSSetShaderResources(0, 1, &none);
            SetViewport(target.Width, target.Height);
            return target.BloomShaderResourceView[0].Get();
        }
    }

    //----------------------------------------------------------------------------
    //! シェーダー・サンプラー・後処理の値を作る。
    //! @detail false になるのは、後処理の値かトーンマップを作れなかった時だけ
    //! （MSAA・FXAA・効果・ブルームの道具は、無くても描ける）。デバイスが無い時も false。
    //----------------------------------------------------------------------------
    bool PostProcessRenderer::Init()
    {
        if (!Device() || !Context()) {
            return false;
        }
        bool succeeded = true;
        // 後処理のシェーダーが読む値（画面全体へ掛ける効果とブルーム）。使っていない間も付けておく（中身は0）。
        D3D11_BUFFER_DESC bufferDesc{};
        bufferDesc.ByteWidth = sizeof(PostProcessConstants);
        bufferDesc.Usage = D3D11_USAGE_DEFAULT;
        bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bufferDesc.StructureByteStride = sizeof(float);
        if (FAILED(Device()->CreateBuffer(&bufferDesc, nullptr, s_postProcessBuffer.GetAddressOf()))) {
            LogError("Rendererの初期化で作れませんでした: 定数バッファ（PostProcess）");
            succeeded = false;
        }
        if (!CreateToneMapResources()) {
            succeeded = false;
        }
        CreateFxaaResources();
        CreateBloomResources();
        return succeeded;
    }

    //----------------------------------------------------------------------------
    //! 作った物を手放し、効果・ブルームの調整値・明るさを初めの値へ戻す。
    //----------------------------------------------------------------------------
    void PostProcessRenderer::Dispose() noexcept
    {
        s_toneMapVertexShader.Reset();
        s_toneMapPixelShader.Reset();
        s_toneMapMultisamplePixelShader.Reset();
        s_fxaaPixelShader.Reset();
        s_postSampler.Reset();
        s_screenEffect = ScreenEffect{};
        s_postProcessBuffer.Reset();
        s_screenEffectSampler.Reset();
        s_screenEffectTexture.Reset();
        s_screenEffectEmptyTexture.Reset();
        s_bloomPrefilterPixelShader.Reset();
        s_bloomPrefilterMultisamplePixelShader.Reset();
        s_bloomDownsamplePixelShader.Reset();
        s_bloomUpsamplePixelShader.Reset();
        s_bloomBlendState.Reset();
        s_bloomParameters = BloomParameters{};
        s_brightness = 1.0f;
    }

    //----------------------------------------------------------------------------
    //! トーンマップのシェーダーがあるかを返す。
    //----------------------------------------------------------------------------
    bool PostProcessRenderer::IsAvailable() noexcept
    {
        return s_toneMapPixelShader != nullptr;
    }

    //----------------------------------------------------------------------------
    //! MSAAの画像用のトーンマップがあるかを返す。
    //----------------------------------------------------------------------------
    bool PostProcessRenderer::IsMultisampleAvailable() noexcept
    {
        return s_toneMapMultisamplePixelShader != nullptr;
    }

    //----------------------------------------------------------------------------
    //! sourceを、destinationへ写す（ブルーム → トーンマップ → 画面全体の効果 → 描画設定がFXAAならFXAA）。
    //! @detail 露出は Renderer::GetExposure を読む。写す先は、sourceと同じ大きさ。
    //! 描いた後は、t0・t7・t9を外す（シェーダー・ブレンド・深度は呼ぶ側が戻す。ビューポートは写す先の全体）。
    //----------------------------------------------------------------------------
    void PostProcessRenderer::Resolve(ID3D11ShaderResourceView* source, bool isMultisampled, HdrColorTarget* sourceOwner,
        ID3D11RenderTargetView* destination, ID3D11DepthStencilView* depth)
    {
        // 後処理の値（パス用の箱）：露出・画面全体へ掛ける効果・ブルームのしきい値。ブルームのシェーダーも読むので、先に送る。
        // 効果が無い間は、トーンマップのシェーダーが最初の分岐で抜ける。
        PostProcessConstants constants{};
        constants.Damage = s_screenEffect.Damage;
        constants.Flash = s_screenEffect.Flash;
        constants.Desaturation = s_screenEffect.Desaturation;
        constants.Pulse = s_screenEffect.Pulse;
        constants.Fade = s_screenEffect.Fade;
        constants.EdgeWidth = s_screenEffect.EdgeWidth;
        constants.OverlayWeight = s_screenEffect.OverlayWeight;
        constants.DirectionStrength = s_screenEffect.DirectionStrength;
        constants.DirectionX = s_screenEffect.DirectionX;
        constants.DirectionY = s_screenEffect.DirectionY;
        constants.Enabled = s_screenEffect.IsActive() ? 1.0f : 0.0f;
        constants.OverlaySpread = s_screenEffect.OverlaySpread;
        constants.Tint = s_screenEffect.Tint;
        constants.EdgeStrength = s_screenEffect.EdgeStrength;
        constants.EdgeReach = s_screenEffect.EdgeReach;
        const BloomParameters& bloomParameters = s_bloomParameters;
        const float knee = (std::max)(bloomParameters.Threshold * bloomParameters.Softness, 1.0e-5f);
        constants.BloomThreshold = bloomParameters.Threshold;
        constants.BloomKneeStart = bloomParameters.Threshold - knee;
        constants.BloomKneeWidth = knee * 2.0f;
        constants.BloomKneeScale = 0.25f / knee;
        constants.Exposure = Renderer::GetExposure();
        constants.Brightness = s_brightness;
        if (s_postProcessBuffer) {
            Context()->UpdateSubresource(s_postProcessBuffer.Get(), 0, nullptr, &constants, 0, 0);
            Context()->PSSetConstantBuffers(PostProcessConstantSlot, 1, s_postProcessBuffer.GetAddressOf());
        }
        // ブルーム：描画設定が入で、強さが0より大きい時だけ。トーンマップの前に、縮小した段へにじんだ光を描いておく。
        // 描けた時だけ、トーンマップが光を足す強さを送り直す（描けなければ0のまま。トーンマップは光を読まない）。
        ID3D11ShaderResourceView* bloom = nullptr;
        if (s_postProcessBuffer && GraphicsSettings::Instance().Get().BloomEnabled && bloomParameters.Intensity > 0.0f &&
            sourceOwner) {
            bloom = RenderBloom(source, isMultisampled, *sourceOwner);
            if (bloom) {
                constants.BloomIntensity = bloomParameters.Intensity;
                Context()->UpdateSubresource(s_postProcessBuffer.Get(), 0, nullptr, &constants, 0, 0);
            }
        }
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
        // 画面全体の効果で重ねる画像（無ければ透明な画像）と、にじんだ光を付ける。
        ID3D11ShaderResourceView* overlay =
            s_screenEffectTexture ? s_screenEffectTexture.Get() : s_screenEffectEmptyTexture.Get();
        Context()->PSSetShaderResources(7, 1, &overlay);
        Context()->PSSetShaderResources(BloomTextureSlot, 1, &bloom);
        if (s_screenEffectSampler) {
            Context()->PSSetSamplers(4, 1, s_screenEffectSampler.GetAddressOf());
        }
        Context()->Draw(3, 0);
        ID3D11ShaderResourceView* none = nullptr;
        Context()->PSSetShaderResources(7, 1, &none);
        // にじんだ光の段は、次のフレームで描く先にするので外す。
        Context()->PSSetShaderResources(BloomTextureSlot, 1, &none);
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

    //----------------------------------------------------------------------------
    //! 画面全体へ掛ける効果を決める。
    //! @detail 次の写す時から効く。EdgeWidth は 0〜1 でなく、決まった範囲へ収める（数でない値は初期値）。
    //----------------------------------------------------------------------------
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

    //----------------------------------------------------------------------------
    //! 効果で重ねる画像を決める。
    //! @detail PostProcessRendererが参照を持つ。
    //----------------------------------------------------------------------------
    void PostProcessRenderer::SetScreenEffectTexture(ID3D11ShaderResourceView* texture) noexcept
    {
        s_screenEffectTexture = texture;
    }

    //----------------------------------------------------------------------------
    //! 画面全体へ掛ける効果を消す。
    //! @detail 次の写す時から効く。
    //----------------------------------------------------------------------------
    void PostProcessRenderer::ClearScreenEffect() noexcept
    {
        s_screenEffect = ScreenEffect{};
    }

    //----------------------------------------------------------------------------
    //! 画面全体へ掛ける効果を返す。
    //----------------------------------------------------------------------------
    const ScreenEffect& PostProcessRenderer::GetScreenEffect() noexcept
    {
        return s_screenEffect;
    }

    //----------------------------------------------------------------------------
    //! ブルームの調整値を、使える範囲に収めて設定する。
    //! @detail 次の写す時から効く。
    //----------------------------------------------------------------------------
    void PostProcessRenderer::SetBloomParameters(const BloomParameters& parameters) noexcept
    {
        const BloomParameters defaults{};
        const auto clamp = [](float value, float minimum, float maximum, float fallback) {
            return std::isfinite(value) ? std::clamp(value, minimum, maximum) : fallback;
        };
        s_bloomParameters.Intensity = clamp(parameters.Intensity, 0.0f, 4.0f, defaults.Intensity);
        s_bloomParameters.Threshold = clamp(parameters.Threshold, 0.0f, 20.0f, defaults.Threshold);
        s_bloomParameters.Softness = clamp(parameters.Softness, 0.0f, 1.0f, defaults.Softness);
        s_bloomParameters.Scatter = clamp(parameters.Scatter, 0.0f, 1.0f, defaults.Scatter);
    }

    //----------------------------------------------------------------------------
    //! ブルームの調整値を返す。
    //----------------------------------------------------------------------------
    const BloomParameters& PostProcessRenderer::GetBloomParameters() noexcept
    {
        return s_bloomParameters;
    }

    //----------------------------------------------------------------------------
    //! 遊ぶ人が決める明るさを設定する。
    //! @detail トーンマップと画面全体の効果の後、sRGBへ直す前に、色を (1 ÷ 明るさ) 乗する。
    //! 1なら何もしない。大きいほど暗い所を持ち上げ、白（1）は白のまま。ImGuiで描く画面の字・メニューには掛からない。
    //! MinimumBrightness〜MaximumBrightness へ収める（数でない値は1）。次の写す時から効く。
    //----------------------------------------------------------------------------
    void PostProcessRenderer::SetBrightness(float brightness) noexcept
    {
        s_brightness = std::isfinite(brightness) ? std::clamp(brightness, MinimumBrightness, MaximumBrightness) : 1.0f;
    }

    //----------------------------------------------------------------------------
    //! 遊ぶ人が決める明るさを返す。
    //----------------------------------------------------------------------------
    float PostProcessRenderer::GetBrightness() noexcept
    {
        return s_brightness;
    }

    //----------------------------------------------------------------------------
    //! ブルームのシェーダーを用意できたかを返す。
    //----------------------------------------------------------------------------
    bool PostProcessRenderer::IsBloomAvailable() noexcept
    {
        return s_bloomPrefilterPixelShader != nullptr;
    }
} // namespace Engine
