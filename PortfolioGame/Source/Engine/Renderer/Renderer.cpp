#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <d3dcompiler.h>
#include <dwmapi.h>
#include <dxgi1_6.h>
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "dxgi.lib")

// ノートPCの「内蔵GPUと外付けGPUを切り替える仕組み」（NVIDIA Optimus・AMD の切り替え）へ、外付けの方で動かしてほしいと伝える印。
// 実行ファイルがこの名前の値を書き出していると、ドライバーが高性能なGPUを選ぶ。下のDXGIでの選び方と合わせて使う
// （DXGIで選べない古いWindowsや、ドライバーの設定で選ばれる場合のため）。
extern "C" {
    __declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#include "renderer.h"
#include "GraphicsSettings.h"
#include "ReflectionProbeRenderer.h"
#include "AmbientOcclusionRenderer.h"
#include "../Utility/FrameProfiler.h"
#include "../Utility/Debug.h"
#include "../Application/Application.h"
#include "../Resource/Material/MaterialResource.h"

namespace Engine {
    //------------------------------------------------------------------------------
// スタティックメンバ変数の初期化
//------------------------------------------------------------------------------

    D3D_FEATURE_LEVEL       Renderer::m_FeatureLevel = D3D_FEATURE_LEVEL_11_0;

    ComPtr<ID3D11Device> Renderer::m_Device;
    ComPtr<ID3D11DeviceContext> Renderer::m_DeviceContext;
    ComPtr<IDXGISwapChain> Renderer::m_SwapChain;
    ComPtr<ID3D11RenderTargetView> Renderer::m_RenderTargetView;
    ComPtr<ID3D11DepthStencilView> Renderer::m_DepthStencilView;

    ComPtr<ID3D11Buffer> Renderer::m_WorldBuffer;
    ComPtr<ID3D11Buffer> Renderer::m_ViewBuffer;
    ComPtr<ID3D11Buffer> Renderer::m_ProjectionBuffer;
    ComPtr<ID3D11Buffer> Renderer::m_MaterialBuffer;
    ComPtr<ID3D11Buffer> Renderer::m_LightBuffer;
    ComPtr<ID3D11Buffer> Renderer::m_BoneBuffer;
    ComPtr<ID3D11Buffer> Renderer::m_ShadowBuffer;
    ComPtr<ID3D11Texture2D> Renderer::m_ShadowTexture;
    ComPtr<ID3D11DepthStencilView> Renderer::m_ShadowDepthView;
    ComPtr<ID3D11ShaderResourceView> Renderer::m_ShadowResourceView;
    ComPtr<ID3D11Texture2D> Renderer::m_ShadowStaticTexture;
    ComPtr<ID3D11DepthStencilView> Renderer::m_ShadowStaticDepthView;
    ComPtr<ID3D11ShaderResourceView> Renderer::m_ShadowStaticResourceView;
    ComPtr<ID3D11VertexShader> Renderer::m_ShadowRestoreVertexShader;
    ComPtr<ID3D11PixelShader> Renderer::m_ShadowRestorePixelShader;
    ComPtr<ID3D11DepthStencilState> Renderer::m_DepthStateAlwaysWrite;
    ComPtr<ID3D11RasterizerState> Renderer::m_RasterizerState;
    ComPtr<ID3D11RasterizerState> Renderer::m_RasterizerStateScissor;
    uint32_t Renderer::m_ShadowMapSize = 0;
    uint32_t Renderer::m_LocalShadowMapSize = 0;
    Matrix4x4 Renderer::m_ShadowView = Matrix4x4::Identity;
    Matrix4x4 Renderer::m_ShadowProjection = Matrix4x4::Identity;
    float Renderer::m_ShadowDepthRange = 1.0f;
    float Renderer::m_ShadowTexelsPerUnit = 1.0f;
    bool Renderer::m_IsShadowPrepared = false;
    bool Renderer::m_IsShadowBaked = false;
    bool Renderer::m_IsStaticShadowPass = false;
    Matrix4x4 Renderer::m_BakedShadowViewProjection = Matrix4x4::Identity;
    uint32_t Renderer::m_BakedShadowSceneVersion = 0;
    std::vector<D3D11_RECT> Renderer::m_ShadowMovingRects;
    uint32_t Renderer::m_AppliedGraphicsVersion = 0;
    ComPtr<ID3D11SamplerState> Renderer::m_ShadowSampler;
    ComPtr<ID3D11SamplerState> Renderer::m_TextureSampler;
    uint32_t Renderer::m_TextureSamplerAnisotropy = 0;
    ComPtr<ID3D11Buffer> Renderer::m_LocalLightBuffer;
    bool Renderer::m_IsDebugLayerRequested = false;
    uint32_t Renderer::m_DebugLayerMessageCount = 0;
    ComPtr<ID3D11Buffer> Renderer::m_ObjectLightBuffer;
    std::array<LocalLightData, 32> Renderer::m_LocalLights;
    uint32_t Renderer::m_LocalLightCount = 0;
    std::array<Renderer::GpuTimingQueries, 6> Renderer::m_GpuTimingQueries;
    uint32_t Renderer::m_GpuTimingFrame = 0;
    int Renderer::m_GpuTimingActive = -1;
    int Renderer::m_GpuOcclusionTimingState = 0;
    ComPtr<ID3D11Texture2D> Renderer::m_LocalShadowTexture;
    std::array<ComPtr<ID3D11DepthStencilView>, 32> Renderer::m_LocalShadowDepthViews;
    ComPtr<ID3D11Texture2D> Renderer::m_LocalShadowStaticTexture;
    std::array<ComPtr<ID3D11DepthStencilView>, 32> Renderer::m_LocalShadowStaticDepthViews;
    std::array<ComPtr<ID3D11ShaderResourceView>, 32> Renderer::m_LocalShadowStaticSliceViews;
    ComPtr<ID3D11PixelShader> Renderer::m_ShadowRestoreArrayPixelShader;
    int Renderer::m_LocalShadowPassSlot = -1;
    bool Renderer::m_IsLocalShadowPassStatic = false;
    ComPtr<ID3D11ShaderResourceView> Renderer::m_LocalShadowResourceView;
    ComPtr<ID3D11ShaderResourceView> Renderer::m_LocalShadowStaticResourceView;
    bool Renderer::m_IsShadowMapBound = false;
    std::array<bool, 32> Renderer::m_LocalShadowSlotUsed{};
    uint32_t Renderer::m_StaticSceneVersion = 1;

    ComPtr<ID3D11DepthStencilState> Renderer::m_DepthStateEnable;
    ComPtr<ID3D11DepthStencilState> Renderer::m_DepthStateReadOnly;
    ComPtr<ID3D11DepthStencilState> Renderer::m_DepthStateDisable;

    ComPtr<ID3D11BlendState> Renderer::m_BlendState[MAX_BLENDSTATE];

    LIGHT Renderer::m_Light;
    Matrix4x4 Renderer::m_CurrentViewMatrix = Matrix4x4::Identity;
    Matrix4x4 Renderer::m_CurrentProjectionMatrix = Matrix4x4::Identity;
    Matrix4x4 Renderer::m_OverrideViewMatrix = Matrix4x4::Identity;
    Matrix4x4 Renderer::m_OverrideProjectionMatrix = Matrix4x4::Identity;
    bool Renderer::m_HasCameraOverride = false;
    bool Renderer::m_IsShadowPass = false;
    bool Renderer::m_IsDepthPrepass = false;
    bool Renderer::m_IsProbeCapture = false;
    bool Renderer::m_IsVSyncEnabled = true;
    bool Renderer::m_WaitsInPresent = true;
    const void* Renderer::m_BoundShader = nullptr;
    bool Renderer::m_IsBoundShaderDepthOnly = false;
    const void* Renderer::m_BoundTexture[Renderer::CachedTextureSlots] = {};
    bool Renderer::m_HasBoundTexture[Renderer::CachedTextureSlots] = {};
    bool Renderer::m_HasLastMaterial = false;
    Vector4 Renderer::m_FrustumPlanes[6];
    bool Renderer::m_IsFrustumDirty = true;
    Matrix4x4 Renderer::m_SavedViewMatrix = Matrix4x4::Identity;
    Matrix4x4 Renderer::m_SavedProjectionMatrix = Matrix4x4::Identity;
    bool Renderer::m_IsShadowEnabled = true;
    float Renderer::m_ShadowStrength = 1.0f;
    bool Renderer::m_IsHighPerformanceGpuPreferred = true;
    uint32_t Renderer::m_BackBufferWidth = 0;
    uint32_t Renderer::m_BackBufferHeight = 0;
    HdrColorTarget Renderer::m_SceneColor;
    ComPtr<ID3D11VertexShader> Renderer::m_ToneMapVertexShader;
    ComPtr<ID3D11PixelShader> Renderer::m_ToneMapPixelShader;
    ComPtr<ID3D11PixelShader> Renderer::m_ToneMapMultisamplePixelShader;
    ComPtr<ID3D11PixelShader> Renderer::m_FxaaPixelShader;
    ComPtr<ID3D11SamplerState> Renderer::m_PostSampler;
    ComPtr<ID3D11Buffer> Renderer::m_CameraBuffer;
    float Renderer::m_Exposure = 1.0f;
    ScreenEffect Renderer::m_ScreenEffect;
    ComPtr<ID3D11Buffer> Renderer::m_ScreenEffectBuffer;
    ComPtr<ID3D11SamplerState> Renderer::m_ScreenEffectSampler;
    ComPtr<ID3D11ShaderResourceView> Renderer::m_ScreenEffectTexture;
    ComPtr<ID3D11ShaderResourceView> Renderer::m_ScreenEffectEmptyTexture;
    ID3D11ShaderResourceView* Renderer::m_ResolveSource = nullptr;
    ID3D11RenderTargetView* Renderer::m_ResolveDestination = nullptr;
    ID3D11DepthStencilView* Renderer::m_ResolveDepth = nullptr;
    bool Renderer::m_IsResolveSourceMultisampled = false;
    HdrColorTarget* Renderer::m_ResolveTarget = nullptr;

    namespace {
        // HLSLのCameraBuffer(b9)と同じ並び。
        struct CameraConstants {
            Vector3 CameraPosition;		// このフレームのカメラの位置（ワールド）
            float Exposure;				// HDRの明るさに掛ける倍率（トーンマップの前）
        };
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
        // HLSLのShadowBuffer(b6)と同じ並び。
        struct ShadowConstants {
            Matrix4x4 LightViewProjection;	// ワールドの位置を、光から見た画面の位置へ直す行列
            float Enable;					// 1なら影を付ける。0ならシャドウマップを読まない
            float Strength;					// 影の濃さ（0〜1）
            float TexelSize;				// シャドウマップ1画素の幅（UVで）
            float DepthBias;				// 自分の面を自分の影にしないための、距離の余裕（深度の値で）
            float NormalOffset;				// 比べる位置を、面の外向きへずらす距離（ワールド単位）
            float FilterTaps;				// 影の縁をならすために比べる数（1・4・9。描画設定）
            float FilterFadeDistance;		// カメラからこれより遠い画素は1か所だけ比べる（0なら減らさない。描画設定）
            float LocalTexelSize;			// 明かりごとの影の地図1画素の幅（UVで）
            float LocalFilterTaps;			// 明かりごとの影で、縁をならすために比べる数（1・4。描画設定）
            Vector3 CameraPosition;			// カメラの位置（遠い画素のならしを減らすために、距離を測る）
        };
        // HLSLのLocalLightBuffer(b7)と同じ並び。
        struct LocalLightConstants {
            int32_t Count;
            int32_t Padding[3];
            LocalLightData Lights[Renderer::MaxLocalLights];
        };
        // GPUを、DXGIに「性能の高い順」（または「消費電力の低い順」）で並べさせて、先頭のハードウェアのGPUを返す。
        // 並べられない（古いWindows）・見つからない時はnullptr（Windowsの既定のGPUで作る）。
        ComPtr<IDXGIAdapter1> FindAdapter(DXGI_GPU_PREFERENCE preference)
        {
            ComPtr<IDXGIFactory1> factory;
            ComPtr<IDXGIFactory6> factory6;
            if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(factory.GetAddressOf()))) ||
                FAILED(factory.As(&factory6))) {
                return nullptr;
            }
            for (UINT index = 0;; ++index) {
                ComPtr<IDXGIAdapter1> adapter;
                if (FAILED(factory6->EnumAdapterByGpuPreference(index, preference,
                    __uuidof(IDXGIAdapter1), reinterpret_cast<void**>(adapter.GetAddressOf())))) {
                    return nullptr;
                }
                DXGI_ADAPTER_DESC1 description{};
                // ソフトウェアで描く物（Microsoft Basic Render Driver）は使わない。
                if (SUCCEEDED(adapter->GetDesc1(&description)) && !(description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
                    return adapter;
                }
            }
        }

        // デバッグ層の知らせの受け口（--gpudebug の時だけある）と、もう出した知らせの番号。
        ComPtr<ID3D11InfoQueue> g_debugInfoQueue;
        std::vector<int> g_reportedDebugMessages;
        // HLSLのObjectLightBuffer(b8)と同じ並び。
        struct ObjectLightConstants {
            int32_t Count;		// 調べる明かりの数。負なら、全部の明かりを調べる
            int32_t Padding[3];
            int32_t Indices[Renderer::MaxObjectLights];	// 明かりの番号（LocalLightsの添字）
        };
        // 最後に送った物ごとの明かりの一覧（同じ中身なら送り直さない）。
        ObjectLightConstants g_lastObjectLights{ -2, {}, {} };
        // 余裕は、ワールド単位で決めて、光の描画距離で割って深度の値へ直す。
        constexpr float ShadowDepthBiasUnits = 1.5f;
        constexpr float ShadowNormalOffsetUnits = 1.5f;
        // 光の位置を、影を落とす範囲の球からさらにこれだけ離す（範囲の外の高い物の影も入るように）。
        constexpr float ShadowLightMargin = 200.0f;

        // 描画先の左上を原点とし、全体を覆うビューポートを設定する。
        // 今のビューポートの高さ（画面上での物の大きさを画素で出すために覚える）。
        float g_viewportHeight = 720.0f;
        // 最後に送った材質（同じ中身なら送り直さない）。
        Resource::MaterialData g_lastMaterial{};

        void SetFullViewport(ID3D11DeviceContext* context, uint32_t width, uint32_t height)
        {
            g_viewportHeight = static_cast<float>(height);
            D3D11_VIEWPORT viewport{};
            viewport.Width = static_cast<FLOAT>(width);
            viewport.Height = static_cast<FLOAT>(height);
            viewport.MinDepth = 0.0f;
            viewport.MaxDepth = 1.0f;
            viewport.TopLeftX = 0.0f;
            viewport.TopLeftY = 0.0f;
            context->RSSetViewports(1, &viewport);
        }

        // 深度Buffer（D32_FLOAT）とそのViewを作る。sampleCountは、一緒に使う色の画像の標本の数（MSAAでなければ1）。
        bool CreateDepthBuffer(ID3D11Device* device, uint32_t width, uint32_t height, ComPtr<ID3D11DepthStencilView>& view,
            uint32_t sampleCount = 1)
        {
            D3D11_TEXTURE2D_DESC textureDesc{};
            textureDesc.Width = width;
            textureDesc.Height = height;
            textureDesc.MipLevels = 1;
            textureDesc.ArraySize = 1;
            textureDesc.Format = DXGI_FORMAT_D32_FLOAT;
            textureDesc.SampleDesc.Count = sampleCount;
            textureDesc.Usage = D3D11_USAGE_DEFAULT;
            textureDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
            ComPtr<ID3D11Texture2D> texture;
            if (FAILED(device->CreateTexture2D(&textureDesc, nullptr, texture.GetAddressOf()))) {
                return false;
            }
            D3D11_DEPTH_STENCIL_VIEW_DESC viewDesc{};
            viewDesc.Format = textureDesc.Format;
            viewDesc.ViewDimension = sampleCount > 1 ? D3D11_DSV_DIMENSION_TEXTURE2DMS : D3D11_DSV_DIMENSION_TEXTURE2D;
            return SUCCEEDED(device->CreateDepthStencilView(texture.Get(), &viewDesc, view.ReleaseAndGetAddressOf()));
        }
    }

    // -----------------------------------------------------------------------------
    // HdrColorTarget（3Dを描く途中の、頭打ちにしない色の画像）
    // -----------------------------------------------------------------------------
    bool HdrColorTarget::Ensure(uint32_t width, uint32_t height, DXGI_FORMAT format, uint32_t sampleCount)
    {
        sampleCount = (std::max)(sampleCount, 1u);
        if (RenderTargetView && Width == width && Height == height && Format == format && SampleCount == sampleCount) {
            return true;
        }
        Release();
        ID3D11Device* device = Renderer::GetDevice();
        if (!device || width == 0 || height == 0) {
            return false;
        }
        D3D11_TEXTURE2D_DESC textureDesc{};
        textureDesc.Width = width;
        textureDesc.Height = height;
        textureDesc.MipLevels = 1;
        textureDesc.ArraySize = 1;
        textureDesc.Format = format;
        textureDesc.SampleDesc.Count = sampleCount;
        textureDesc.Usage = D3D11_USAGE_DEFAULT;
        textureDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        // Viewの形（Texture2DかTexture2DMSか）は、画像の標本の数から決まる（descにnullptrを渡す）。
        if (FAILED(device->CreateTexture2D(&textureDesc, nullptr, Texture.GetAddressOf())) ||
            FAILED(device->CreateRenderTargetView(Texture.Get(), nullptr, RenderTargetView.GetAddressOf())) ||
            FAILED(device->CreateShaderResourceView(Texture.Get(), nullptr, ShaderResourceView.GetAddressOf())) ||
            !CreateDepthBuffer(device, width, height, DepthStencilView, sampleCount)) {
            Release();
            return false;
        }
        Width = width;
        Height = height;
        Format = format;
        SampleCount = sampleCount;
        return true;
    }

    bool HdrColorTarget::EnsurePostImage()
    {
        if (PostRenderTargetView) {
            return true;
        }
        ID3D11Device* device = Renderer::GetDevice();
        if (!device || !RenderTargetView) {
            return false;
        }
        D3D11_TEXTURE2D_DESC textureDesc{};
        textureDesc.Width = Width;
        textureDesc.Height = Height;
        textureDesc.MipLevels = 1;
        textureDesc.ArraySize = 1;
        textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        textureDesc.SampleDesc.Count = 1;
        textureDesc.Usage = D3D11_USAGE_DEFAULT;
        textureDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device->CreateTexture2D(&textureDesc, nullptr, PostTexture.GetAddressOf())) ||
            FAILED(device->CreateRenderTargetView(PostTexture.Get(), nullptr, PostRenderTargetView.GetAddressOf())) ||
            FAILED(device->CreateShaderResourceView(PostTexture.Get(), nullptr, PostShaderResourceView.GetAddressOf()))) {
            PostShaderResourceView.Reset();
            PostRenderTargetView.Reset();
            PostTexture.Reset();
            return false;
        }
        return true;
    }

    bool HdrColorTarget::EnsureOcclusionImages()
    {
        if (PrepassDepthView && OcclusionRenderTargetView[0] && OcclusionRenderTargetView[1]) {
            return true;
        }
        ID3D11Device* device = Renderer::GetDevice();
        if (!device || !RenderTargetView) {
            return false;
        }
        // 深度は、書く時はD32、読む時はR32として扱う（影の地図と同じ作り）。
        D3D11_TEXTURE2D_DESC depthDesc{};
        depthDesc.Width = Width;
        depthDesc.Height = Height;
        depthDesc.MipLevels = 1;
        depthDesc.ArraySize = 1;
        depthDesc.Format = DXGI_FORMAT_R32_TYPELESS;
        depthDesc.SampleDesc.Count = 1;
        depthDesc.Usage = D3D11_USAGE_DEFAULT;
        depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
        D3D11_DEPTH_STENCIL_VIEW_DESC depthViewDesc{};
        depthViewDesc.Format = DXGI_FORMAT_D32_FLOAT;
        depthViewDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        D3D11_SHADER_RESOURCE_VIEW_DESC depthResourceDesc{};
        depthResourceDesc.Format = DXGI_FORMAT_R32_FLOAT;
        depthResourceDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        depthResourceDesc.Texture2D.MipLevels = 1;
        bool isCreated =
            SUCCEEDED(device->CreateTexture2D(&depthDesc, nullptr, PrepassDepthTexture.ReleaseAndGetAddressOf())) &&
            SUCCEEDED(device->CreateDepthStencilView(PrepassDepthTexture.Get(), &depthViewDesc, PrepassDepthView.ReleaseAndGetAddressOf())) &&
            SUCCEEDED(device->CreateShaderResourceView(PrepassDepthTexture.Get(), &depthResourceDesc,
                PrepassDepthResourceView.ReleaseAndGetAddressOf()));
        D3D11_TEXTURE2D_DESC occlusionDesc{};
        occlusionDesc.Width = Width;
        occlusionDesc.Height = Height;
        occlusionDesc.MipLevels = 1;
        occlusionDesc.ArraySize = 1;
        occlusionDesc.Format = DXGI_FORMAT_R8_UNORM;
        occlusionDesc.SampleDesc.Count = 1;
        occlusionDesc.Usage = D3D11_USAGE_DEFAULT;
        occlusionDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        for (int index = 0; index < 2 && isCreated; ++index) {
            isCreated =
                SUCCEEDED(device->CreateTexture2D(&occlusionDesc, nullptr, OcclusionTexture[index].ReleaseAndGetAddressOf())) &&
                SUCCEEDED(device->CreateRenderTargetView(OcclusionTexture[index].Get(), nullptr,
                    OcclusionRenderTargetView[index].ReleaseAndGetAddressOf())) &&
                SUCCEEDED(device->CreateShaderResourceView(OcclusionTexture[index].Get(), nullptr,
                    OcclusionShaderResourceView[index].ReleaseAndGetAddressOf()));
        }
        if (!isCreated) {
            ReleaseOcclusionImages();
        }
        return isCreated;
    }

    void HdrColorTarget::ReleaseOcclusionImages() noexcept
    {
        for (int index = 0; index < 2; ++index) {
            OcclusionShaderResourceView[index].Reset();
            OcclusionRenderTargetView[index].Reset();
            OcclusionTexture[index].Reset();
        }
        PrepassDepthResourceView.Reset();
        PrepassDepthView.Reset();
        PrepassDepthTexture.Reset();
    }

    void HdrColorTarget::Release() noexcept
    {
        ReleaseOcclusionImages();
        PostShaderResourceView.Reset();
        PostRenderTargetView.Reset();
        PostTexture.Reset();
        DepthStencilView.Reset();
        ShaderResourceView.Reset();
        RenderTargetView.Reset();
        Texture.Reset();
        Width = 0;
        Height = 0;
        Format = DXGI_FORMAT_UNKNOWN;
        SampleCount = 0;
    }

    // -----------------------------------------------------------------------------
    // RenderTarget（オフスクリーンの描画先）
    // -----------------------------------------------------------------------------
    bool RenderTarget::Resize(uint32_t width, uint32_t height)
    {
        width = (std::max)(width, 1u);
        height = (std::max)(height, 1u);
        if (m_RenderTargetView && width == m_Width && height == m_Height) {
            return true;
        }
        Release();
        ID3D11Device* device = Renderer::GetDevice();
        if (!device) {
            return false;
        }
        D3D11_TEXTURE2D_DESC textureDesc{};
        textureDesc.Width = width;
        textureDesc.Height = height;
        textureDesc.MipLevels = 1;
        textureDesc.ArraySize = 1;
        textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        textureDesc.SampleDesc.Count = 1;
        textureDesc.Usage = D3D11_USAGE_DEFAULT;
        textureDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device->CreateTexture2D(&textureDesc, nullptr, m_Texture.GetAddressOf())) ||
            FAILED(device->CreateRenderTargetView(m_Texture.Get(), nullptr, m_RenderTargetView.GetAddressOf())) ||
            FAILED(device->CreateShaderResourceView(m_Texture.Get(), nullptr, m_ShaderResourceView.GetAddressOf())) ||
            !CreateDepthBuffer(device, width, height, m_DepthStencilView)) {
            Release();
            return false;
        }
        m_Width = width;
        m_Height = height;
        return true;
    }

    void RenderTarget::Release() noexcept
    {
        m_HdrColor.Release();
        m_DepthStencilView.Reset();
        m_ShaderResourceView.Reset();
        m_RenderTargetView.Reset();
        m_Texture.Reset();
        m_Width = 0;
        m_Height = 0;
    }

    //------------------------------------------------------------------------------
    // Renderer クラスの各関数の実装
    //------------------------------------------------------------------------------

    /**
     * @brief Renderer の初期化処理を行います。
     *
     * Direct3D デバイスとスワップチェーンの作成、レンダーターゲットビュー、デプスステンシルビュー、
     * ビューポート、ラスタライザ、ブレンドステート、深度ステンシルステート、サンプラーステート、
     * 定数バッファの生成、初期ライトおよびマテリアルの設定などを実施します。
     */
    bool Renderer::Init()
    {
        HRESULT hr = S_OK;
		// 作成に失敗したら、どれが作れなかったかをログに出して止める（nullのStateのまま描画へ進まない）。
        bool succeeded = true;
        const auto check = [&succeeded](HRESULT result, const char* name) {
            if (FAILED(result)) {
                LogError(std::string("Rendererの初期化で作れませんでした: ") + name);
                succeeded = false;
            }
        };

		// SwapChainはWindowへ表示するBackBufferと、GPUのDevice／Contextをまとめて作る。
        DXGI_SWAP_CHAIN_DESC swapChainDesc{};
        swapChainDesc.BufferCount = 1;
        swapChainDesc.BufferDesc.Width = Application::GetScreenWidth();
        swapChainDesc.BufferDesc.Height = Application::GetScreenHeight();
        swapChainDesc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        swapChainDesc.BufferDesc.RefreshRate.Numerator = 60;
        swapChainDesc.BufferDesc.RefreshRate.Denominator = 1;
        swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swapChainDesc.OutputWindow = Application::GetWindowHandle();
        swapChainDesc.SampleDesc.Count = 1;
        swapChainDesc.SampleDesc.Quality = 0;
        swapChainDesc.Windowed = TRUE;

        UINT deviceFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        if (m_IsDebugLayerRequested) {
            deviceFlags |= D3D11_CREATE_DEVICE_DEBUG;
        }
        // 描くGPU。高性能な方（外付けのNVIDIA・AMD）を選ぶ。--igpu の時は、消費電力の低い方（ノートPCでは内蔵GPU）を選ぶ
        // （上の印があると、Windowsの既定のGPUも外付けになるので、内蔵GPUもはっきり指定する）。
        // GPUを指定する時は、種類を UNKNOWN にする決まり。
        ComPtr<IDXGIAdapter1> adapter = FindAdapter(
            m_IsHighPerformanceGpuPreferred ? DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE : DXGI_GPU_PREFERENCE_MINIMUM_POWER);
        const D3D_DRIVER_TYPE driverType = adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE;
        hr = D3D11CreateDeviceAndSwapChain(
            adapter.Get(), driverType, nullptr, deviceFlags,
            nullptr, 0, D3D11_SDK_VERSION, &swapChainDesc,
            m_SwapChain.GetAddressOf(),
            m_Device.GetAddressOf(),
            &m_FeatureLevel,
            m_DeviceContext.GetAddressOf());
        if (FAILED(hr) && m_IsDebugLayerRequested) {
            // デバッグ層が入っていないPC（Windowsの「グラフィックス ツール」が無い）。付けずに作り直す。
            LogWarning("Direct3Dのデバッグ層を使えませんでした（Windowsのオプション機能「グラフィックス ツール」が要ります）。付けずに起動します。");
            m_IsDebugLayerRequested = false;
            hr = D3D11CreateDeviceAndSwapChain(
                adapter.Get(), driverType, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                nullptr, 0, D3D11_SDK_VERSION, &swapChainDesc,
                m_SwapChain.ReleaseAndGetAddressOf(),
                m_Device.ReleaseAndGetAddressOf(),
                &m_FeatureLevel,
                m_DeviceContext.ReleaseAndGetAddressOf());
        }
        if (SUCCEEDED(hr) && m_IsDebugLayerRequested && m_Device) {
            if (SUCCEEDED(m_Device.As(&g_debugInfoQueue))) {
                // 「知らせが0件」が、本当に問題が無いからなのか、受け取れていないだけなのかを見分けるため、
                // わざと間違った呼び出し（大きさ0のバッファを作る。失敗するだけで害は無い）を1回して、知らせが届く事を確かめる。
                D3D11_BUFFER_DESC invalidDesc{};
                ComPtr<ID3D11Buffer> unused;
                m_Device->CreateBuffer(&invalidDesc, nullptr, unused.GetAddressOf());
                const bool receives = g_debugInfoQueue->GetNumStoredMessages() > 0;
                g_debugInfoQueue->ClearStoredMessages();
                if (receives) {
                    LogInfo("Direct3Dのデバッグ層を付けて起動しました（知らせを受け取れる事を確かめた。知らせはログへ出ます）。");
                }
                else {
                    LogWarning("Direct3Dのデバッグ層を付けましたが、知らせを受け取れていません（わざと起こした間違いが届かない）。");
                    g_debugInfoQueue.Reset();
                }
            }
        }

        if (FAILED(hr) && adapter) {
            // 選んだGPUで作れなかった時は、Windowsの既定のGPUで作り直す。
            LogWarning("高性能なGPUでDirect3Dを作れませんでした。Windowsの既定のGPUで起動します。");
            adapter.Reset();
            hr = D3D11CreateDeviceAndSwapChain(
                nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                nullptr, 0, D3D11_SDK_VERSION, &swapChainDesc,
                m_SwapChain.ReleaseAndGetAddressOf(),
                m_Device.ReleaseAndGetAddressOf(),
                &m_FeatureLevel,
                m_DeviceContext.ReleaseAndGetAddressOf());
        }
        if (FAILED(hr) || !m_SwapChain || !m_Device) {
            LogError("Direct3D 11 のデバイスとスワップチェーンを作れませんでした。");
            return false;
        }
        LogInfo("描くGPU: " + GetAdapterName());
        // Alt+Enter で DXGI が勝手にフルスクリーンを切り替えないようにする（画面への出し方は描画設定で決め、Game が合わせる）。
        {
            ComPtr<IDXGIFactory> factory;
            if (SUCCEEDED(m_SwapChain->GetParent(__uuidof(IDXGIFactory), reinterpret_cast<void**>(factory.GetAddressOf())))) {
                factory->MakeWindowAssociation(Application::GetWindowHandle(), DXGI_MWA_NO_ALT_ENTER);
            }
        }

		// BackBufferの描画先と、同じ大きさの深度Bufferを作り、描画先とビューポートに設定する。
        if (!CreateBackBufferViews(swapChainDesc.BufferDesc.Width, swapChainDesc.BufferDesc.Height)) {
            LogError("BackBufferの描画先を作れませんでした。");
            return false;
        }
        BindBackBuffer();


        // --- ラスタライザステート設定 ---
        D3D11_RASTERIZER_DESC rasterizerDesc{};
        rasterizerDesc.FillMode = D3D11_FILL_SOLID;
        rasterizerDesc.CullMode = D3D11_CULL_BACK;
        rasterizerDesc.DepthClipEnable = TRUE;

        check(m_Device->CreateRasterizerState(&rasterizerDesc, m_RasterizerState.GetAddressOf()), "RasterizerState");
        m_DeviceContext->RSSetState(m_RasterizerState.Get());

		// 不透明・Alpha・加算・減算を切り替えられるBlend Stateを事前生成する。
        D3D11_BLEND_DESC BlendDesc{};
        BlendDesc.AlphaToCoverageEnable = FALSE;
        BlendDesc.IndependentBlendEnable = TRUE;
        BlendDesc.RenderTarget[0].BlendEnable = FALSE;
        BlendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        BlendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        BlendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        BlendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        BlendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
        BlendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        BlendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

        check(m_Device->CreateBlendState(&BlendDesc, m_BlendState[0].GetAddressOf()), "BlendState（不透明）");
        BlendDesc.RenderTarget[0].BlendEnable = TRUE;
        check(m_Device->CreateBlendState(&BlendDesc, m_BlendState[1].GetAddressOf()), "BlendState（Alpha）");

        BlendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
        check(m_Device->CreateBlendState(&BlendDesc, m_BlendState[2].GetAddressOf()), "BlendState（加算）");

        BlendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_REV_SUBTRACT;
        check(m_Device->CreateBlendState(&BlendDesc, m_BlendState[3].GetAddressOf()), "BlendState（減算）");

        SetBlendState(BS_ALPHABLEND);

        // --- 深度ステンシルステートの設定 ---
        D3D11_DEPTH_STENCIL_DESC depthStencilDesc{};
        depthStencilDesc.DepthEnable = TRUE;
        depthStencilDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        depthStencilDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        depthStencilDesc.StencilEnable = FALSE;

        check(m_Device->CreateDepthStencilState(&depthStencilDesc, m_DepthStateEnable.GetAddressOf()), "DepthStencilState（書く）");

		// 半透明物は手前・奥の判定だけ行い、後続の描画へ深度を書き込まない。
		depthStencilDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
		check(m_Device->CreateDepthStencilState(&depthStencilDesc, m_DepthStateReadOnly.GetAddressOf()), "DepthStencilState（読むだけ）");

        depthStencilDesc.DepthEnable = FALSE;
        depthStencilDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        check(m_Device->CreateDepthStencilState(&depthStencilDesc, m_DepthStateDisable.GetAddressOf()), "DepthStencilState（使わない）");

        m_DeviceContext->OMSetDepthStencilState(m_DepthStateEnable.Get(), 0);

        // --- サンプラーステート設定（s0。モデルの画像と粒子の画像が読む） ---
        check(CreateTextureSampler(GraphicsSettings::Instance().Get().Anisotropy), "SamplerState");

		// HLSLのregister(b0～b4)と同じSlotへ、行列・Material・LightのBufferを登録する。
        D3D11_BUFFER_DESC bufferDesc{};
        bufferDesc.ByteWidth = sizeof(Matrix4x4);
        bufferDesc.Usage = D3D11_USAGE_DEFAULT;
        bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bufferDesc.CPUAccessFlags = 0;
        bufferDesc.MiscFlags = 0;
        bufferDesc.StructureByteStride = sizeof(float);

        check(m_Device->CreateBuffer(&bufferDesc, nullptr, m_WorldBuffer.GetAddressOf()), "定数バッファ（World）");
        m_DeviceContext->VSSetConstantBuffers(0, 1, m_WorldBuffer.GetAddressOf());

        check(m_Device->CreateBuffer(&bufferDesc, nullptr, m_ViewBuffer.GetAddressOf()), "定数バッファ（View）");
        m_DeviceContext->VSSetConstantBuffers(1, 1, m_ViewBuffer.GetAddressOf());

        check(m_Device->CreateBuffer(&bufferDesc, nullptr, m_ProjectionBuffer.GetAddressOf()), "定数バッファ（Projection）");
        m_DeviceContext->VSSetConstantBuffers(2, 1, m_ProjectionBuffer.GetAddressOf());

        bufferDesc.ByteWidth = sizeof(Resource::MaterialData);
        check(m_Device->CreateBuffer(&bufferDesc, nullptr, m_MaterialBuffer.GetAddressOf()), "定数バッファ（Material）");

        bufferDesc.ByteWidth = sizeof(LIGHT);
        check(m_Device->CreateBuffer(&bufferDesc, nullptr, m_LightBuffer.GetAddressOf()), "定数バッファ（Light）");

        // ボーン行列は描画のたびに全体を書き換えるので、Mapで書くDYNAMICにする。
        D3D11_BUFFER_DESC boneBufferDesc{};
        boneBufferDesc.ByteWidth = sizeof(Matrix4x4) * MaxBoneMatrices;
        boneBufferDesc.Usage = D3D11_USAGE_DYNAMIC;
        boneBufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        boneBufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        check(m_Device->CreateBuffer(&boneBufferDesc, nullptr, m_BoneBuffer.GetAddressOf()), "定数バッファ（Bone）");

        // --- 影（シャドウマップ） ---
        // 同じ画像を「深度の描画先（D32）」と「読むテクスチャ（R32）」の両方に使うので、型を決めない形式で作り、Viewで型を決める。
        bufferDesc.ByteWidth = sizeof(ShadowConstants);
        check(m_Device->CreateBuffer(&bufferDesc, nullptr, m_ShadowBuffer.GetAddressOf()), "定数バッファ（Shadow）");
        const GraphicsSettingsData& graphics = GraphicsSettings::Instance().Get();
        if (!CreateShadowMaps(graphics.ShadowMapSize) || !CreateShadowRestoreResources()) {
            succeeded = false;
        }
        // 比較用のサンプラー：「比べる距離 <= マップの距離」なら1（光が当たる）を、周りの4画素でならして返す。
        // マップの外は一番遠い距離（1）として読ませ、影にしない。
        D3D11_SAMPLER_DESC shadowSamplerDesc{};
        shadowSamplerDesc.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        shadowSamplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_BORDER;
        shadowSamplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_BORDER;
        shadowSamplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
        shadowSamplerDesc.BorderColor[0] = 1.0f;
        shadowSamplerDesc.BorderColor[1] = 1.0f;
        shadowSamplerDesc.BorderColor[2] = 1.0f;
        shadowSamplerDesc.BorderColor[3] = 1.0f;
        shadowSamplerDesc.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
        shadowSamplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
        check(m_Device->CreateSamplerState(&shadowSamplerDesc, m_ShadowSampler.GetAddressOf()), "SamplerState（影）");

        // --- 場所ごとの明かり ---
        // 毎フレーム全体を書き換えるので、Mapで書くDYNAMICにする。
        D3D11_BUFFER_DESC localLightDesc{};
        localLightDesc.ByteWidth = sizeof(LocalLightConstants);
        localLightDesc.Usage = D3D11_USAGE_DYNAMIC;
        localLightDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        localLightDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        check(m_Device->CreateBuffer(&localLightDesc, nullptr, m_LocalLightBuffer.GetAddressOf()), "定数バッファ（LocalLight）");
        bufferDesc.ByteWidth = sizeof(ObjectLightConstants);
        check(m_Device->CreateBuffer(&bufferDesc, nullptr, m_ObjectLightBuffer.GetAddressOf()), "定数バッファ（ObjectLight）");

        // --- 場所ごとの明かりの影 ---
        if (!CreateLocalShadowMaps(graphics.LocalShadowMapSize)) {
            succeeded = false;
        }

        // --- HDRの色をBackBufferへ写す（トーンマップ） ---
        bufferDesc.ByteWidth = sizeof(CameraConstants);
        check(m_Device->CreateBuffer(&bufferDesc, nullptr, m_CameraBuffer.GetAddressOf()), "定数バッファ（Camera）");
        // モデルのピクセルシェーダー（反射の向き）とトーンマップが読む。ビュー行列を変えるたびに送り直す。
        m_DeviceContext->PSSetConstantBuffers(9, 1, m_CameraBuffer.GetAddressOf());
        // トーンマップのシェーダーが読む、画面全体へ掛ける効果の値。使っていない間も付けておく（中身は0）。
        bufferDesc.ByteWidth = sizeof(ScreenEffectConstants);
        check(m_Device->CreateBuffer(&bufferDesc, nullptr, m_ScreenEffectBuffer.GetAddressOf()), "定数バッファ（ScreenEffect）");
        if (!CreateToneMapResources()) {
            succeeded = false;
        }
        CreateFxaaResources();
        m_LocalShadowSlotUsed.fill(false);
        m_AppliedGraphicsVersion = GraphicsSettings::Instance().GetVersion();
        if (!succeeded) {
            return false;
        }

        // --- ライト初期化 ---
        LIGHT light{};
        light.Enable = true;
        light.Direction = Vector4(0.5f, -1.0f, 0.8f, 0.0f);
        light.Direction.Normalize();
        // 光の当たる面が白飛びせず、裏側も沈みすぎない値。ModelLitが使う。
        light.Ambient = Color(0.4f, 0.4f, 0.4f, 1.0f);
        light.AmbientGround = light.Ambient;
        light.Diffuse = Color(0.7f, 0.7f, 0.7f, 1.0f);
        SetLight(light);

        // --- マテリアル初期化 ---
        Resource::MaterialData material{};
        material.Diffuse = Color(1.0f, 1.0f, 1.0f, 1.0f);
        material.Ambient = Color(1.0f, 1.0f, 1.0f, 1.0f);
        SetMaterial(material);

        m_DeviceContext->VSSetConstantBuffers(3, 1, m_MaterialBuffer.GetAddressOf());
        m_DeviceContext->PSSetConstantBuffers(3, 1, m_MaterialBuffer.GetAddressOf());

        m_DeviceContext->VSSetConstantBuffers(4, 1, m_LightBuffer.GetAddressOf());
        m_DeviceContext->PSSetConstantBuffers(4, 1, m_LightBuffer.GetAddressOf());

        // 影は、最初のシャドウパスが終わるまで「無し」にしておく。
        UploadShadowConstants(false, Matrix4x4::Identity, 1.0f);
        // 明かりも、集めて渡されるまで「無し」。
        SetLocalLights(nullptr, 0);
        // 反射のプローブ（IBL）。作れなくても、上下2色の環境光で描けるので、起動は続ける。
        ReflectionProbeRenderer::Init();
        // 環境光の遮蔽（SSAO）。作れなくても、遮蔽なしで描ける。
        AmbientOcclusionRenderer::Init();
        return true;
    }

    /**
     * @brief 使用していたリソースを全て解放します。
     *
     * @details
     * Direct3Dのリソースは明示的に解放しないとメモリリークが発生するため、
     * ComPtr::Reset()で安全にリソースを開放しています。
     */
    void Renderer::Dispose()
    {
        // 画面を独占したままスワップチェーンを解放してはいけない（DXGIの決まり）。先に窓へ戻す。
        if (m_SwapChain) {
            m_SwapChain->SetFullscreenState(FALSE, nullptr);
        }
		// Resource ManagerとComponentがGPU参照を手放した後に、Renderer所有分を逆順で解放する。
        AmbientOcclusionRenderer::Dispose();
        ReflectionProbeRenderer::Dispose();
        for (auto& bs : m_BlendState) {
            bs.Reset();
        }
        m_DepthStateEnable.Reset();
        m_DepthStateReadOnly.Reset();
        m_DepthStateDisable.Reset();
        m_WorldBuffer.Reset();
        m_ViewBuffer.Reset();
        m_ProjectionBuffer.Reset();
        m_LightBuffer.Reset();
        m_BoneBuffer.Reset();
        m_LocalLightBuffer.Reset();
        m_ObjectLightBuffer.Reset();
        m_ResolveSource = nullptr;
        m_ResolveDestination = nullptr;
        m_ResolveDepth = nullptr;
        m_IsResolveSourceMultisampled = false;
        m_ResolveTarget = nullptr;
        m_SceneColor.Release();
        m_ToneMapVertexShader.Reset();
        m_ToneMapPixelShader.Reset();
        m_ToneMapMultisamplePixelShader.Reset();
        m_FxaaPixelShader.Reset();
        m_PostSampler.Reset();
        m_CameraBuffer.Reset();
        m_ScreenEffect = ScreenEffect{};
        m_ScreenEffectBuffer.Reset();
        m_ScreenEffectSampler.Reset();
        m_ScreenEffectTexture.Reset();
        m_ScreenEffectEmptyTexture.Reset();
        ReportDebugLayerMessages();
        g_debugInfoQueue.Reset();
        m_LocalLightCount = 0;
        for (GpuTimingQueries& queries : m_GpuTimingQueries) {
            queries = GpuTimingQueries{};
        }
        m_GpuTimingActive = -1;
        m_LocalShadowResourceView.Reset();
        m_LocalShadowStaticResourceView.Reset();
        for (ComPtr<ID3D11DepthStencilView>& view : m_LocalShadowDepthViews) {
            view.Reset();
        }
        for (ComPtr<ID3D11DepthStencilView>& view : m_LocalShadowStaticDepthViews) {
            view.Reset();
        }
        for (ComPtr<ID3D11ShaderResourceView>& view : m_LocalShadowStaticSliceViews) {
            view.Reset();
        }
        m_ShadowRestoreArrayPixelShader.Reset();
        m_LocalShadowTexture.Reset();
        m_LocalShadowStaticTexture.Reset();
        m_LocalShadowPassSlot = -1;
        m_ShadowSampler.Reset();
        m_TextureSampler.Reset();
        m_TextureSamplerAnisotropy = 0;
        m_ShadowResourceView.Reset();
        m_ShadowDepthView.Reset();
        m_ShadowTexture.Reset();
        m_ShadowStaticResourceView.Reset();
        m_ShadowStaticDepthView.Reset();
        m_ShadowStaticTexture.Reset();
        m_ShadowRestoreVertexShader.Reset();
        m_ShadowRestorePixelShader.Reset();
        m_DepthStateAlwaysWrite.Reset();
        m_RasterizerState.Reset();
        m_RasterizerStateScissor.Reset();
        m_ShadowMovingRects.clear();
        m_IsShadowBaked = false;
        m_IsShadowPrepared = false;
        m_ShadowBuffer.Reset();
        m_IsShadowPass = false;
        m_MaterialBuffer.Reset();
        m_DepthStencilView.Reset();
        m_RenderTargetView.Reset();
        m_SwapChain.Reset();
        m_DeviceContext.Reset();
        m_Device.Reset();
    }

    /**
     * @brief 1フレームの描画を開始します。
     *
     * @details
     * - 画面を指定色（青色）でクリア
     * - 深度バッファも初期化
     *
     * 毎フレーム必ず呼び出して、前のフレームの残像を消します。
     */
    void Renderer::Begin()
    {
		// 3DはBackBufferと同じ大きさのHDRの画像へ描き、ResolveSceneでBackBufferへ写す。
        InvalidateStateCache();
        BeginSceneColor(m_SceneColor, m_RenderTargetView.Get(), m_DepthStencilView.Get(), m_BackBufferWidth, m_BackBufferHeight);
    }

    void Renderer::BeginSceneColor(HdrColorTarget& hdr, ID3D11RenderTargetView* destination, ID3D11DepthStencilView* depth,
        uint32_t width, uint32_t height)
    {
        m_ResolveSource = nullptr;
        m_ResolveDestination = destination;
        m_ResolveDepth = depth;
        m_IsResolveSourceMultisampled = false;
        m_ResolveTarget = nullptr;
        ID3D11RenderTargetView* target = destination;
        ID3D11DepthStencilView* targetDepth = depth;
        // 背景色はsRGBで決めてあるので、リニアへ直してから消す（写した後に同じ色へ戻る。露出とトーンマップの分だけ変わる）。
        float clearColor[4] = {
            SrgbToLinear(SceneClearColor[0]), SrgbToLinear(SceneClearColor[1]), SrgbToLinear(SceneClearColor[2]), SceneClearColor[3] };
        // HDRの画像は、自分の深度（同じ標本の数）と一緒に使う。写す先の深度は、写した後（ImGui）で使う。
        const uint32_t sampleCount = GetSceneSampleCount();
        if (m_ToneMapPixelShader && hdr.Ensure(width, height, GetSceneColorFormat(), sampleCount)) {
            target = hdr.RenderTargetView.Get();
            targetDepth = hdr.DepthStencilView.Get();
            m_ResolveSource = hdr.ShaderResourceView.Get();
            m_IsResolveSourceMultisampled = sampleCount > 1;
            m_ResolveTarget = &hdr;
        }
        else {
            // HDRの画像を作れない時は、写す先へ直接描く（明るさは頭打ちのまま。色は暗く出る）。
            static bool hasReported = false;
            if (!hasReported) {
                hasReported = true;
                LogError("HDRの描画先を作れませんでした。トーンマップなしで描きます。");
            }
            std::memcpy(clearColor, SceneClearColor, sizeof(clearColor));
        }
        // 前のフレームで写す時に読んだ画像を、描画先にする前に外しておく。
        ID3D11ShaderResourceView* none = nullptr;
        m_DeviceContext->PSSetShaderResources(0, 1, &none);
        m_DeviceContext->OMSetRenderTargets(1, &target, targetDepth);
        SetFullViewport(m_DeviceContext.Get(), width, height);
        m_DeviceContext->ClearRenderTargetView(target, clearColor);
        m_DeviceContext->ClearDepthStencilView(targetDepth, D3D11_CLEAR_DEPTH, 1.0f, 0);
    }

    uint32_t Renderer::GetSceneSampleCount()
    {
        const GraphicsSettingsData& settings = GraphicsSettings::Instance().Get();
        if (settings.AntiAliasing != AntiAliasingMode::Msaa || !m_ToneMapMultisamplePixelShader || !m_Device) {
            return 1;
        }
        const DXGI_FORMAT format = GetSceneColorFormat();
        // 調べた結果を覚えておく（形式と、描画設定の標本の数が同じなら、毎フレーム調べ直さない）。
        static DXGI_FORMAT cachedFormat = DXGI_FORMAT_UNKNOWN;
        static uint32_t cachedRequested = 0;
        static uint32_t cachedResult = 1;
        if (format == cachedFormat && settings.MsaaSamples == cachedRequested) {
            return cachedResult;
        }
        // 色の形式と深度（D32_FLOAT）の両方で、その標本の数を使えるか。色は、標本ごとに読める（Texture2DMSのLoad）必要もある。
        const auto isSupported = [format](uint32_t count) {
            UINT support = 0;
            if (FAILED(m_Device->CheckFormatSupport(format, &support)) ||
                !(support & D3D11_FORMAT_SUPPORT_MULTISAMPLE_RENDERTARGET) || !(support & D3D11_FORMAT_SUPPORT_MULTISAMPLE_LOAD)) {
                return false;
            }
            UINT colorQuality = 0;
            UINT depthQuality = 0;
            return SUCCEEDED(m_Device->CheckMultisampleQualityLevels(format, count, &colorQuality)) && colorQuality > 0 &&
                SUCCEEDED(m_Device->CheckMultisampleQualityLevels(DXGI_FORMAT_D32_FLOAT, count, &depthQuality)) && depthQuality > 0;
        };
        uint32_t count = settings.MsaaSamples;
        while (count > 1 && !isSupported(count)) {
            count /= 2;
        }
        if (count != settings.MsaaSamples) {
            LogWarning("このPCでは、MSAA " + std::to_string(settings.MsaaSamples) + "x を使えません。" +
                (count > 1 ? std::to_string(count) + "x で描きます。" : std::string("MSAAなしで描きます。")));
        }
        cachedFormat = format;
        cachedRequested = settings.MsaaSamples;
        cachedResult = count;
        return count;
    }

    float Renderer::SrgbToLinear(float value) noexcept
    {
        return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
    }

    DXGI_FORMAT Renderer::GetSceneColorFormat() noexcept
    {
        // 描画設定で選ぶ。変わったら、次に描き始める時（BeginSceneColor）に作り直される。
        return GraphicsSettings::Instance().Get().HdrCompactFormat ? DXGI_FORMAT_R11G11B10_FLOAT : DXGI_FORMAT_R16G16B16A16_FLOAT;
    }

    bool Renderer::CreateToneMapResources()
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
            SUCCEEDED(m_Device->CreateVertexShader(vertexBlob->GetBufferPointer(), vertexBlob->GetBufferSize(), nullptr,
                m_ToneMapVertexShader.GetAddressOf())) &&
            SUCCEEDED(m_Device->CreatePixelShader(pixelBlob->GetBufferPointer(), pixelBlob->GetBufferSize(), nullptr,
                m_ToneMapPixelShader.GetAddressOf()));
        if (!isCreated) {
            reportError("トーンマップのシェーダーを作れませんでした。");
            m_ToneMapPixelShader.Reset();
            return false;
        }
        // MSAAの方は、作れなくても描ける（GetSceneSampleCountが1を返し、MSAAなしで描く）。
        ComPtr<ID3DBlob> multisampleBlob;
        if (FAILED(D3DCompile(source, sizeof(source) - 1, "ToneMapMultisample", multisample, nullptr, "PS", "ps_5_0", 0, 0,
                multisampleBlob.GetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) ||
            FAILED(m_Device->CreatePixelShader(multisampleBlob->GetBufferPointer(), multisampleBlob->GetBufferSize(), nullptr,
                m_ToneMapMultisamplePixelShader.GetAddressOf()))) {
            reportError("MSAAのトーンマップのシェーダーを作れませんでした。MSAAなしで描きます。");
            m_ToneMapMultisamplePixelShader.Reset();
        }
        // 画面全体へ掛ける効果が読む物：なめらかに読んで端で折り返さないサンプラーと、重ねる画像が無い時の1×1の透明な画像。
        // 作れなくても描ける（シェーダーは何も付いていない画像を0として読むので、重ねる画像が出ないだけ）。
        D3D11_SAMPLER_DESC samplerDesc{};
        samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(m_Device->CreateSamplerState(&samplerDesc, m_ScreenEffectSampler.GetAddressOf()))) {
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
        if (FAILED(m_Device->CreateTexture2D(&emptyDesc, &emptyData, emptyTexture.GetAddressOf())) ||
            FAILED(m_Device->CreateShaderResourceView(emptyTexture.Get(), nullptr, m_ScreenEffectEmptyTexture.GetAddressOf()))) {
            LogError("画面効果の、代わりの透明な画像を作れませんでした。");
        }
        return true;
    }

    void Renderer::SetScreenEffect(const ScreenEffect& effect) noexcept
    {
        m_ScreenEffect.Damage = Clamp01(effect.Damage);
        m_ScreenEffect.Flash = Clamp01(effect.Flash);
        m_ScreenEffect.Desaturation = Clamp01(effect.Desaturation);
        m_ScreenEffect.Pulse = Clamp01(effect.Pulse);
        m_ScreenEffect.Fade = Clamp01(effect.Fade);
        m_ScreenEffect.EdgeWidth = std::isfinite(effect.EdgeWidth) ? std::clamp(effect.EdgeWidth, 0.05f, 2.0f) : 0.6f;
        m_ScreenEffect.OverlayWeight = Clamp01(effect.OverlayWeight);
        m_ScreenEffect.OverlaySpread = Clamp01(effect.OverlaySpread);
        m_ScreenEffect.Tint = Clamp01(effect.Tint);
        m_ScreenEffect.EdgeStrength = Clamp01(effect.EdgeStrength);
        m_ScreenEffect.EdgeReach = Clamp01(effect.EdgeReach);
        m_ScreenEffect.DirectionStrength = Clamp01(effect.DirectionStrength);
        // 向きは長さ1にそろえる。向きが無い（長さ0・数でない）時は、向きの効果を切る。
        const float length = std::sqrt(effect.DirectionX * effect.DirectionX + effect.DirectionY * effect.DirectionY);
        if (std::isfinite(length) && length > 1.0e-4f) {
            m_ScreenEffect.DirectionX = effect.DirectionX / length;
            m_ScreenEffect.DirectionY = effect.DirectionY / length;
        }
        else {
            m_ScreenEffect.DirectionX = 0.0f;
            m_ScreenEffect.DirectionY = 0.0f;
            m_ScreenEffect.DirectionStrength = 0.0f;
        }
    }

    void Renderer::SetScreenEffectTexture(ID3D11ShaderResourceView* texture) noexcept
    {
        m_ScreenEffectTexture = texture;
    }

    void Renderer::CreateFxaaResources()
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
            FAILED(m_Device->CreatePixelShader(pixelBlob->GetBufferPointer(), pixelBlob->GetBufferSize(), nullptr,
                m_FxaaPixelShader.GetAddressOf()))) {
            std::string message = "FXAAのシェーダーを作れませんでした。FXAAなしで描きます。";
            if (errorBlob && errorBlob->GetBufferPointer()) {
                message.append(static_cast<const char*>(errorBlob->GetBufferPointer()), errorBlob->GetBufferSize());
            }
            LogError(message);
            m_FxaaPixelShader.Reset();
            return;
        }
        D3D11_SAMPLER_DESC samplerDesc{};
        samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(m_Device->CreateSamplerState(&samplerDesc, m_PostSampler.GetAddressOf()))) {
            LogError("FXAAのサンプラーを作れませんでした。FXAAなしで描きます。");
            m_FxaaPixelShader.Reset();
        }
    }

    void Renderer::ResolveScene()
    {
        ID3D11RenderTargetView* destination = m_ResolveDestination;
        ID3D11DepthStencilView* depth = m_ResolveDepth;
        ID3D11ShaderResourceView* source = m_ResolveSource;
        HdrColorTarget* resolveTarget = m_ResolveTarget;
        m_ResolveSource = nullptr;
        m_ResolveTarget = nullptr;
        if (!source || !destination) {
            return;
        }
        // FXAAの時は、トーンマップした後の画像へいったん書き、それを読んで縁をぼかしながら写す先へ書く。
        // MSAAの画像（標本が複数）には使わない（描画設定はどちらか一方）。途中の画像を作れない時は、FXAAなしで写す。
        const bool useFxaa = GraphicsSettings::Instance().Get().AntiAliasing == AntiAliasingMode::Fxaa &&
            !m_IsResolveSourceMultisampled && m_FxaaPixelShader && m_PostSampler && resolveTarget &&
            resolveTarget->EnsurePostImage();
        ID3D11RenderTargetView* toneMapTarget = useFxaa ? resolveTarget->PostRenderTargetView.Get() : destination;
        // 露出は、カメラのDrawで決まった後なので、ここで送り直す。
        UploadCameraConstants();
        // 写す先へ切り替え、頂点の無い三角形を1枚描く（大きさは同じなので、ビューポートはそのまま）。
        m_DeviceContext->OMSetRenderTargets(1, &toneMapTarget, useFxaa ? nullptr : depth);
        m_DeviceContext->OMSetBlendState(m_BlendState[BS_NONE].Get(), nullptr, 0xffffffff);
        m_DeviceContext->OMSetDepthStencilState(m_DepthStateDisable.Get(), 0);
        m_DeviceContext->RSSetState(m_RasterizerState.Get());
        m_DeviceContext->IASetInputLayout(nullptr);
        m_DeviceContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_DeviceContext->VSSetShader(m_ToneMapVertexShader.Get(), nullptr, 0);
        m_DeviceContext->PSSetShader(
            m_IsResolveSourceMultisampled ? m_ToneMapMultisamplePixelShader.Get() : m_ToneMapPixelShader.Get(), nullptr, 0);
        m_DeviceContext->PSSetShaderResources(0, 1, &source);
        // 画面全体へ掛ける効果の値と、重ねる画像（無ければ透明な画像）を付ける。効果が無い間は、シェーダーが最初の分岐で抜ける。
        if (m_ScreenEffectBuffer) {
            ScreenEffectConstants effect{};
            effect.Damage = m_ScreenEffect.Damage;
            effect.Flash = m_ScreenEffect.Flash;
            effect.Desaturation = m_ScreenEffect.Desaturation;
            effect.Pulse = m_ScreenEffect.Pulse;
            effect.Fade = m_ScreenEffect.Fade;
            effect.EdgeWidth = m_ScreenEffect.EdgeWidth;
            effect.OverlayWeight = m_ScreenEffect.OverlayWeight;
            effect.DirectionStrength = m_ScreenEffect.DirectionStrength;
            effect.DirectionX = m_ScreenEffect.DirectionX;
            effect.DirectionY = m_ScreenEffect.DirectionY;
            effect.Enabled = m_ScreenEffect.IsActive() ? 1.0f : 0.0f;
            effect.OverlaySpread = m_ScreenEffect.OverlaySpread;
            effect.Tint = m_ScreenEffect.Tint;
            effect.EdgeStrength = m_ScreenEffect.EdgeStrength;
            effect.EdgeReach = m_ScreenEffect.EdgeReach;
            m_DeviceContext->UpdateSubresource(m_ScreenEffectBuffer.Get(), 0, nullptr, &effect, 0, 0);
            m_DeviceContext->PSSetConstantBuffers(11, 1, m_ScreenEffectBuffer.GetAddressOf());
        }
        ID3D11ShaderResourceView* overlay =
            m_ScreenEffectTexture ? m_ScreenEffectTexture.Get() : m_ScreenEffectEmptyTexture.Get();
        m_DeviceContext->PSSetShaderResources(7, 1, &overlay);
        if (m_ScreenEffectSampler) {
            m_DeviceContext->PSSetSamplers(4, 1, m_ScreenEffectSampler.GetAddressOf());
        }
        m_DeviceContext->Draw(3, 0);
        ID3D11ShaderResourceView* none = nullptr;
        m_DeviceContext->PSSetShaderResources(7, 1, &none);
        if (useFxaa) {
            // トーンマップした後の画像を描画先から外してから読む（同じ画像を、描画先と読む物に同時に付けられない）。
            m_DeviceContext->PSSetShaderResources(0, 1, &none);
            m_DeviceContext->OMSetRenderTargets(1, &destination, depth);
            ID3D11ShaderResourceView* postImage = resolveTarget->PostShaderResourceView.Get();
            m_DeviceContext->PSSetShader(m_FxaaPixelShader.Get(), nullptr, 0);
            m_DeviceContext->PSSetSamplers(3, 1, m_PostSampler.GetAddressOf());
            m_DeviceContext->PSSetShaderResources(0, 1, &postImage);
            m_DeviceContext->Draw(3, 0);
        }
        // 次のフレームで描画先にできるよう、読んだ画像を外す。シェーダーとt0を変えたので、覚えも捨てる。
        m_DeviceContext->PSSetShaderResources(0, 1, &none);
        InvalidateStateCache();
        SetBlendState(BS_ALPHABLEND);
        SetDepthMode(DepthMode::ReadWrite);
    }

    void Renderer::BeginBackBuffer(const float clearColor[4])
    {
        BindBackBuffer();
        m_DeviceContext->ClearRenderTargetView(m_RenderTargetView.Get(), clearColor);
        m_DeviceContext->ClearDepthStencilView(m_DepthStencilView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    }

    bool Renderer::BeginRenderTarget(RenderTarget& target)
    {
        if (!target.m_RenderTargetView || !target.m_DepthStencilView) {
            return false;
        }
        InvalidateStateCache();
        BeginSceneColor(target.m_HdrColor, target.m_RenderTargetView.Get(), target.m_DepthStencilView.Get(),
            target.m_Width, target.m_Height);
        return true;
    }

    void Renderer::BindSceneTarget()
    {
        if (!m_ResolveTarget || !m_ResolveTarget->RenderTargetView) {
            return;
        }
        ID3D11RenderTargetView* target = m_ResolveTarget->RenderTargetView.Get();
        m_DeviceContext->OMSetRenderTargets(1, &target, m_ResolveTarget->DepthStencilView.Get());
        SetFullViewport(m_DeviceContext.Get(), m_ResolveTarget->Width, m_ResolveTarget->Height);
        SetBlendState(BS_ALPHABLEND);
        SetDepthMode(DepthMode::ReadWrite);
    }

    void Renderer::PrepareFullscreenPass()
    {
        m_DeviceContext->OMSetBlendState(m_BlendState[BS_NONE].Get(), nullptr, 0xffffffff);
        m_DeviceContext->OMSetDepthStencilState(m_DepthStateDisable.Get(), 0);
        m_DeviceContext->RSSetState(m_RasterizerState.Get());
        m_DeviceContext->IASetInputLayout(nullptr);
        m_DeviceContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }

    void Renderer::BindBackBuffer()
    {
        m_DeviceContext->OMSetRenderTargets(1, m_RenderTargetView.GetAddressOf(), m_DepthStencilView.Get());
        SetFullViewport(m_DeviceContext.Get(), m_BackBufferWidth, m_BackBufferHeight);
    }

    bool Renderer::CreateBackBufferViews(uint32_t width, uint32_t height)
    {
        ComPtr<ID3D11Texture2D> backBuffer;
        if (FAILED(m_SwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(backBuffer.GetAddressOf()))) ||
            FAILED(m_Device->CreateRenderTargetView(backBuffer.Get(), nullptr, m_RenderTargetView.ReleaseAndGetAddressOf())) ||
            !CreateDepthBuffer(m_Device.Get(), width, height, m_DepthStencilView)) {
            return false;
        }
        m_BackBufferWidth = width;
        m_BackBufferHeight = height;
        return true;
    }

    bool Renderer::ResizeBackBuffer(uint32_t width, uint32_t height)
    {
        if (!m_SwapChain || width == 0 || height == 0) {
            return false;
        }
        if (width == m_BackBufferWidth && height == m_BackBufferHeight) {
            return true;
        }
		// BackBufferを参照しているViewを全て手放してから、SwapChainのBufferを作り直す。
        m_DeviceContext->OMSetRenderTargets(0, nullptr, nullptr);
        m_RenderTargetView.Reset();
        m_DepthStencilView.Reset();
        m_DeviceContext->Flush();
        if (FAILED(m_SwapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0)) ||
            !CreateBackBufferViews(width, height)) {
            return false;
        }
        BindBackBuffer();
        return true;
    }

    bool Renderer::SetExclusiveFullscreen(bool fullscreen)
    {
        if (!m_SwapChain) {
            return false;
        }
        if (IsExclusiveFullscreen() == fullscreen) {
            return true;
        }
        // 窓が乗っている画面を独占する（解像度とリフレッシュレートは今のまま）。
        const HRESULT result = m_SwapChain->SetFullscreenState(fullscreen ? TRUE : FALSE, nullptr);
        if (FAILED(result)) {
            char text[128];
            std::snprintf(text, sizeof(text), fullscreen
                ? "フルスクリーン（画面の独占）にできませんでした（0x%08X）。枠の無い窓のまま描きます。"
                : "フルスクリーン（画面の独占）をやめられませんでした（0x%08X）。",
                static_cast<unsigned int>(result));
            LogWarning(text);
            return false;
        }
        LogInfo(fullscreen ? "フルスクリーン（画面の独占）にしました。" : "フルスクリーン（画面の独占）をやめました。");
        return true;
    }

    bool Renderer::IsExclusiveFullscreen()
    {
        BOOL fullscreen = FALSE;
        return m_SwapChain && SUCCEEDED(m_SwapChain->GetFullscreenState(&fullscreen, nullptr)) && fullscreen;
    }

    /**
     * @brief 描画を終了して、画面に表示します。
     *
     * @details
     * Presentでバックバッファとフロントバッファを入れ替えます。
     */
    void Renderer::End()
    {
        // 垂直同期を待たずに出す設定（性能の計測用）の時は、待ち間隔0で出す。
        const HRESULT result = m_SwapChain->Present(m_IsVSyncEnabled && m_WaitsInPresent ? 1 : 0, 0);
        // デバイスが失われた時などは画面が更新されない。毎フレーム出さないよう、最初の1回だけ知らせる。
        static bool hasReportedFailure = false;
        if (FAILED(result) && !hasReportedFailure) {
            hasReportedFailure = true;
            const HRESULT reason = m_Device ? m_Device->GetDeviceRemovedReason() : result;
            char text[96];
            std::snprintf(text, sizeof(text), "画面へ表示できませんでした（Present 0x%08X、理由 0x%08X）。",
                static_cast<unsigned int>(result), static_cast<unsigned int>(reason));
            LogError(text);
        }
        ReportDebugLayerMessages();
    }

    bool Renderer::WaitForDisplayRefresh() noexcept
    {
        return SUCCEEDED(DwmFlush());
    }

    double Renderer::GetDisplayRefreshRate()
    {
        constexpr double FallbackRate = 60.0;
        constexpr double MinimumRate = 20.0;
        constexpr double MaximumRate = 1000.0;
        MONITORINFOEXW monitorInfo{};
        monitorInfo.cbSize = sizeof(monitorInfo);
        const HMONITOR monitor = MonitorFromWindow(Application::GetWindowHandle(), MONITOR_DEFAULTTONEAREST);
        if (!monitor || !GetMonitorInfoW(monitor, &monitorInfo)) {
            return FallbackRate;
        }
        // 端数まで分かる方法（画面の構成を問い合わせる）を先に試す。ウィンドウが乗っている画面を、名前で探す。
        UINT32 pathCount = 0;
        UINT32 modeCount = 0;
        if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) == ERROR_SUCCESS && pathCount > 0) {
            std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
            std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
            if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount,
                modeCount > 0 ? modes.data() : nullptr, nullptr) == ERROR_SUCCESS) {
                for (UINT32 index = 0; index < pathCount; ++index) {
                    DISPLAYCONFIG_SOURCE_DEVICE_NAME sourceName{};
                    sourceName.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
                    sourceName.header.size = sizeof(sourceName);
                    sourceName.header.adapterId = paths[index].sourceInfo.adapterId;
                    sourceName.header.id = paths[index].sourceInfo.id;
                    if (DisplayConfigGetDeviceInfo(&sourceName.header) != ERROR_SUCCESS ||
                        std::wcscmp(sourceName.viewGdiDeviceName, monitorInfo.szDevice) != 0) {
                        continue;
                    }
                    const DISPLAYCONFIG_RATIONAL& rate = paths[index].targetInfo.refreshRate;
                    if (rate.Numerator > 0 && rate.Denominator > 0) {
                        const double hertz = static_cast<double>(rate.Numerator) / static_cast<double>(rate.Denominator);
                        if (hertz >= MinimumRate && hertz <= MaximumRate) {
                            return hertz;
                        }
                    }
                }
            }
        }
        // 分からなければ、整数のHzで聞く（143.98Hzは143と返る）。
        DEVMODEW mode{};
        mode.dmSize = sizeof(mode);
        if (EnumDisplaySettingsW(monitorInfo.szDevice, ENUM_CURRENT_SETTINGS, &mode) &&
            mode.dmDisplayFrequency >= static_cast<DWORD>(MinimumRate) && mode.dmDisplayFrequency <= static_cast<DWORD>(MaximumRate)) {
            return static_cast<double>(mode.dmDisplayFrequency);
        }
        return FallbackRate;
    }

    std::string Renderer::GetAdapterName()
    {
        // デバイス → DXGIのデバイス → アダプター（GPU）の順にたどって、説明の文字列を読む。
        ComPtr<IDXGIDevice> dxgiDevice;
        ComPtr<IDXGIAdapter> adapter;
        DXGI_ADAPTER_DESC description{};
        if (!m_Device || FAILED(m_Device.As(&dxgiDevice)) || FAILED(dxgiDevice->GetAdapter(adapter.GetAddressOf())) ||
            FAILED(adapter->GetDesc(&description))) {
            return {};
        }
        // ワイド文字をUTF-8へ直す。
        const int length = WideCharToMultiByte(CP_UTF8, 0, description.Description, -1, nullptr, 0, nullptr, nullptr);
        if (length <= 1) {
            return {};
        }
        std::string name(static_cast<std::size_t>(length - 1), '\0');
        WideCharToMultiByte(CP_UTF8, 0, description.Description, -1, name.data(), length, nullptr, nullptr);
        return name;
    }

    void Renderer::ReportDebugLayerMessages()
    {
        if (!g_debugInfoQueue) {
            return;
        }
        const UINT64 count = g_debugInfoQueue->GetNumStoredMessages();
        std::vector<char> storage;
        for (UINT64 index = 0; index < count; ++index) {
            SIZE_T length = 0;
            if (FAILED(g_debugInfoQueue->GetMessage(index, nullptr, &length)) || length == 0) {
                continue;
            }
            storage.resize(length);
            auto* message = reinterpret_cast<D3D11_MESSAGE*>(storage.data());
            if (FAILED(g_debugInfoQueue->GetMessage(index, message, &length))) {
                continue;
            }
            // 同じ種類の知らせは、最初の1回だけ出す（毎フレーム出る物でログが埋まらないように）。
            const int id = static_cast<int>(message->ID);
            if (std::find(g_reportedDebugMessages.begin(), g_reportedDebugMessages.end(), id) != g_reportedDebugMessages.end()) {
                continue;
            }
            g_reportedDebugMessages.push_back(id);
            ++m_DebugLayerMessageCount;
            const std::string text = std::string("[Direct3D] ") +
                std::string(message->pDescription, message->DescriptionByteLength > 0 ? message->DescriptionByteLength - 1 : 0);
            if (message->Severity == D3D11_MESSAGE_SEVERITY_ERROR || message->Severity == D3D11_MESSAGE_SEVERITY_CORRUPTION) {
                LogError(text);
            }
            else if (message->Severity == D3D11_MESSAGE_SEVERITY_WARNING) {
                LogWarning(text);
            }
            else {
                LogInfo(text);
            }
        }
        g_debugInfoQueue->ClearStoredMessages();
    }

    /**
     * @brief 深度テスト（Zバッファ）の有効/無効を切り替えます。
     * @param Enable trueなら有効、falseなら無効
     * @details
     * 深度テストは、奥にあるものを正しく手前のものの裏に描画するための機能です。
     */
	void Renderer::SetDepthMode(DepthMode mode)
	{
		// Stateを毎回生成せず、Init時に用意した3種類から用途に合うものを選ぶ。
		ID3D11DepthStencilState* state = m_DepthStateEnable.Get();
		switch (mode) {
		case DepthMode::ReadOnly:
			state = m_DepthStateReadOnly.Get();
			break;
		case DepthMode::Disabled:
			state = m_DepthStateDisable.Get();
			break;
		case DepthMode::ReadWrite:
		default:
			break;
		}

		m_DeviceContext->OMSetDepthStencilState(state, 0);
	}

    void Renderer::SetDepthEnable(bool Enable)
    {
		SetDepthMode(Enable ? DepthMode::ReadWrite : DepthMode::Disabled);
    }

    /**
     * @brief 任意のワールド行列をシェーダーにセットします。
     * @param WorldMatrix ワールド行列へのポインタ
     */
    void Renderer::SetWorldMatrix(Matrix4x4* WorldMatrix)
    {
		// DirectXMath側とHLSL側の行列配置を合わせるため、転送前に転置する。
        Matrix4x4 mat = WorldMatrix->Transpose();
        m_DeviceContext->UpdateSubresource(m_WorldBuffer.Get(), 0, nullptr, &mat, 0, 0);
    }

    /**
     * @brief 任意のビュー行列をシェーダーにセットします。
     * @param ViewMatrix ビュー行列へのポインタ
     */
    void Renderer::SetViewMatrix(Matrix4x4* ViewMatrix)
    {
		// Cameraが作った行列をHLSLのViewBuffer(b1)へ渡す。
        // エディタの自由カメラが上書きしている間は、渡された行列の代わりに上書きの行列を使う。
        m_CurrentViewMatrix = m_HasCameraOverride ? m_OverrideViewMatrix : *ViewMatrix;
        m_IsFrustumDirty = true;
        Matrix4x4 mat = m_CurrentViewMatrix.Transpose();
        m_DeviceContext->UpdateSubresource(m_ViewBuffer.Get(), 0, nullptr, &mat, 0, 0);
        // 反射の計算に使うカメラの位置も、同じ行列から求めて送る（影の地図へ描く間は光の位置になるが、その間は反射を計算しない）。
        UploadCameraConstants();
    }

    void Renderer::UploadCameraConstants()
    {
        if (!m_CameraBuffer) {
            return;
        }
        CameraConstants constants{};
        constants.CameraPosition = m_CurrentViewMatrix.Invert().Translation();
        constants.Exposure = m_Exposure;
        m_DeviceContext->UpdateSubresource(m_CameraBuffer.Get(), 0, nullptr, &constants, 0, 0);
    }

    /**
     * @brief 任意のプロジェクション行列をシェーダーにセットします。
     * @param ProjectionMatrix 射影行列へのポインタ
     */
    void Renderer::SetCameraOverride(const Matrix4x4& view, const Matrix4x4& projection)
    {
        m_OverrideViewMatrix = view;
        m_OverrideProjectionMatrix = projection;
        m_HasCameraOverride = true;
        // Scene側にカメラが無くても描けるよう、その場でシェーダーへ送っておく。
        SetViewMatrix(&m_OverrideViewMatrix);
        SetProjectionMatrix(&m_OverrideProjectionMatrix);
    }

    void Renderer::SetProjectionMatrix(Matrix4x4* ProjectionMatrix)
    {
		// Cameraが作った行列をHLSLのProjectionBuffer(b2)へ渡す。
        m_CurrentProjectionMatrix = m_HasCameraOverride ? m_OverrideProjectionMatrix : *ProjectionMatrix;
        m_IsFrustumDirty = true;
        Matrix4x4 mat = m_CurrentProjectionMatrix.Transpose();
        m_DeviceContext->UpdateSubresource(m_ProjectionBuffer.Get(), 0, nullptr, &mat, 0, 0);
    }

    /**
     * @brief マテリアル（表面材質）情報をセットします。
     * @param Material マテリアル情報
     */
    void Renderer::SetMaterial(const Resource::MaterialData& Material)
    {
		// 直前に送った材質と同じ中身なら、送り直さない（同じ材質の物が続くことが多い）。
        if (m_HasLastMaterial && std::memcmp(&g_lastMaterial, &Material, sizeof(Resource::MaterialData)) == 0) {
            return;
        }
        g_lastMaterial = Material;
        m_HasLastMaterial = true;
		// C++とHLSLで同じ配置にしたMaterialDataをb3へそのまま転送する。
        m_DeviceContext->UpdateSubresource(m_MaterialBuffer.Get(), 0, nullptr, &Material, 0, 0);
    }

    /**
     * @brief スキニング用のボーン行列をセットします。
     * @param matrices 骨ごとのスキン行列の先頭
     * @param count 行列の数
     */
    void Renderer::SetBoneMatrices(const Matrix4x4* matrices, uint32_t count)
    {
        if (!matrices || !m_BoneBuffer) {
            return;
        }

        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(m_DeviceContext->Map(m_BoneBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            return;
        }
        // ほかの行列と同じく、HLSL側の行列配置に合わせて転置して送る。使わない分は書かない（シェーダーも読まない）。
        auto* destination = static_cast<Matrix4x4*>(mapped.pData);
        const uint32_t sendCount = count < MaxBoneMatrices ? count : MaxBoneMatrices;
        for (uint32_t index = 0; index < sendCount; ++index) {
            destination[index] = matrices[index].Transpose();
        }
        m_DeviceContext->Unmap(m_BoneBuffer.Get(), 0);
        m_DeviceContext->VSSetConstantBuffers(5, 1, m_BoneBuffer.GetAddressOf());
    }

    /**
     * @brief ライト（光源）情報をセットします。
     * @param Light ライト情報
     */
    void Renderer::SetLight(LIGHT Light)
    {
        m_DeviceContext->UpdateSubresource(m_LightBuffer.Get(), 0, nullptr, &Light, 0, 0);
        m_DeviceContext->VSSetConstantBuffers(4, 1, m_LightBuffer.GetAddressOf());
        m_DeviceContext->PSSetConstantBuffers(4, 1, m_LightBuffer.GetAddressOf());
        m_Light = Light;
    }

    /**
     * @brief ライト（光源）情報を取得します
     * @param Light ライト情報
     */
    LIGHT Renderer::GetLight()
    {
        return m_Light;
    }

    // -----------------------------------------------------------------------------
    // 同じ設定の繰り返しを省く / 見えない物を描かない
    // -----------------------------------------------------------------------------
    void Renderer::InvalidateStateCache() noexcept
    {
        m_BoundShader = nullptr;
        for (bool& hasTexture : m_HasBoundTexture) {
            hasTexture = false;
        }
    }

    void Renderer::UpdateFrustumPlanes()
    {
        // 「ビュー × 射影」の行列から、見える範囲を囲む6枚の面を取り出す（左・右・下・上・手前・奥）。
        // 面の式は、行列の4列目と各列の和・差になる。法線は内向きで、長さを1にそろえる。
        const Matrix4x4 m = m_CurrentViewMatrix * m_CurrentProjectionMatrix;
        const Vector4 column1(m._11, m._21, m._31, m._41);
        const Vector4 column2(m._12, m._22, m._32, m._42);
        const Vector4 column3(m._13, m._23, m._33, m._43);
        const Vector4 column4(m._14, m._24, m._34, m._44);
        m_FrustumPlanes[0] = column4 + column1;
        m_FrustumPlanes[1] = column4 - column1;
        m_FrustumPlanes[2] = column4 + column2;
        m_FrustumPlanes[3] = column4 - column2;
        m_FrustumPlanes[4] = column3;
        m_FrustumPlanes[5] = column4 - column3;
        for (Vector4& plane : m_FrustumPlanes) {
            const float length = std::sqrt(plane.x * plane.x + plane.y * plane.y + plane.z * plane.z);
            if (length > 1.0e-8f) {
                plane /= length;
            }
        }
        m_IsFrustumDirty = false;
    }

    bool Renderer::IsSphereInView(const Vector3& center, float radius)
    {
        if (m_IsFrustumDirty) {
            UpdateFrustumPlanes();
        }
        for (const Vector4& plane : m_FrustumPlanes) {
            if (plane.x * center.x + plane.y * center.y + plane.z * center.z + plane.w < -radius) {
                return false;
            }
        }
        return true;
    }

    Renderer::Visibility Renderer::TestSphereVisibility(const Vector3& center, float radius)
    {
        if (!IsSphereInView(center, radius)) {
            return Visibility::OutOfView;
        }
        // 画面上での大きさ。影の地図へ描いている時と、遠近の無い投影の時は調べない。
        const float minimumPixels = GraphicsSettings::Instance().Get().MinScreenPixels;
        if (minimumPixels > 0.0f && !m_IsShadowPass && m_CurrentProjectionMatrix._44 == 0.0f) {
            // カメラから見た奥行き。球の中にカメラがあるほど近い時は、必ず描く。
            const float depth = center.x * m_CurrentViewMatrix._13 + center.y * m_CurrentViewMatrix._23 +
                center.z * m_CurrentViewMatrix._33 + m_CurrentViewMatrix._43;
            if (depth > radius) {
                // 球の直径が、画面の縦に対して何画素になるか。
                const float pixels = radius * m_CurrentProjectionMatrix._22 * g_viewportHeight / depth;
                if (pixels < minimumPixels) {
                    return Visibility::TooSmall;
                }
            }
        }
        return Visibility::Visible;
    }

    // -----------------------------------------------------------------------------
    // GPUが描くのに掛かった時間
    // -----------------------------------------------------------------------------
    void Renderer::ResolveGpuTiming()
    {
        // 結果の出ている組を、古い順に受け取る。まだの組は待たない（待つと、その分だけフレームが止まる）。
        for (uint32_t offset = 1; offset <= GpuTimingQueryCount; ++offset) {
            GpuTimingQueries& queries = m_GpuTimingQueries[(m_GpuTimingFrame + offset) % GpuTimingQueryCount];
            if (!queries.IsPending) {
                continue;
            }
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint{};
            if (m_DeviceContext->GetData(queries.Disjoint.Get(), &disjoint, sizeof(disjoint), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) {
                continue;
            }
            UINT64 times[4] = {};
            bool isReady = true;
            for (int index = 0; index < 4; ++index) {
                isReady = isReady && m_DeviceContext->GetData(
                    queries.Timestamps[index].Get(), &times[index], sizeof(UINT64), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
            }
            UINT64 occlusionTimes[2] = {};
            for (int index = 0; index < 2; ++index) {
                isReady = isReady && m_DeviceContext->GetData(
                    queries.Occlusion[index].Get(), &occlusionTimes[index], sizeof(UINT64), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
            }
            if (!isReady) {
                continue;
            }
            queries.IsPending = false;
            if (disjoint.Disjoint || disjoint.Frequency == 0) {
                continue;
            }
            std::array<double, FrameProfiler::GpuSectionCount> milliseconds{};
            for (int index = 0; index < FrameProfiler::GpuSectionCount; ++index) {
                milliseconds[static_cast<std::size_t>(index)] =
                    static_cast<double>(times[index + 1] - times[index]) * 1000.0 / static_cast<double>(disjoint.Frequency);
            }
            const double occlusionMilliseconds = occlusionTimes[1] > occlusionTimes[0]
                ? static_cast<double>(occlusionTimes[1] - occlusionTimes[0]) * 1000.0 / static_cast<double>(disjoint.Frequency) : 0.0;
            FrameProfiler::Instance().AddGpuSample(milliseconds, occlusionMilliseconds);
        }
    }

    void Renderer::BeginGpuTiming()
    {
        m_GpuTimingActive = -1;
        m_GpuOcclusionTimingState = 0;
        if (!FrameProfiler::Instance().IsEnabled() || !m_Device || !m_DeviceContext) {
            return;
        }
        ResolveGpuTiming();
        m_GpuTimingFrame = (m_GpuTimingFrame + 1) % GpuTimingQueryCount;
        GpuTimingQueries& queries = m_GpuTimingQueries[m_GpuTimingFrame];
        // 前の結果をまだ受け取れていない組は、今回は使わない（このフレームは測らない）。
        if (queries.IsPending) {
            return;
        }
        if (!queries.Disjoint) {
            D3D11_QUERY_DESC disjointDesc{ D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
            D3D11_QUERY_DESC timestampDesc{ D3D11_QUERY_TIMESTAMP, 0 };
            bool isCreated = SUCCEEDED(m_Device->CreateQuery(&disjointDesc, queries.Disjoint.GetAddressOf()));
            for (ComPtr<ID3D11Query>& timestamp : queries.Timestamps) {
                isCreated = isCreated && SUCCEEDED(m_Device->CreateQuery(&timestampDesc, timestamp.GetAddressOf()));
            }
            for (ComPtr<ID3D11Query>& timestamp : queries.Occlusion) {
                isCreated = isCreated && SUCCEEDED(m_Device->CreateQuery(&timestampDesc, timestamp.GetAddressOf()));
            }
            if (!isCreated) {
                queries = GpuTimingQueries{};
                return;
            }
        }
        m_GpuTimingActive = static_cast<int>(m_GpuTimingFrame);
        m_DeviceContext->Begin(queries.Disjoint.Get());
        m_DeviceContext->End(queries.Timestamps[0].Get());
    }

    void Renderer::MarkGpuTiming(GpuTimingMark mark)
    {
        if (m_GpuTimingActive < 0) {
            return;
        }
        GpuTimingQueries& queries = m_GpuTimingQueries[static_cast<uint32_t>(m_GpuTimingActive)];
        m_DeviceContext->End(queries.Timestamps[static_cast<int>(mark) + 1].Get());
    }

    void Renderer::BeginGpuOcclusionTiming()
    {
        if (m_GpuTimingActive < 0 || m_GpuOcclusionTimingState != 0) {
            return;
        }
        m_DeviceContext->End(m_GpuTimingQueries[static_cast<uint32_t>(m_GpuTimingActive)].Occlusion[0].Get());
        m_GpuOcclusionTimingState = 1;
    }

    void Renderer::EndGpuOcclusionTiming()
    {
        if (m_GpuTimingActive < 0 || m_GpuOcclusionTimingState != 1) {
            return;
        }
        m_DeviceContext->End(m_GpuTimingQueries[static_cast<uint32_t>(m_GpuTimingActive)].Occlusion[1].Get());
        m_GpuOcclusionTimingState = 2;
    }

    void Renderer::EndGpuTiming()
    {
        if (m_GpuTimingActive < 0) {
            return;
        }
        GpuTimingQueries& queries = m_GpuTimingQueries[static_cast<uint32_t>(m_GpuTimingActive)];
        // 遮蔽を使わなかったフレームでも、時刻を2つとも書いておく（書いていない問い合わせは、結果を受け取れない）。続けて書くので、差はほぼ0。
        for (int index = m_GpuOcclusionTimingState; index < 2; ++index) {
            m_DeviceContext->End(queries.Occlusion[index].Get());
        }
        m_GpuOcclusionTimingState = 0;
        m_DeviceContext->End(queries.Disjoint.Get());
        queries.IsPending = true;
        m_GpuTimingActive = -1;
    }

    // -----------------------------------------------------------------------------
    // 場所ごとの明かり（点光源・スポットライト）
    // -----------------------------------------------------------------------------
    void Renderer::SetLocalLights(const LocalLightData* lights, uint32_t count)
    {
        if (!m_LocalLightBuffer) {
            return;
        }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(m_DeviceContext->Map(m_LocalLightBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            return;
        }
        auto* constants = static_cast<LocalLightConstants*>(mapped.pData);
        const uint32_t sendCount = lights ? (std::min)(count, MaxLocalLights) : 0;
        constants->Count = static_cast<int32_t>(sendCount);
        m_LocalLightCount = sendCount;
        for (uint32_t index = 0; index < sendCount; ++index) {
            m_LocalLights[index] = lights[index];
            constants->Lights[index] = lights[index];
            // ほかの行列と同じく、HLSL側の行列配置に合わせて転置して送る。
            constants->Lights[index].ShadowViewProjection = lights[index].ShadowViewProjection.Transpose();
        }
        m_DeviceContext->Unmap(m_LocalLightBuffer.Get(), 0);
        m_DeviceContext->PSSetConstantBuffers(7, 1, m_LocalLightBuffer.GetAddressOf());
        // 明かりごとの影の地図（t2）。比較用のサンプラー（s1）は、平行光源の影と同じ物を使う。
        m_DeviceContext->PSSetShaderResources(2, 1, m_LocalShadowResourceView.GetAddressOf());
        m_DeviceContext->PSSetSamplers(1, 1, m_ShadowSampler.GetAddressOf());
        // 物ごとの一覧は、明かりの並びが変わったので「全部を調べる」へ戻しておく（物を描く時に選び直す）。
        SetAllObjectLights();
    }

    void Renderer::SetStaticShadowMapsOnly(bool staticOnly)
    {
        // 影の値（b6・b7の行列や番号）は、焼いた地図と使う地図で同じなので、読む画像だけを替える。
        // 影を付けていない時（平行光源の影が無効）は、t1は外したままにする。
        ID3D11ShaderResourceView* directional = nullptr;
        if (m_IsShadowMapBound) {
            directional = staticOnly ? m_ShadowStaticResourceView.Get() : m_ShadowResourceView.Get();
        }
        m_DeviceContext->PSSetShaderResources(1, 1, &directional);
        ID3D11ShaderResourceView* local = staticOnly ? m_LocalShadowStaticResourceView.Get() : m_LocalShadowResourceView.Get();
        m_DeviceContext->PSSetShaderResources(2, 1, &local);
    }

    // -----------------------------------------------------------------------------
    // 物ごとの明かりの一覧
    // -----------------------------------------------------------------------------
    void Renderer::SetAllObjectLights()
    {
        if (!m_ObjectLightBuffer || g_lastObjectLights.Count == -1) {
            return;
        }
        g_lastObjectLights = ObjectLightConstants{};
        g_lastObjectLights.Count = -1;
        m_DeviceContext->UpdateSubresource(m_ObjectLightBuffer.Get(), 0, nullptr, &g_lastObjectLights, 0, 0);
        m_DeviceContext->PSSetConstantBuffers(8, 1, m_ObjectLightBuffer.GetAddressOf());
    }

    bool Renderer::DoesLightReachSphere(const LocalLightData& light, const Vector3& center, float radius) noexcept
    {
        const Vector3 toCenter(center.x - light.PositionRange.x, center.y - light.PositionRange.y, center.z - light.PositionRange.z);
        const float range = light.PositionRange.w;
        // 届く距離の外なら、届かない。
        const float reach = range + radius;
        if (toCenter.LengthSquared() > reach * reach) {
            return false;
        }
        // スポットは、照らす円すいの外なら届かない（球の半径の分だけ、円すいを広げて調べる）。
        // 縁の角度がほぼ真横（cosが0に近い）より広い時は、円すいで絞らない（絞ると、届く物を落としかねない）。
        if (light.Params.y > 0.5f && light.DirectionCosOuter.w > 0.05f) {
            const Vector3 direction(light.DirectionCosOuter.x, light.DirectionCosOuter.y, light.DirectionCosOuter.z);
            const float cosOuter = light.DirectionCosOuter.w;
            const float sinOuter = std::sqrt((std::max)(1.0f - cosOuter * cosOuter, 0.0f));
            const float along = toCenter.Dot(direction);
            if (along < -radius) {
                return false;
            }
            const float away = (toCenter - direction * along).Length();
            // 円すいの面から球の中心までの距離が、半径より大きければ外。
            if (away * cosOuter - along * sinOuter > radius) {
                return false;
            }
        }
        return true;
    }

    void Renderer::SetObjectLights(const Vector3& center, float radius)
    {
        if (!m_ObjectLightBuffer) {
            return;
        }
        ObjectLightConstants constants{};
        for (uint32_t index = 0; index < m_LocalLightCount; ++index) {
            if (!DoesLightReachSphere(m_LocalLights[index], center, radius)) {
                continue;
            }
            if (constants.Count >= static_cast<int32_t>(MaxObjectLights)) {
                // 入り切らないので、全部の明かりを調べさせる。
                SetAllObjectLights();
                return;
            }
            constants.Indices[constants.Count++] = static_cast<int32_t>(index);
        }
        // 直前の物と同じ一覧なら、送り直さない。
        if (std::memcmp(&g_lastObjectLights, &constants, sizeof(ObjectLightConstants)) == 0) {
            return;
        }
        g_lastObjectLights = constants;
        m_DeviceContext->UpdateSubresource(m_ObjectLightBuffer.Get(), 0, nullptr, &constants, 0, 0);
        m_DeviceContext->PSSetConstantBuffers(8, 1, m_ObjectLightBuffer.GetAddressOf());
    }

    // -----------------------------------------------------------------------------
    // 場所ごとの明かりの影
    // -----------------------------------------------------------------------------
    int Renderer::AcquireLocalShadowSlot() noexcept
    {
        for (uint32_t slot = 0; slot < MaxLocalShadows; ++slot) {
            if (!m_LocalShadowSlotUsed[slot] && m_LocalShadowDepthViews[slot] && m_LocalShadowStaticDepthViews[slot]) {
                m_LocalShadowSlotUsed[slot] = true;
                return static_cast<int>(slot);
            }
        }
        return -1;
    }

    void Renderer::ReleaseLocalShadowSlot(int slot) noexcept
    {
        if (slot >= 0 && slot < static_cast<int>(MaxLocalShadows)) {
            m_LocalShadowSlotUsed[static_cast<uint32_t>(slot)] = false;
        }
    }

    void Renderer::DrawLocalShadowFromStatic(int slot)
    {
        // 焼いた地図の1層を読んで、その深度を、今の描画先（使う地図の同じ層）の全体へそのまま書く。
        ID3D11ShaderResourceView* staticSlice = m_LocalShadowStaticSliceViews[static_cast<uint32_t>(slot)].Get();
        const D3D11_RECT full{ 0, 0, static_cast<LONG>(m_LocalShadowMapSize), static_cast<LONG>(m_LocalShadowMapSize) };
        m_DeviceContext->IASetInputLayout(nullptr);
        m_DeviceContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_DeviceContext->VSSetShader(m_ShadowRestoreVertexShader.Get(), nullptr, 0);
        m_DeviceContext->PSSetShader(m_ShadowRestoreArrayPixelShader.Get(), nullptr, 0);
        m_DeviceContext->PSSetShaderResources(0, 1, &staticSlice);
        m_DeviceContext->OMSetDepthStencilState(m_DepthStateAlwaysWrite.Get(), 0);
        m_DeviceContext->RSSetState(m_RasterizerStateScissor.Get());
        m_DeviceContext->RSSetScissorRects(1, &full);
        m_DeviceContext->Draw(3, 0);
        // 設定を元へ戻す（シェーダーと頂点の並びは、この後の各物体のDrawが付け直す。覚えも捨てる）。
        ID3D11ShaderResourceView* none = nullptr;
        m_DeviceContext->PSSetShaderResources(0, 1, &none);
        InvalidateStateCache();
        m_DeviceContext->RSSetState(m_RasterizerState.Get());
        m_DeviceContext->OMSetDepthStencilState(m_DepthStateEnable.Get(), 0);
    }

    void Renderer::RestoreLocalShadow(int slot)
    {
        if (slot < 0 || slot >= static_cast<int>(MaxLocalShadows) ||
            !m_LocalShadowDepthViews[static_cast<uint32_t>(slot)] || !m_LocalShadowStaticSliceViews[static_cast<uint32_t>(slot)]) {
            return;
        }
        // 書く間は、使う地図をテクスチャとして読ませない（次のSetLocalLightsが付け直す）。
        ID3D11ShaderResourceView* none = nullptr;
        m_DeviceContext->PSSetShaderResources(2, 1, &none);
        m_DeviceContext->OMSetRenderTargets(0, nullptr, m_LocalShadowDepthViews[static_cast<uint32_t>(slot)].Get());
        SetFullViewport(m_DeviceContext.Get(), m_LocalShadowMapSize, m_LocalShadowMapSize);
        DrawLocalShadowFromStatic(slot);
        m_DeviceContext->OMSetRenderTargets(0, nullptr, nullptr);
    }

    bool Renderer::BeginLocalShadowPass(int slot, LocalShadowPass pass, const Matrix4x4& view, const Matrix4x4& projection)
    {
        if (slot < 0 || slot >= static_cast<int>(MaxLocalShadows) ||
            !m_LocalShadowDepthViews[static_cast<uint32_t>(slot)] || !m_LocalShadowStaticDepthViews[static_cast<uint32_t>(slot)]) {
            return false;
        }
        // 書く間は、同じ画像をテクスチャとして読ませない（次のSetLocalLightsが付け直す）。
        ID3D11ShaderResourceView* none = nullptr;
        m_DeviceContext->PSSetShaderResources(2, 1, &none);
        m_LocalShadowPassSlot = slot;
        m_IsLocalShadowPassStatic = pass == LocalShadowPass::Static;
        ID3D11DepthStencilView* depthView = nullptr;
        if (m_IsLocalShadowPassStatic) {
            // 動かない物：焼いた地図を消してから描く。
            depthView = m_LocalShadowStaticDepthViews[static_cast<uint32_t>(slot)].Get();
            m_DeviceContext->ClearDepthStencilView(depthView, D3D11_CLEAR_DEPTH, 1.0f, 0);
        }
        else {
            // 動く物：焼いた地図を使う地図へ戻し、消さずに、その上へ描き足す（近い方が残る）。
            depthView = m_LocalShadowDepthViews[static_cast<uint32_t>(slot)].Get();
        }
        m_DeviceContext->OMSetRenderTargets(0, nullptr, depthView);
        SetFullViewport(m_DeviceContext.Get(), m_LocalShadowMapSize, m_LocalShadowMapSize);
        if (!m_IsLocalShadowPassStatic) {
            DrawLocalShadowFromStatic(slot);
        }

        // 平行光源の影と同じく、各物体のDrawは変えず、カメラの行列だけを明かりの行列へ差し替える。
        m_SavedViewMatrix = m_CurrentViewMatrix;
        m_SavedProjectionMatrix = m_CurrentProjectionMatrix;
        SetCameraOverride(view, projection);
        m_IsShadowPass = true;
        return true;
    }

    void Renderer::EndLocalShadowPass()
    {
        if (!m_IsShadowPass) {
            return;
        }
        m_IsShadowPass = false;
        ClearCameraOverride();
        SetViewMatrix(&m_SavedViewMatrix);
        SetProjectionMatrix(&m_SavedProjectionMatrix);
        // 深度の描画先から外す（描画先は、この後のBeginが戻す）。
        m_DeviceContext->OMSetRenderTargets(0, nullptr, nullptr);
        // 動かない物を焼いた時は、使う地図も同じ中身にしておく（焼いた地図を描画先から外した後でないと読めない）。
        if (m_IsLocalShadowPassStatic && m_LocalShadowPassSlot >= 0) {
            RestoreLocalShadow(m_LocalShadowPassSlot);
        }
        m_LocalShadowPassSlot = -1;
    }

    // -----------------------------------------------------------------------------
    // 平行光源の影（シャドウマップ）
    // -----------------------------------------------------------------------------
    void Renderer::SetShadowSettings(bool enabled, float strength) noexcept
    {
        m_IsShadowEnabled = enabled;
        m_ShadowStrength = (std::min)((std::max)(strength, 0.0f), 1.0f);
    }

    // -----------------------------------------------------------------------------
    // 影の地図を作る（描画設定の大きさで。設定が変わった時は作り直す）
    // -----------------------------------------------------------------------------
    bool Renderer::CreateShadowMaps(uint32_t size)
    {
        m_ShadowResourceView.Reset();
        m_ShadowDepthView.Reset();
        m_ShadowTexture.Reset();
        m_ShadowStaticResourceView.Reset();
        m_ShadowStaticDepthView.Reset();
        m_ShadowStaticTexture.Reset();
        m_ShadowMovingRects.clear();
        m_IsShadowBaked = false;
        m_ShadowMapSize = size;

        // 同じ画像を「深度の描画先（D32）」と「読むテクスチャ（R32）」の両方に使うので、型を決めない形式で作り、Viewで型を決める。
        D3D11_TEXTURE2D_DESC shadowDesc{};
        shadowDesc.Width = size;
        shadowDesc.Height = size;
        shadowDesc.MipLevels = 1;
        shadowDesc.ArraySize = 1;
        shadowDesc.Format = DXGI_FORMAT_R32_TYPELESS;
        shadowDesc.SampleDesc.Count = 1;
        shadowDesc.Usage = D3D11_USAGE_DEFAULT;
        shadowDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
        D3D11_DEPTH_STENCIL_VIEW_DESC depthDesc{};
        depthDesc.Format = DXGI_FORMAT_D32_FLOAT;
        depthDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        D3D11_SHADER_RESOURCE_VIEW_DESC resourceDesc{};
        resourceDesc.Format = DXGI_FORMAT_R32_FLOAT;
        resourceDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        resourceDesc.Texture2D.MipLevels = 1;
        // 使う地図（シェーダーが読む）と、焼いた地図（動かない物だけ）。
        const bool isCreated =
            SUCCEEDED(m_Device->CreateTexture2D(&shadowDesc, nullptr, m_ShadowTexture.GetAddressOf())) &&
            SUCCEEDED(m_Device->CreateDepthStencilView(m_ShadowTexture.Get(), &depthDesc, m_ShadowDepthView.GetAddressOf())) &&
            SUCCEEDED(m_Device->CreateShaderResourceView(m_ShadowTexture.Get(), &resourceDesc, m_ShadowResourceView.GetAddressOf())) &&
            SUCCEEDED(m_Device->CreateTexture2D(&shadowDesc, nullptr, m_ShadowStaticTexture.GetAddressOf())) &&
            SUCCEEDED(m_Device->CreateDepthStencilView(m_ShadowStaticTexture.Get(), &depthDesc, m_ShadowStaticDepthView.GetAddressOf())) &&
            SUCCEEDED(m_Device->CreateShaderResourceView(m_ShadowStaticTexture.Get(), &resourceDesc, m_ShadowStaticResourceView.GetAddressOf()));
        if (!isCreated) {
            LogError("影の地図（シャドウマップ）を作れませんでした。平行光源の影は付きません。");
        }
        return isCreated;
    }

    bool Renderer::CreateLocalShadowMaps(uint32_t size)
    {
        m_LocalShadowResourceView.Reset();
        m_LocalShadowStaticResourceView.Reset();
        for (uint32_t slot = 0; slot < MaxLocalShadows; ++slot) {
            m_LocalShadowDepthViews[slot].Reset();
            m_LocalShadowStaticDepthViews[slot].Reset();
            m_LocalShadowStaticSliceViews[slot].Reset();
        }
        m_LocalShadowTexture.Reset();
        m_LocalShadowStaticTexture.Reset();
        m_LocalShadowMapSize = size;

        // 明かり1つにつき1層の配列テクスチャ。書く側のViewは層ごとに、読む側のViewは全体で1つ作る。
        D3D11_TEXTURE2D_DESC localShadowDesc{};
        localShadowDesc.Width = size;
        localShadowDesc.Height = size;
        localShadowDesc.MipLevels = 1;
        localShadowDesc.ArraySize = MaxLocalShadows;
        localShadowDesc.Format = DXGI_FORMAT_R32_TYPELESS;
        localShadowDesc.SampleDesc.Count = 1;
        localShadowDesc.Usage = D3D11_USAGE_DEFAULT;
        localShadowDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
        // 使う地図と、焼いた地図（動かない物だけ）。同じ形で2組作る。
        bool isCreated =
            SUCCEEDED(m_Device->CreateTexture2D(&localShadowDesc, nullptr, m_LocalShadowTexture.GetAddressOf())) &&
            SUCCEEDED(m_Device->CreateTexture2D(&localShadowDesc, nullptr, m_LocalShadowStaticTexture.GetAddressOf()));
        for (uint32_t slot = 0; isCreated && slot < MaxLocalShadows; ++slot) {
            D3D11_DEPTH_STENCIL_VIEW_DESC sliceDesc{};
            sliceDesc.Format = DXGI_FORMAT_D32_FLOAT;
            sliceDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
            sliceDesc.Texture2DArray.FirstArraySlice = slot;
            sliceDesc.Texture2DArray.ArraySize = 1;
            // 焼いた地図は、戻す時に1層だけを読むので、層ごとの読む側のViewも作る。
            D3D11_SHADER_RESOURCE_VIEW_DESC sliceResourceDesc{};
            sliceResourceDesc.Format = DXGI_FORMAT_R32_FLOAT;
            sliceResourceDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
            sliceResourceDesc.Texture2DArray.MipLevels = 1;
            sliceResourceDesc.Texture2DArray.FirstArraySlice = slot;
            sliceResourceDesc.Texture2DArray.ArraySize = 1;
            isCreated =
                SUCCEEDED(m_Device->CreateDepthStencilView(m_LocalShadowTexture.Get(), &sliceDesc, m_LocalShadowDepthViews[slot].GetAddressOf())) &&
                SUCCEEDED(m_Device->CreateDepthStencilView(m_LocalShadowStaticTexture.Get(), &sliceDesc, m_LocalShadowStaticDepthViews[slot].GetAddressOf())) &&
                SUCCEEDED(m_Device->CreateShaderResourceView(m_LocalShadowStaticTexture.Get(), &sliceResourceDesc, m_LocalShadowStaticSliceViews[slot].GetAddressOf()));
            // 描かれるまでは、どこも「一番遠い」（影なし）にしておく。
            if (isCreated) {
                m_DeviceContext->ClearDepthStencilView(m_LocalShadowDepthViews[slot].Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
                m_DeviceContext->ClearDepthStencilView(m_LocalShadowStaticDepthViews[slot].Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
            }
        }
        if (isCreated) {
            D3D11_SHADER_RESOURCE_VIEW_DESC arrayDesc{};
            arrayDesc.Format = DXGI_FORMAT_R32_FLOAT;
            arrayDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
            arrayDesc.Texture2DArray.MipLevels = 1;
            arrayDesc.Texture2DArray.ArraySize = MaxLocalShadows;
            isCreated = SUCCEEDED(m_Device->CreateShaderResourceView(
                m_LocalShadowTexture.Get(), &arrayDesc, m_LocalShadowResourceView.GetAddressOf())) &&
                SUCCEEDED(m_Device->CreateShaderResourceView(
                    m_LocalShadowStaticTexture.Get(), &arrayDesc, m_LocalShadowStaticResourceView.GetAddressOf()));
        }
        if (!isCreated) {
            LogError("明かりごとの影の地図を作れませんでした。照明の影は付きません。");
        }
        // 作り直した地図は空なので、明かりが焼いておいた影を全部描き直させる。
        InvalidateLocalShadows();
        return isCreated;
    }

    bool Renderer::CreateShadowRestoreResources()
    {
        // 焼いた地図の深度を、そのまま使う地図へ書く。画面全体を覆う三角形を1枚描き、範囲はシザー（切り抜き）で絞る。
        static const char source[] =
            "Texture2D StaticMap : register(t0);\n"
            "float4 VS(uint id : SV_VertexID) : SV_Position {\n"
            "    float2 uv = float2((id << 1) & 2, id & 2);\n"
            "    return float4(uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);\n"
            "}\n"
            "float PS(float4 position : SV_Position) : SV_Depth {\n"
            "    return StaticMap.Load(int3(position.xy, 0)).r;\n"
            "}\n"
            "Texture2DArray StaticSlice : register(t0);\n"
            "float PSArray(float4 position : SV_Position) : SV_Depth {\n"
            "    return StaticSlice.Load(int4(position.xy, 0, 0)).r;\n"
            "}\n";
        ComPtr<ID3DBlob> vertexBlob;
        ComPtr<ID3DBlob> pixelBlob;
        ComPtr<ID3DBlob> errorBlob;
        bool isCreated =
            SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "ShadowRestore", nullptr, nullptr, "VS", "vs_5_0", 0, 0,
                vertexBlob.GetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) &&
            SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "ShadowRestore", nullptr, nullptr, "PS", "ps_5_0", 0, 0,
                pixelBlob.GetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) &&
            SUCCEEDED(m_Device->CreateVertexShader(vertexBlob->GetBufferPointer(), vertexBlob->GetBufferSize(), nullptr,
                m_ShadowRestoreVertexShader.GetAddressOf())) &&
            SUCCEEDED(m_Device->CreatePixelShader(pixelBlob->GetBufferPointer(), pixelBlob->GetBufferSize(), nullptr,
                m_ShadowRestorePixelShader.GetAddressOf())) &&
            SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "ShadowRestore", nullptr, nullptr, "PSArray", "ps_5_0", 0, 0,
                pixelBlob.ReleaseAndGetAddressOf(), errorBlob.ReleaseAndGetAddressOf())) &&
            SUCCEEDED(m_Device->CreatePixelShader(pixelBlob->GetBufferPointer(), pixelBlob->GetBufferSize(), nullptr,
                m_ShadowRestoreArrayPixelShader.GetAddressOf()));
        // 深度を比べずに、そのまま書く設定。
        D3D11_DEPTH_STENCIL_DESC depthDesc{};
        depthDesc.DepthEnable = TRUE;
        depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        depthDesc.DepthFunc = D3D11_COMPARISON_ALWAYS;
        isCreated = isCreated && SUCCEEDED(m_Device->CreateDepthStencilState(&depthDesc, m_DepthStateAlwaysWrite.GetAddressOf()));
        // 四角い範囲の外へは書かない設定（裏表は問わない）。
        D3D11_RASTERIZER_DESC rasterizerDesc{};
        rasterizerDesc.FillMode = D3D11_FILL_SOLID;
        rasterizerDesc.CullMode = D3D11_CULL_NONE;
        rasterizerDesc.DepthClipEnable = TRUE;
        rasterizerDesc.ScissorEnable = TRUE;
        isCreated = isCreated && SUCCEEDED(m_Device->CreateRasterizerState(&rasterizerDesc, m_RasterizerStateScissor.GetAddressOf()));
        if (!isCreated) {
            LogError("影の地図を戻すための道具を作れませんでした。平行光源の影は付きません。");
        }
        return isCreated;
    }

    void Renderer::ApplyGraphicsSettings()
    {
        const GraphicsSettings& settings = GraphicsSettings::Instance();
        if (settings.GetVersion() == m_AppliedGraphicsVersion || !m_Device) {
            return;
        }
        m_AppliedGraphicsVersion = settings.GetVersion();
        const GraphicsSettingsData& data = settings.Get();
        // 焼いた影は、設定（薄い物に影を落とさせるか、など）で中身が変わるので、焼き直させる。
        InvalidateLocalShadows();
        // 作り直しが要るのは、地図の大きさが変わった時だけ。ほかの値は、毎フレームの定数として読まれる。
        if (data.ShadowMapSize != m_ShadowMapSize) {
            // 読む側へ付けたままでは作り直せないので、外しておく。
            UploadShadowConstants(false, Matrix4x4::Identity, 1.0f);
            CreateShadowMaps(data.ShadowMapSize);
        }
        if (data.LocalShadowMapSize != m_LocalShadowMapSize) {
            ID3D11ShaderResourceView* none = nullptr;
            m_DeviceContext->PSSetShaderResources(2, 1, &none);
            CreateLocalShadowMaps(data.LocalShadowMapSize);
        }
        if (data.Anisotropy != m_TextureSamplerAnisotropy) {
            CreateTextureSampler(data.Anisotropy);
        }
    }

    HRESULT Renderer::CreateTextureSampler(uint32_t anisotropy)
    {
        // 端は折り返し（画像を繰り返して貼る）。縮小画像は全部の段を使う。
        // 異方性の倍率が1の時は、異方性を使わず、縮小画像の段の間をなめらかにつなぐだけにする（トライリニア）。
        D3D11_SAMPLER_DESC samplerDesc{};
        samplerDesc.Filter = anisotropy > 1 ? D3D11_FILTER_ANISOTROPIC : D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDesc.MaxAnisotropy = (std::clamp)(anisotropy, 1u, 16u);
        samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
        ComPtr<ID3D11SamplerState> sampler;
        const HRESULT result = m_Device->CreateSamplerState(&samplerDesc, sampler.GetAddressOf());
        if (FAILED(result)) {
            LogError("画像のサンプラーを作れませんでした（異方性 " + std::to_string(anisotropy) + "x）。前のサンプラーのまま描きます。");
            return result;
        }
        m_TextureSampler = std::move(sampler);
        m_TextureSamplerAnisotropy = anisotropy;
        m_DeviceContext->PSSetSamplers(0, 1, m_TextureSampler.GetAddressOf());
        return S_OK;
    }

    // -----------------------------------------------------------------------------
    // 平行光源の影（シャドウマップ）
    // -----------------------------------------------------------------------------
    void Renderer::UploadShadowConstants(bool enabled, const Matrix4x4& lightViewProjection, float depthRange)
    {
        if (!m_ShadowBuffer) {
            return;
        }
        const GraphicsSettingsData& graphics = GraphicsSettings::Instance().Get();
        ShadowConstants constants{};
        // ほかの行列と同じく、HLSL側の行列配置に合わせて転置して送る。
        constants.LightViewProjection = lightViewProjection.Transpose();
        constants.Enable = enabled ? 1.0f : 0.0f;
        constants.Strength = m_ShadowStrength;
        constants.TexelSize = 1.0f / static_cast<float>((std::max)(m_ShadowMapSize, 1u));
        constants.DepthBias = ShadowDepthBiasUnits / (std::max)(depthRange, 1.0f);
        constants.NormalOffset = ShadowNormalOffsetUnits;
        // 描画設定の値。明かりごとの影も、同じ定数バッファから読む。
        constants.FilterTaps = static_cast<float>(graphics.ShadowFilterTaps);
        constants.FilterFadeDistance = graphics.ShadowFilterFadeDistance;
        constants.LocalTexelSize = 1.0f / static_cast<float>((std::max)(m_LocalShadowMapSize, 1u));
        constants.LocalFilterTaps = static_cast<float>(graphics.LocalShadowFilterTaps);
        // カメラの位置は、直前に描いた時の物（この後のカメラの描画で1フレーム分だけ新しくなる。ならしを減らす境目にしか使わない）。
        constants.CameraPosition = m_CurrentViewMatrix.Invert().Translation();
        m_DeviceContext->UpdateSubresource(m_ShadowBuffer.Get(), 0, nullptr, &constants, 0, 0);
        m_DeviceContext->PSSetConstantBuffers(6, 1, m_ShadowBuffer.GetAddressOf());
        // 影なしの時は、シャドウマップを外しておく（シェーダーも読まない）。
        ID3D11ShaderResourceView* shadowMap = enabled ? m_ShadowResourceView.Get() : nullptr;
        m_IsShadowMapBound = enabled;
        m_DeviceContext->PSSetShaderResources(1, 1, &shadowMap);
        m_DeviceContext->PSSetSamplers(1, 1, m_ShadowSampler.GetAddressOf());
    }

    bool Renderer::PrepareShadowPass(const Vector3& center, float radius)
    {
        m_IsShadowPrepared = false;
        Vector3 direction(m_Light.Direction.x, m_Light.Direction.y, m_Light.Direction.z);
        // 書く間は、同じ画像をテクスチャとして読ませない（影なしの値を送って外す）。影を付けられない時も、このまま影なしになる。
        UploadShadowConstants(false, Matrix4x4::Identity, 1.0f);
        if (!m_IsShadowEnabled || m_Light.Enable == FALSE || !m_ShadowDepthView || !m_ShadowResourceView ||
            !m_ShadowStaticDepthView || !m_ShadowStaticResourceView || !m_ShadowRestorePixelShader ||
            !(radius > 0.0f) || direction.LengthSquared() <= 1.0e-8f) {
            return false;
        }
        direction.Normalize();

        // 光の向きの手前側へ、範囲の球の外まで下がった所から、球の中心を見る。平行光源なので、遠近の無い平行投影にする。
        const float distance = radius + ShadowLightMargin;
        const Vector3 eye = center - direction * distance;
        // 真上・真下に近い光では、上向きの基準をZへ替える（視線と平行だと行列を作れない）。
        const Vector3 up = std::abs(direction.y) > 0.99f ? Vector3::UnitZ : Vector3::UnitY;
        m_ShadowDepthRange = distance + radius;
        m_ShadowView = DirectX::XMMatrixLookAtLH(eye, center, up);
        m_ShadowProjection = DirectX::XMMatrixOrthographicLH(radius * 2.0f, radius * 2.0f, 1.0f, m_ShadowDepthRange);
        // 地図の幅が、ワールドの「半径 × 2」に当たる。
        m_ShadowTexelsPerUnit = static_cast<float>(m_ShadowMapSize) / (radius * 2.0f);
        m_IsShadowPrepared = true;
        return true;
    }

    bool Renderer::NeedsStaticShadowBake() noexcept
    {
        return !m_IsShadowBaked || m_BakedShadowSceneVersion != m_StaticSceneVersion ||
            m_BakedShadowViewProjection != m_ShadowView * m_ShadowProjection;
    }

    bool Renderer::BeginStaticShadowPass()
    {
        if (!m_IsShadowPrepared) {
            return false;
        }
        m_DeviceContext->OMSetRenderTargets(0, nullptr, m_ShadowStaticDepthView.Get());
        SetFullViewport(m_DeviceContext.Get(), m_ShadowMapSize, m_ShadowMapSize);
        m_DeviceContext->ClearDepthStencilView(m_ShadowStaticDepthView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);

        // 各物体のDrawは変えず、カメラの行列だけを光の行列へ差し替える（エディタの自由カメラと同じ仕組み）。
        // 色の描画先が無いので、ピクセルシェーダーの出す色は捨てられ、光からの距離（深度）だけが残る。
        // 差し替える前のカメラの行列は、終わったら戻せるように覚えておく。
        m_SavedViewMatrix = m_CurrentViewMatrix;
        m_SavedProjectionMatrix = m_CurrentProjectionMatrix;
        SetCameraOverride(m_ShadowView, m_ShadowProjection);
        m_IsShadowPass = true;
        m_IsStaticShadowPass = true;
        InvalidateStateCache();
        return true;
    }

    void Renderer::RestoreShadowRects(const std::vector<D3D11_RECT>& rects)
    {
        if (rects.empty()) {
            return;
        }
        // 焼いた地図の深度を、四角い範囲ごとに、使う地図へそのまま書く。
        ID3D11ShaderResourceView* staticMap = m_ShadowStaticResourceView.Get();
        m_DeviceContext->IASetInputLayout(nullptr);
        m_DeviceContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_DeviceContext->VSSetShader(m_ShadowRestoreVertexShader.Get(), nullptr, 0);
        m_DeviceContext->PSSetShader(m_ShadowRestorePixelShader.Get(), nullptr, 0);
        m_DeviceContext->PSSetShaderResources(0, 1, &staticMap);
        m_DeviceContext->OMSetDepthStencilState(m_DepthStateAlwaysWrite.Get(), 0);
        m_DeviceContext->RSSetState(m_RasterizerStateScissor.Get());
        for (const D3D11_RECT& rect : rects) {
            m_DeviceContext->RSSetScissorRects(1, &rect);
            m_DeviceContext->Draw(3, 0);
        }
        // 設定を元へ戻す（シェーダーと頂点の並びは、この後の各物体のDrawが付け直す。覚えも捨てる）。
        ID3D11ShaderResourceView* none = nullptr;
        m_DeviceContext->PSSetShaderResources(0, 1, &none);
        InvalidateStateCache();
        m_DeviceContext->RSSetState(m_RasterizerState.Get());
        m_DeviceContext->OMSetDepthStencilState(m_DepthStateEnable.Get(), 0);
    }

    bool Renderer::BeginMovingShadowPass(const ShadowCaster* casters, uint32_t count)
    {
        if (!m_IsShadowPrepared || !m_IsShadowBaked) {
            return false;
        }
        // 今のフレームで動く物が居る範囲を、地図の画素の四角へ直す（球を光の向きへ映した円を包む四角。少し広げる）。
        constexpr LONG RectMargin = 4;
        const LONG size = static_cast<LONG>(m_ShadowMapSize);
        const Matrix4x4 viewProjection = m_ShadowView * m_ShadowProjection;
        std::vector<D3D11_RECT> currentRects;
        currentRects.reserve(count);
        for (uint32_t index = 0; casters && index < count; ++index) {
            const Vector3 projected = Vector3::Transform(casters[index].Center, viewProjection);
            const float centerX = (projected.x * 0.5f + 0.5f) * static_cast<float>(m_ShadowMapSize);
            const float centerY = (-projected.y * 0.5f + 0.5f) * static_cast<float>(m_ShadowMapSize);
            const float radius = casters[index].Radius * m_ShadowTexelsPerUnit;
            D3D11_RECT rect{};
            rect.left = (std::max)(static_cast<LONG>(std::floor(centerX - radius)) - RectMargin, 0L);
            rect.top = (std::max)(static_cast<LONG>(std::floor(centerY - radius)) - RectMargin, 0L);
            rect.right = (std::min)(static_cast<LONG>(std::ceil(centerX + radius)) + RectMargin, size);
            rect.bottom = (std::min)(static_cast<LONG>(std::ceil(centerY + radius)) + RectMargin, size);
            if (rect.left < rect.right && rect.top < rect.bottom) {
                currentRects.push_back(rect);
            }
        }
        if (m_ShadowMovingRects.empty() && currentRects.empty()) {
            return false;
        }

        m_DeviceContext->OMSetRenderTargets(0, nullptr, m_ShadowDepthView.Get());
        SetFullViewport(m_DeviceContext.Get(), m_ShadowMapSize, m_ShadowMapSize);
        // 前のフレームで動く物を描いた所を、焼いた地図（動かない物だけ）へ戻す。
        RestoreShadowRects(m_ShadowMovingRects);
        m_ShadowMovingRects = std::move(currentRects);
        if (m_ShadowMovingRects.empty()) {
            m_DeviceContext->OMSetRenderTargets(0, nullptr, nullptr);
            return false;
        }

        m_SavedViewMatrix = m_CurrentViewMatrix;
        m_SavedProjectionMatrix = m_CurrentProjectionMatrix;
        SetCameraOverride(m_ShadowView, m_ShadowProjection);
        m_IsShadowPass = true;
        m_IsStaticShadowPass = false;
        return true;
    }

    void Renderer::EndShadowPass()
    {
        if (!m_IsShadowPass) {
            return;
        }
        m_IsShadowPass = false;
        ClearCameraOverride();
        // 「今のカメラ」を、影を描く前の物へ戻す。戻さないと、次にカメラが描かれるまでの間、光から見た行列が
        // 今のカメラとして読まれる（場所ごとの明かりを、カメラに近い順に選ぶ所など）。
        SetViewMatrix(&m_SavedViewMatrix);
        SetProjectionMatrix(&m_SavedProjectionMatrix);
        // 深度の描画先から外す（描画先は、この後のBeginが戻す）。
        m_DeviceContext->OMSetRenderTargets(0, nullptr, nullptr);
        if (m_IsStaticShadowPass) {
            // 動かない物を焼いた時は、使う地図へ全体を写す（焼き直した時の1回だけ）。動く物を描いた範囲の覚えも消す。
            m_DeviceContext->CopyResource(m_ShadowTexture.Get(), m_ShadowStaticTexture.Get());
            m_ShadowMovingRects.clear();
            m_IsShadowBaked = true;
            m_BakedShadowSceneVersion = m_StaticSceneVersion;
            m_BakedShadowViewProjection = m_ShadowView * m_ShadowProjection;
            m_IsStaticShadowPass = false;
        }
    }

    void Renderer::FinishShadowPass()
    {
        if (!m_IsShadowPrepared) {
            return;
        }
        UploadShadowConstants(true, m_ShadowView * m_ShadowProjection, m_ShadowDepthRange);
    }

    /**
     * @brief 指定したブレンドステートをセットします。
     * @param nBlendState 使用するブレンドステートの種類
     */
    void Renderer::SetBlendState(int nBlendState)
    {
        if (nBlendState >= 0 && nBlendState < MAX_BLENDSTATE) {
            float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
            m_DeviceContext->OMSetBlendState(m_BlendState[nBlendState].Get(), blendFactor, 0xffffffff);
        }
    }

} // namespace Engine
