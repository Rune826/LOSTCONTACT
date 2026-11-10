#include <algorithm>
#include <cstdio>
#include <string>
#include "renderer.h"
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
    uint32_t Renderer::m_BackBufferWidth = 0;
    uint32_t Renderer::m_BackBufferHeight = 0;

    namespace {
        // 描画先の左上を原点とし、全体を覆うビューポートを設定する。
        void SetFullViewport(ID3D11DeviceContext* context, uint32_t width, uint32_t height)
        {
            D3D11_VIEWPORT viewport{};
            viewport.Width = static_cast<FLOAT>(width);
            viewport.Height = static_cast<FLOAT>(height);
            viewport.MinDepth = 0.0f;
            viewport.MaxDepth = 1.0f;
            viewport.TopLeftX = 0.0f;
            viewport.TopLeftY = 0.0f;
            context->RSSetViewports(1, &viewport);
        }

        // 深度Buffer（D32_FLOAT）とそのViewを作る。
        bool CreateDepthBuffer(ID3D11Device* device, uint32_t width, uint32_t height, ComPtr<ID3D11DepthStencilView>& view)
        {
            D3D11_TEXTURE2D_DESC textureDesc{};
            textureDesc.Width = width;
            textureDesc.Height = height;
            textureDesc.MipLevels = 1;
            textureDesc.ArraySize = 1;
            textureDesc.Format = DXGI_FORMAT_D32_FLOAT;
            textureDesc.SampleDesc.Count = 1;
            textureDesc.Usage = D3D11_USAGE_DEFAULT;
            textureDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
            ComPtr<ID3D11Texture2D> texture;
            if (FAILED(device->CreateTexture2D(&textureDesc, nullptr, texture.GetAddressOf()))) {
                return false;
            }
            D3D11_DEPTH_STENCIL_VIEW_DESC viewDesc{};
            viewDesc.Format = textureDesc.Format;
            viewDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
            return SUCCEEDED(device->CreateDepthStencilView(texture.Get(), &viewDesc, view.ReleaseAndGetAddressOf()));
        }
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

        hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            nullptr, 0, D3D11_SDK_VERSION, &swapChainDesc,
            m_SwapChain.GetAddressOf(),
            m_Device.GetAddressOf(),
            &m_FeatureLevel,
            m_DeviceContext.GetAddressOf());

        if (FAILED(hr) || !m_SwapChain || !m_Device) {
            LogError("Direct3D 11 のデバイスとスワップチェーンを作れませんでした。");
            return false;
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

        ComPtr<ID3D11RasterizerState> rs;
        check(m_Device->CreateRasterizerState(&rasterizerDesc, rs.GetAddressOf()), "RasterizerState");
        m_DeviceContext->RSSetState(rs.Get());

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

        // --- サンプラーステート設定 ---
        D3D11_SAMPLER_DESC samplerDesc{};
        samplerDesc.Filter = D3D11_FILTER_ANISOTROPIC;
        samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        //    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        //    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        //    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.MaxAnisotropy = 4;
        samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;

        ComPtr<ID3D11SamplerState> samplerState;
        check(m_Device->CreateSamplerState(&samplerDesc, samplerState.GetAddressOf()), "SamplerState");
        m_DeviceContext->PSSetSamplers(0, 1, samplerState.GetAddressOf());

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
		// Resource ManagerとComponentがGPU参照を手放した後に、Renderer所有分を逆順で解放する。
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
		// オフスクリーンへ描いた後でもBackBufferへ描けるよう、毎フレーム描画先を戻してから消す。
        BindBackBuffer();
        m_DeviceContext->ClearRenderTargetView(m_RenderTargetView.Get(), SceneClearColor);
        m_DeviceContext->ClearDepthStencilView(m_DepthStencilView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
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
        m_DeviceContext->OMSetRenderTargets(1, target.m_RenderTargetView.GetAddressOf(), target.m_DepthStencilView.Get());
        SetFullViewport(m_DeviceContext.Get(), target.m_Width, target.m_Height);
        m_DeviceContext->ClearRenderTargetView(target.m_RenderTargetView.Get(), SceneClearColor);
        m_DeviceContext->ClearDepthStencilView(target.m_DepthStencilView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
        return true;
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

    /**
     * @brief 描画を終了して、画面に表示します。
     *
     * @details
     * Presentでバックバッファとフロントバッファを入れ替えます。
     */
    void Renderer::End()
    {
        const HRESULT result = m_SwapChain->Present(1, 0);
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
        Matrix4x4 mat = m_CurrentViewMatrix.Transpose();
        m_DeviceContext->UpdateSubresource(m_ViewBuffer.Get(), 0, nullptr, &mat, 0, 0);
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
        Matrix4x4 mat = m_CurrentProjectionMatrix.Transpose();
        m_DeviceContext->UpdateSubresource(m_ProjectionBuffer.Get(), 0, nullptr, &mat, 0, 0);
    }

    /**
     * @brief マテリアル（表面材質）情報をセットします。
     * @param Material マテリアル情報
     */
    void Renderer::SetMaterial(const Resource::MaterialData& Material)
    {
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
