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
#include "GraphicsSettings/GraphicsSettings.h"
#include "ReflectionProbeRenderer/ReflectionProbeRenderer.h"
#include "AmbientOcclusionRenderer/AmbientOcclusionRenderer.h"
#include "GpuTimer/GpuTimer.h"
#include "PostProcessRenderer/PostProcessRenderer.h"
#include "ShadowMapRenderer/ShadowMapRenderer.h"
#include "ShaderSlots.h"
#include "../Utility/FrameProfiler/FrameProfiler.h"
#include "../Utility/Debug/Debug.h"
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

    ComPtr<ID3D11Buffer> Renderer::m_ObjectBuffer;
    ComPtr<ID3D11Buffer> Renderer::m_MaterialBuffer;
    ComPtr<ID3D11Buffer> Renderer::m_LightBuffer;
    ComPtr<ID3D11Buffer> Renderer::m_BoneBuffer;
    ComPtr<ID3D11RasterizerState> Renderer::m_RasterizerState;
    uint32_t Renderer::m_AppliedGraphicsVersion = 0;
    ComPtr<ID3D11SamplerState> Renderer::m_TextureSampler;
    uint32_t Renderer::m_TextureSamplerAnisotropy = 0;
    float Renderer::m_TextureSamplerMinLod = 0.0f;
    ComPtr<ID3D11Buffer> Renderer::m_LocalLightBuffer;
    bool Renderer::m_IsDebugLayerRequested = false;
    uint32_t Renderer::m_DebugLayerMessageCount = 0;
    std::array<LocalLightData, 32> Renderer::m_LocalLights;
    uint32_t Renderer::m_LocalLightCount = 0;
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
    bool Renderer::m_IsHighPerformanceGpuPreferred = true;
    uint32_t Renderer::m_BackBufferWidth = 0;
    uint32_t Renderer::m_BackBufferHeight = 0;
    HdrColorTarget Renderer::m_SceneColor;
    ComPtr<ID3D11Buffer> Renderer::m_CameraBuffer;
    float Renderer::m_Exposure = 1.0f;
    ID3D11ShaderResourceView* Renderer::m_ResolveSource = nullptr;
    ID3D11RenderTargetView* Renderer::m_ResolveDestination = nullptr;
    ID3D11DepthStencilView* Renderer::m_ResolveDepth = nullptr;
    bool Renderer::m_IsResolveSourceMultisampled = false;
    HdrColorTarget* Renderer::m_ResolveTarget = nullptr;

    namespace {
        // HLSLのCameraBuffer（CameraBuffer.hlsli）と同じ並び。描く視点の値。
        struct CameraConstants {
            Matrix4x4 View;				// 転置して入れる
            Matrix4x4 Projection;		// 転置して入れる
            Vector3 CameraPosition;		// 今の視点の位置（ワールド）
            float ScreenOcclusion;		// 環境光の遮蔽の使い方（0：使わない、1：使う、2：遮蔽の値だけを描く。AmbientOcclusionRenderer が決める）
        };
        static_assert(sizeof(CameraConstants) % 16 == 0, "定数バッファの大きさは16の倍数にします。");
        // 今の視点の値。SetViewMatrix・SetProjectionMatrix・SetScreenOcclusionMode が書き、そのたびに送る。
        CameraConstants g_cameraConstants{};
        // HLSLのLocalLightBufferと同じ並び。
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
        // HLSLのObjectLightBufferと同じ並び。
        struct ObjectLightConstants {
            int32_t Count;		// 調べる明かりの数。負なら、全部の明かりを調べる
            int32_t Padding[3];
            int32_t Indices[Renderer::MaxObjectLights];	// 明かりの番号（LocalLightsの添字）
            Vector4 FillDirection;		// 補助光：xyz 面から光への向き（正規化済み）
            Vector4 FillRadiance;		// 補助光：rgb 色 × 明るさ（0なら照らさない）
        };
        // HLSLのObjectBufferと同じ並び。物ごとの値を1つの箱にまとめる（頂点シェーダーがワールド行列を、ピクセルシェーダーが明かりの一覧を読む）。
        struct ObjectConstants {
            Matrix4x4 World;				// 転置して入れる
            ObjectLightConstants Lights;
        };
        static_assert(sizeof(ObjectConstants) % 16 == 0, "定数バッファの大きさは16の倍数にします。");
        // 次に送る物ごとの値。SetWorldMatrix・SetObjectLights が書き、CommitObjectConstants が描く前に1回だけ送る。
        ObjectConstants g_objectConstants{};
        bool g_isObjectConstantsDirty = true;

        // 補助光を、送る形（向きは正規化、明るさは負やNaNを0）へ直して書く。nullptr・向きが無い時は 0（照らさない）。
        void WriteFillLight(ObjectLightConstants& constants, const ObjectFillLight* fill)
        {
            constants.FillDirection = Vector4::Zero;
            constants.FillRadiance = Vector4::Zero;
            if (!fill) {
                return;
            }
            const float lengthSquared = fill->Direction.LengthSquared();
            if (!(lengthSquared > 1.0e-8f) || !std::isfinite(lengthSquared)) {
                return;
            }
            const auto sanitize = [](float value) { return std::isfinite(value) && value > 0.0f ? value : 0.0f; };
            const Vector3 radiance(sanitize(fill->Radiance.x), sanitize(fill->Radiance.y), sanitize(fill->Radiance.z));
            if (radiance.x <= 0.0f && radiance.y <= 0.0f && radiance.z <= 0.0f) {
                return;
            }
            const Vector3 direction = fill->Direction / std::sqrt(lengthSquared);
            constants.FillDirection = Vector4(direction.x, direction.y, direction.z, 0.0f);
            constants.FillRadiance = Vector4(radiance.x, radiance.y, radiance.z, 0.0f);
        }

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

    bool HdrColorTarget::EnsureBloomImages()
    {
        if (BloomTexture) {
            return true;
        }
        ID3D11Device* device = Renderer::GetDevice();
        if (!device || !RenderTargetView) {
            return false;
        }
        // 一番上の段は半分の大きさ。そこから、短い辺が4画素より小さくならない所まで（多くて BloomLevelMax 段）半分にしていく。
        // 段が深いほど、遠くまでにじむ（1920×1080 なら 960×540 〜 30×16 の6段）。
        const uint32_t baseWidth = (std::max)(Width / 2, 1u);
        const uint32_t baseHeight = (std::max)(Height / 2, 1u);
        int levelCount = 1;
        while (levelCount < BloomLevelMax && ((std::min)(baseWidth, baseHeight) >> levelCount) >= 4) {
            ++levelCount;
        }
        D3D11_TEXTURE2D_DESC textureDesc{};
        textureDesc.Width = baseWidth;
        textureDesc.Height = baseHeight;
        textureDesc.MipLevels = static_cast<UINT>(levelCount);
        textureDesc.ArraySize = 1;
        // にじんだ光は、なめらかに広がるだけなので、透明度も細かな精度も要らない（読み書きの量を半分にする）。
        textureDesc.Format = DXGI_FORMAT_R11G11B10_FLOAT;
        textureDesc.SampleDesc.Count = 1;
        textureDesc.Usage = D3D11_USAGE_DEFAULT;
        textureDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        bool isCreated = SUCCEEDED(device->CreateTexture2D(&textureDesc, nullptr, BloomTexture.ReleaseAndGetAddressOf()));
        for (int level = 0; level < levelCount && isCreated; ++level) {
            D3D11_RENDER_TARGET_VIEW_DESC targetDesc{};
            targetDesc.Format = textureDesc.Format;
            targetDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            targetDesc.Texture2D.MipSlice = static_cast<UINT>(level);
            D3D11_SHADER_RESOURCE_VIEW_DESC resourceDesc{};
            resourceDesc.Format = textureDesc.Format;
            resourceDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            resourceDesc.Texture2D.MostDetailedMip = static_cast<UINT>(level);
            resourceDesc.Texture2D.MipLevels = 1;
            isCreated =
                SUCCEEDED(device->CreateRenderTargetView(BloomTexture.Get(), &targetDesc,
                    BloomRenderTargetView[level].ReleaseAndGetAddressOf())) &&
                SUCCEEDED(device->CreateShaderResourceView(BloomTexture.Get(), &resourceDesc,
                    BloomShaderResourceView[level].ReleaseAndGetAddressOf()));
            BloomWidth[level] = (std::max)(baseWidth >> level, 1u);
            BloomHeight[level] = (std::max)(baseHeight >> level, 1u);
        }
        if (!isCreated) {
            ReleaseBloomImages();
            return false;
        }
        BloomLevelCount = levelCount;
        return true;
    }

    void HdrColorTarget::ReleaseBloomImages() noexcept
    {
        for (int level = 0; level < BloomLevelMax; ++level) {
            BloomShaderResourceView[level].Reset();
            BloomRenderTargetView[level].Reset();
            BloomWidth[level] = 0;
            BloomHeight[level] = 0;
        }
        BloomTexture.Reset();
        BloomLevelCount = 0;
    }

    void HdrColorTarget::Release() noexcept
    {
        ReleaseBloomImages();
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
        check(CreateTextureSampler(GraphicsSettings::Instance().Get().Anisotropy, GraphicsSettings::Instance().Get().GetTextureMinLod()), "SamplerState");

		// HLSLと同じ番号（ShaderSlots.hlsli の表）へ、行列・Material・LightのBufferを登録する。
        D3D11_BUFFER_DESC bufferDesc{};
        bufferDesc.ByteWidth = sizeof(Matrix4x4);
        bufferDesc.Usage = D3D11_USAGE_DEFAULT;
        bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bufferDesc.CPUAccessFlags = 0;
        bufferDesc.MiscFlags = 0;
        bufferDesc.StructureByteStride = sizeof(float);

        // 描く視点（ビュー・射影の行列、カメラの位置、環境光の遮蔽の使い方）。頂点・ピクセルの両方が読む。
        bufferDesc.ByteWidth = sizeof(CameraConstants);
        check(m_Device->CreateBuffer(&bufferDesc, nullptr, m_CameraBuffer.GetAddressOf()), "定数バッファ（Camera）");
        m_DeviceContext->VSSetConstantBuffers(ShaderSlot::Camera, 1, m_CameraBuffer.GetAddressOf());
        m_DeviceContext->PSSetConstantBuffers(ShaderSlot::Camera, 1, m_CameraBuffer.GetAddressOf());
        g_cameraConstants = CameraConstants{};

        // 物ごとの値（ワールド行列と、届く明かりの一覧）。頂点・ピクセルの両方が読む。
        bufferDesc.ByteWidth = sizeof(ObjectConstants);
        check(m_Device->CreateBuffer(&bufferDesc, nullptr, m_ObjectBuffer.GetAddressOf()), "定数バッファ（Object）");
        m_DeviceContext->VSSetConstantBuffers(ShaderSlot::Object, 1, m_ObjectBuffer.GetAddressOf());
        m_DeviceContext->PSSetConstantBuffers(ShaderSlot::Object, 1, m_ObjectBuffer.GetAddressOf());
        g_objectConstants = ObjectConstants{};
        g_isObjectConstantsDirty = true;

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

        // --- 影（シャドウマップ。平行光源と、場所ごとの明かり。影の値・比べるサンプラー s1 も） ---
        if (!ShadowMapRenderer::Init()) {
            succeeded = false;
        }
        // --- 場所ごとの明かり ---
        // 毎フレーム全体を書き換えるので、Mapで書くDYNAMICにする。
        D3D11_BUFFER_DESC localLightDesc{};
        localLightDesc.ByteWidth = sizeof(LocalLightConstants);
        localLightDesc.Usage = D3D11_USAGE_DYNAMIC;
        localLightDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        localLightDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        check(m_Device->CreateBuffer(&localLightDesc, nullptr, m_LocalLightBuffer.GetAddressOf()), "定数バッファ（LocalLight）");

        // --- HDRの色をBackBufferへ写す（トーンマップ） ---
        // トーンマップ・画面全体の効果・FXAA（後処理）。
        if (!PostProcessRenderer::Init()) {
            succeeded = false;
        }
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

        m_DeviceContext->VSSetConstantBuffers(ShaderSlot::Material, 1, m_MaterialBuffer.GetAddressOf());
        m_DeviceContext->PSSetConstantBuffers(ShaderSlot::Material, 1, m_MaterialBuffer.GetAddressOf());

        m_DeviceContext->VSSetConstantBuffers(ShaderSlot::Light, 1, m_LightBuffer.GetAddressOf());
        m_DeviceContext->PSSetConstantBuffers(ShaderSlot::Light, 1, m_LightBuffer.GetAddressOf());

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
        m_ObjectBuffer.Reset();
        m_LightBuffer.Reset();
        m_BoneBuffer.Reset();
        m_LocalLightBuffer.Reset();
        m_ResolveSource = nullptr;
        m_ResolveDestination = nullptr;
        m_ResolveDepth = nullptr;
        m_IsResolveSourceMultisampled = false;
        m_ResolveTarget = nullptr;
        m_SceneColor.Release();
        m_CameraBuffer.Reset();
        PostProcessRenderer::Dispose();
        ReportDebugLayerMessages();
        g_debugInfoQueue.Reset();
        m_LocalLightCount = 0;
        GpuTimer::Dispose();
        ShadowMapRenderer::Dispose();
        m_TextureSampler.Reset();
        m_TextureSamplerAnisotropy = 0;
        m_TextureSamplerMinLod = 0.0f;
        m_RasterizerState.Reset();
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
        if (PostProcessRenderer::IsAvailable() && hdr.Ensure(width, height, GetSceneColorFormat(), sampleCount)) {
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
        if (settings.AntiAliasing != AntiAliasingMode::Msaa || !PostProcessRenderer::IsMultisampleAvailable() || !m_Device) {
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
        // トーンマップ → 画面全体の効果 → （描画設定がFXAAなら）FXAA で、写す先へ書く（→ PostProcessRenderer）。
        PostProcessRenderer::Resolve(source, m_IsResolveSourceMultisampled, resolveTarget, destination, depth);
        // シェーダーとt0を変えたので、覚えを捨てる。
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
		// DirectXMath側とHLSL側の行列配置を合わせるため、転置して覚える（送るのは CommitObjectConstants）。
        g_objectConstants.World = WorldMatrix->Transpose();
        g_isObjectConstantsDirty = true;
    }

    void Renderer::CommitObjectConstants()
    {
        if (!m_ObjectBuffer || !g_isObjectConstantsDirty) {
            return;
        }
        m_DeviceContext->UpdateSubresource(m_ObjectBuffer.Get(), 0, nullptr, &g_objectConstants, 0, 0);
        g_isObjectConstantsDirty = false;
    }

    /**
     * @brief 任意のビュー行列をシェーダーにセットします。
     * @param ViewMatrix ビュー行列へのポインタ
     */
    void Renderer::SetViewMatrix(Matrix4x4* ViewMatrix)
    {
		// Cameraが作った行列を、HLSLの視点の箱（CameraBuffer）へ渡す。
        // エディタの自由カメラが上書きしている間は、渡された行列の代わりに上書きの行列を使う。
        m_CurrentViewMatrix = m_HasCameraOverride ? m_OverrideViewMatrix : *ViewMatrix;
        m_IsFrustumDirty = true;
        g_cameraConstants.View = m_CurrentViewMatrix.Transpose();
        // 反射の計算に使うカメラの位置も、同じ行列から求めて送る（影の地図へ描く間は光の位置になるが、その間は反射を計算しない）。
        g_cameraConstants.CameraPosition = m_CurrentViewMatrix.Invert().Translation();
        UploadCameraConstants();
    }

    void Renderer::UploadCameraConstants()
    {
        if (!m_CameraBuffer) {
            return;
        }
        m_DeviceContext->UpdateSubresource(m_CameraBuffer.Get(), 0, nullptr, &g_cameraConstants, 0, 0);
    }

    void Renderer::SetScreenOcclusionMode(float mode)
    {
        if (g_cameraConstants.ScreenOcclusion == mode) {
            return;
        }
        g_cameraConstants.ScreenOcclusion = mode;
        UploadCameraConstants();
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
		// Cameraが作った行列を、HLSLの視点の箱（CameraBuffer）へ渡す。
        m_CurrentProjectionMatrix = m_HasCameraOverride ? m_OverrideProjectionMatrix : *ProjectionMatrix;
        m_IsFrustumDirty = true;
        g_cameraConstants.Projection = m_CurrentProjectionMatrix.Transpose();
        UploadCameraConstants();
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
		// C++とHLSLで同じ配置にしたMaterialDataをそのまま転送する。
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
        m_DeviceContext->VSSetConstantBuffers(ShaderSlot::Bone, 1, m_BoneBuffer.GetAddressOf());
    }

    /**
     * @brief ライト（光源）情報をセットします。
     * @param Light ライト情報
     */
    void Renderer::SetLight(LIGHT Light)
    {
        m_DeviceContext->UpdateSubresource(m_LightBuffer.Get(), 0, nullptr, &Light, 0, 0);
        m_DeviceContext->VSSetConstantBuffers(ShaderSlot::Light, 1, m_LightBuffer.GetAddressOf());
        m_DeviceContext->PSSetConstantBuffers(ShaderSlot::Light, 1, m_LightBuffer.GetAddressOf());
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
        m_DeviceContext->PSSetConstantBuffers(ShaderSlot::LocalLight, 1, m_LocalLightBuffer.GetAddressOf());
        // 明かりごとの影の地図（t2）と、比較用のサンプラー（s1）。
        ShadowMapRenderer::BindLocalShadowMaps();
        // 物ごとの一覧は、明かりの並びが変わったので「全部を調べる」へ戻しておく（物を描く時に選び直す）。
        SetAllObjectLights();
    }

    // -----------------------------------------------------------------------------
    // 物ごとの明かりの一覧
    // -----------------------------------------------------------------------------
    void Renderer::SetAllObjectLights(const ObjectFillLight* fill)
    {
        ObjectLightConstants constants{};
        constants.Count = -1;
        WriteFillLight(constants, fill);
        // 物ごとの値へ書く（送るのは CommitObjectConstants）。
        if (std::memcmp(&g_objectConstants.Lights, &constants, sizeof(ObjectLightConstants)) != 0) {
            g_objectConstants.Lights = constants;
            g_isObjectConstantsDirty = true;
        }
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

    void Renderer::SetObjectLights(const Vector3& center, float radius, const ObjectFillLight* fill)
    {
        ObjectLightConstants constants{};
        for (uint32_t index = 0; index < m_LocalLightCount; ++index) {
            if (!DoesLightReachSphere(m_LocalLights[index], center, radius)) {
                continue;
            }
            if (constants.Count >= static_cast<int32_t>(MaxObjectLights)) {
                // 入り切らないので、全部の明かりを調べさせる。
                SetAllObjectLights(fill);
                return;
            }
            constants.Indices[constants.Count++] = static_cast<int32_t>(index);
        }
        WriteFillLight(constants, fill);
        // 物ごとの値へ書く（送るのは CommitObjectConstants）。
        if (std::memcmp(&g_objectConstants.Lights, &constants, sizeof(ObjectLightConstants)) != 0) {
            g_objectConstants.Lights = constants;
            g_isObjectConstantsDirty = true;
        }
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
        // 影の地図は、大きさが変わった時だけ作り直す。
        ShadowMapRenderer::ApplyGraphicsSettings(data);
        if (data.Anisotropy != m_TextureSamplerAnisotropy || data.GetTextureMinLod() != m_TextureSamplerMinLod) {
            CreateTextureSampler(data.Anisotropy, data.GetTextureMinLod());
        }
    }

    HRESULT Renderer::CreateTextureSampler(uint32_t anisotropy, float minLod)
    {
        // 端は折り返し（画像を繰り返して貼る）。縮小画像は minLod の段から下を使う（テクスチャの品質。0なら全部の段）。
        // 異方性の倍率が1の時は、異方性を使わず、縮小画像の段の間をなめらかにつなぐだけにする（トライリニア）。
        D3D11_SAMPLER_DESC samplerDesc{};
        samplerDesc.Filter = anisotropy > 1 ? D3D11_FILTER_ANISOTROPIC : D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDesc.MaxAnisotropy = (std::clamp)(anisotropy, 1u, 16u);
        samplerDesc.MinLOD = minLod;
        samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
        ComPtr<ID3D11SamplerState> sampler;
        const HRESULT result = m_Device->CreateSamplerState(&samplerDesc, sampler.GetAddressOf());
        if (FAILED(result)) {
            LogError("画像のサンプラーを作れませんでした（異方性 " + std::to_string(anisotropy) + "x）。前のサンプラーのまま描きます。");
            return result;
        }
        m_TextureSampler = std::move(sampler);
        m_TextureSamplerAnisotropy = anisotropy;
        m_TextureSamplerMinLod = minLod;
        m_DeviceContext->PSSetSamplers(0, 1, m_TextureSampler.GetAddressOf());
        return S_OK;
    }

    // -----------------------------------------------------------------------------
    // 光から見た視点で描く（影の地図）
    // -----------------------------------------------------------------------------
    void Renderer::BeginLightView(const Matrix4x4& view, const Matrix4x4& projection)
    {
        // 差し替える前のカメラの行列は、終わったら戻せるように覚えておく。
        m_SavedViewMatrix = m_CurrentViewMatrix;
        m_SavedProjectionMatrix = m_CurrentProjectionMatrix;
        SetCameraOverride(view, projection);
        m_IsShadowPass = true;
    }

    bool Renderer::EndLightView()
    {
        if (!m_IsShadowPass) {
            return false;
        }
        m_IsShadowPass = false;
        ClearCameraOverride();
        SetViewMatrix(&m_SavedViewMatrix);
        SetProjectionMatrix(&m_SavedProjectionMatrix);
        return true;
    }

    void Renderer::SetViewportSize(uint32_t width, uint32_t height)
    {
        SetFullViewport(m_DeviceContext.Get(), width, height);
    }

    void Renderer::ResetRasterizerAndDepthState()
    {
        m_DeviceContext->RSSetState(m_RasterizerState.Get());
        m_DeviceContext->OMSetDepthStencilState(m_DepthStateEnable.Get(), 0);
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
