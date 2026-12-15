//! @file Renderer.h
//! @brief Direct3D 11の描画の基盤（Renderer）と、平行光源・明かり・描画先などの型

#pragma once
#include <array>
#include <d3d11.h>
#include <io.h>
#include <string>
#include <vector>
#include <wrl/client.h>
#include "../Utility/CommonTypes.h"
#include "../Utility/NonCopyable.h"

// DirectXTKのライブラリをリンク
#pragma comment(lib,"directxtk.lib")
#pragma comment(lib,"d3d11.lib")

namespace Engine {
	namespace Resource {
		// 前方宣言
		struct MaterialData;
	}

    //! 平行光源の値。HLSLのLightBufferと同じ並び。
    struct LIGHT
    {
        BOOL Enable = FALSE;   //!< 平行光源を使うか
        BOOL Dummy[3] = {};    //!< 並びを16バイトにそろえるための詰め物
        Vector4 Direction;     //!< 光の向き
        Color Diffuse;         //!< 拡散光の色
        Color Ambient;         //!< 環境光の色（上から来る分。リニアの値）
        //! 環境光の色（下から来る分。リニアの値）。
        //! @detail 面の向きと反射の向きで、上の色と混ぜる。
        Color AmbientGround;
    };

	//! 場所ごとの明かり（点光源・スポットライト）1つぶん。HLSLのLocalLightBufferの要素と同じ並び。
	struct LocalLightData
	{
		Vector4 PositionRange;		//!< xyz: 位置、w: 届く距離
		Vector4 Color;				//!< rgb: 色 × 明るさ
		Vector4 DirectionCosOuter;	//!< xyz: 照らす向き（スポット）、w: 縁の角度のcos
		Vector4 Params;				//!< x: ぼかしが始まる角度のcos、y: 1ならスポット・0なら点光源
		//! ワールドの位置を、この明かりから見た画面の位置へ直す行列（影を落とす明かりだけ）。
		Matrix4x4 ShadowViewProjection;
		//! x: 影の地図の番号（負なら影なし）、y・z: 影を描いた時の近い面・遠い面の距離。
		Vector4 ShadowParams = Vector4(-1.0f, 0.0f, 0.0f, 0.0f);
	};

	//! 1つの物だけを照らす補助光（フィルライト）。
	//! @detail 影を落とさない平行光で、ほかの物（床・壁）は照らさない。
	//! 暗い所でもPlayerの姿が分かるよう、カメラ側から弱く当てるのに使う。
	struct ObjectFillLight
	{
		Vector3 Direction;	//!< 面から光へ向かう向き（ワールド。長さは問わない）
		Vector3 Radiance;	//!< 色 × 明るさ（リニアの値）。0なら照らさない
	};

    //! 色の混ぜ方（ブレンドステート）の種類。SetBlendStateへ渡す。
    enum EBlendState {
        BS_NONE = 0,      //!< 混ぜない（不透明）
        BS_ALPHABLEND,    //!< 透明度で混ぜる（半透明）
        BS_ADDITIVE,      //!< 加算
        BS_SUBTRACTION,   //!< 減算
        MAX_BLENDSTATE    //!< 種類の数
    };

	//! 深度判定と深度バッファへの書き込み方法。
	//! @detail 不透明物はReadWrite、半透明物は後続描画を隠さないReadOnlyを使う。
	enum class DepthMode {
		ReadWrite, //!< 手前・奥を判定し、描いた深度も保存する。
		ReadOnly,  //!< 手前・奥は判定するが、深度は保存しない。
		Disabled,  //!< 深度を判定せず常に描画する。
	};

    class Renderer;

	//! 3Dを描く途中の、明るさを頭打ちにしない色の画像（HDR）。
	//! @detail 光の計算はリニアの値でここへ書き、最後に Renderer::ResolveScene が、明るさを画面に収めて（トーンマップ）sRGBへ直し、
	//! 表示する描画先へ写す。
	//! MSAA（描画設定のアンチエイリアス）の時は、1画素に複数の標本を持つ画像にする。深度は、色と同じ標本の数が要るので、
	//! 写す先（BackBufferやエディタの画像）の深度とは別に、この画像が自分の深度を持つ。
	struct HdrColorTarget {
		ComPtr<ID3D11Texture2D> Texture;						//!< 色の画像
		ComPtr<ID3D11RenderTargetView> RenderTargetView;		//!< 色の画像へ描くためのView
		ComPtr<ID3D11ShaderResourceView> ShaderResourceView;	//!< 色の画像をシェーダーから読むためのView
		ComPtr<ID3D11DepthStencilView> DepthStencilView;	//!< 色と同じ大きさ・同じ標本の数の深度
		uint32_t Width = 0;							//!< 幅（画素）
		uint32_t Height = 0;						//!< 高さ（画素）
		DXGI_FORMAT Format = DXGI_FORMAT_UNKNOWN;	//!< 色の画像の形式
		uint32_t SampleCount = 0;	//!< 1画素の標本の数（MSAAでなければ1）

		//--------------------------------------------------------------
		//! @name トーンマップした後の画像（FXAAの時だけ使う）
		//! @detail R8G8B8A8・sRGBの値。FXAAはここを読んで、縁をぼかしながら写す先へ書く。
		//! 写す先（BackBuffer）はシェーダーから読めないので、間に1枚要る。FXAAを初めて使う時に作る。
		//--------------------------------------------------------------
		//!@{

		ComPtr<ID3D11Texture2D> PostTexture;						//!< トーンマップした後の画像
		ComPtr<ID3D11RenderTargetView> PostRenderTargetView;		//!< トーンマップした後の画像へ描くためのView
		ComPtr<ID3D11ShaderResourceView> PostShaderResourceView;	//!< トーンマップした後の画像を読むためのView

		//!@}

		//--------------------------------------------------------------
		//! @name 環境光の遮蔽の画像（SSAO。AmbientOcclusionRendererの時だけ使う）
		//! @detail 初めて使う時に作る。
		//! 深度の下描き：カメラから見た深度だけを、本番の描画より先に描く先
		//! （1画素1標本。上の深度はMSAAの時にシェーダーから読めないので、別に持つ）。
		//! 遮蔽の画像：0が白（遮られていない）〜暗いほど遮られている。[0]が計算した物（ぼかした後もここへ戻す）、[1]がぼかしの途中。
		//--------------------------------------------------------------
		//!@{

		ComPtr<ID3D11Texture2D> PrepassDepthTexture;							//!< 深度の下描きの画像
		ComPtr<ID3D11DepthStencilView> PrepassDepthView;						//!< 深度の下描きを描くためのView
		ComPtr<ID3D11ShaderResourceView> PrepassDepthResourceView;				//!< 深度の下描きを読むためのView
		ComPtr<ID3D11Texture2D> OcclusionTexture[2];							//!< 遮蔽の画像（[0]が計算した物、[1]がぼかしの途中）
		ComPtr<ID3D11RenderTargetView> OcclusionRenderTargetView[2];			//!< 遮蔽の画像へ描くためのView
		ComPtr<ID3D11ShaderResourceView> OcclusionShaderResourceView[2];		//!< 遮蔽の画像を読むためのView

		//!@}

		//--------------------------------------------------------------
		//! @name 光のにじみの画像（ブルーム。PostProcessRendererの時だけ使う）
		//! @detail 縮小した画像の段（R11G11B10）。初めて使う時に作る。
		//! 1枚の画像の縮小画像（ミップ）を段として使う。[0]が半分の大きさで、段ごとにさらに半分。
		//! 段ごとに描く先と読む物を分けて持つ（ある段を読みながら、隣の段へ描くため）。
		//--------------------------------------------------------------
		//!@{

		static constexpr int BloomLevelMax = 6;										//!< 段の数の上限
		ComPtr<ID3D11Texture2D> BloomTexture;										//!< 段を縮小画像として持つ画像
		ComPtr<ID3D11RenderTargetView> BloomRenderTargetView[BloomLevelMax];		//!< 段ごとの、描くためのView
		ComPtr<ID3D11ShaderResourceView> BloomShaderResourceView[BloomLevelMax];	//!< 段ごとの、読むためのView
		uint32_t BloomWidth[BloomLevelMax] = {};									//!< 段ごとの幅（画素）
		uint32_t BloomHeight[BloomLevelMax] = {};									//!< 段ごとの高さ（画素）
		int BloomLevelCount = 0;													//!< 作った段の数

		//!@}

		//  大きさ・形式・標本の数がこの通りでなければ作り直す。
		//! @param [in] width       幅（画素）
		//! @param [in] height      高さ（画素）
		//! @param [in] format      色の画像の形式
		//! @param [in] sampleCount 1画素の標本の数。1より小さければ1にする
		//! @retval true  用意できた
		//! @retval false 作れなかった（空のまま）
		bool Ensure(uint32_t width, uint32_t height, DXGI_FORMAT format, uint32_t sampleCount);
		//  トーンマップした後の画像を、今の大きさで用意する（Ensureの後に呼ぶ）。
		//! @retval true  用意できた
		//! @retval false 作れなかった
		bool EnsurePostImage();
		//  深度の下描きの先と遮蔽の画像を、今の大きさで用意する（Ensureの後に呼ぶ）。
		//! @retval true  用意できた
		//! @retval false 作れなかった
		bool EnsureOcclusionImages();
		//  深度の下描きの先と遮蔽の画像を手放す。
		void ReleaseOcclusionImages() noexcept;
		//  ブルームの段を、今の大きさで用意する（Ensureの後に呼ぶ）。
		//! @retval true  用意できた
		//! @retval false 作れなかった
		bool EnsureBloomImages();
		//  ブルームの段を手放す。
		void ReleaseBloomImages() noexcept;
		//  全部の画像を手放し、大きさ・形式・標本の数を0に戻す。
		void Release() noexcept;
	};

	//! オフスクリーンの描画先（色とその深度）。エディタのシーン窓が、3Dを画像として表示するために使う。
	//! @detail 色はシェーダーから読める（ImGui::Imageへ渡せる）。Rendererより先に破棄するか、Releaseで手放す。
	//! 3Dは、同じ大きさのHDRの画像へ描いてから、Renderer::ResolveScene で色の画像へ写す。
    class RenderTarget : Engine::NonCopyable {
    public:
        RenderTarget() = default;
        ~RenderTarget() = default;

		//  大きさを変える。同じ大きさなら何もしない。
		//! @param [in] width  幅（画素）。0なら1にする
		//! @param [in] height 高さ（画素）。0なら1にする
		//! @retval true  変えた（同じ大きさで、もう作ってあった時も）
		//! @retval false 作れなかった（描画先は空のまま）
        bool Resize(uint32_t width, uint32_t height);
		//  色・深度・HDRの画像を手放す。
        void Release() noexcept;

		//! 描画先を作ってあるかを返す。
		//! @retval true  作ってある
		//! @retval false 空
        bool IsValid() const noexcept { return m_RenderTargetView != nullptr; }
		//! 幅を返す。
		//! @return 幅（画素）
        uint32_t GetWidth() const noexcept { return m_Width; }
		//! 高さを返す。
		//! @return 高さ（画素）
        uint32_t GetHeight() const noexcept { return m_Height; }
		//! 色をシェーダーから読むためのViewを返す。
		//! @return 色を読むためのView（ImGuiのテクスチャIDとして使う）
        ID3D11ShaderResourceView* GetShaderResourceView() const noexcept { return m_ShaderResourceView.Get(); }

    private:
        friend class Renderer;

        ComPtr<ID3D11Texture2D> m_Texture;						//!< 色の画像
        ComPtr<ID3D11RenderTargetView> m_RenderTargetView;		//!< 色の画像へ描くためのView
        ComPtr<ID3D11ShaderResourceView> m_ShaderResourceView;	//!< 色の画像を読むためのView
        ComPtr<ID3D11DepthStencilView> m_DepthStencilView;		//!< 写した後（ImGui）に使う深度
        HdrColorTarget m_HdrColor;								//!< 3Dを描く、同じ大きさのHDRの画像
        uint32_t m_Width = 0;									//!< 幅（画素）
        uint32_t m_Height = 0;									//!< 高さ（画素）
    };

    //! Direct3D 11の描画の基盤。全部staticで持つ。
    //! @detail デバイス・デバイスコンテキスト・スワップチェーンを作って持ち、1フレームの描き始め（Begin）と画面への表示（End）を受け持つ。
    //! 行列・材質・平行光源・場所ごとの明かりなどの定数バッファへ値を送る窓口でもある。
    class Renderer : Engine::NonCopyable
    {
    private:
        static D3D_FEATURE_LEVEL m_FeatureLevel;	//!< 作れたデバイスの機能レベル

        static ComPtr<ID3D11Device> m_Device;					//!< デバイス
        static ComPtr<ID3D11DeviceContext> m_DeviceContext;		//!< デバイスコンテキスト
        static ComPtr<IDXGISwapChain> m_SwapChain;				//!< スワップチェーン
        static ComPtr<ID3D11RenderTargetView> m_RenderTargetView;	//!< BackBufferへ描くためのView
        static ComPtr<ID3D11DepthStencilView> m_DepthStencilView;	//!< BackBufferと同じ大きさの深度

        // HLSLの行列・材質・平行光源の定数バッファ（番号は ShaderSlots.hlsli の表）へ対応する、CPUからGPUへ毎描画更新する定数バッファ。
        //! 物ごとの値（ワールド行列と、届く明かりの一覧。CommitObjectConstants が送る）の定数バッファ。
        static ComPtr<ID3D11Buffer> m_ObjectBuffer;
        static ComPtr<ID3D11Buffer> m_MaterialBuffer;	//!< 材質の定数バッファ
        static ComPtr<ID3D11Buffer> m_LightBuffer;		//!< 平行光源の定数バッファ
        static ComPtr<ID3D11Buffer> m_BoneBuffer;	//!< スキニング用のボーン行列の定数バッファ。頂点シェーダーだけが読む。
        static ComPtr<ID3D11RasterizerState> m_RasterizerState;	//!< ふつうに描く時のラスタライザの状態（裏面を省く）
        static uint32_t m_AppliedGraphicsVersion;	//!< 最後に反映した描画設定の版
        //! モデルの画像と粒子の画像を読むサンプラー（s0）。
        //! @detail 異方性の倍率は描画設定で決まり、変わったら作り直す。
        static ComPtr<ID3D11SamplerState> m_TextureSampler;
        static uint32_t m_TextureSamplerAnisotropy;	//!< 今のサンプラーの異方性の倍率
        static float m_TextureSamplerMinLod;		//!< 今のサンプラーが読む、一番細かい縮小画像の段
        //  画像のサンプラー（s0）を作り直して付ける。
        //! @param [in] anisotropy 異方性の倍率。1なら異方性を使わない
        //! @param [in] minLod     読む、一番細かい縮小画像の段
        //! @return 作れたらS_OK。作れなかった時は失敗の値（前のサンプラーのまま）
        static HRESULT CreateTextureSampler(uint32_t anisotropy, float minLod);
        static ComPtr<ID3D11Buffer> m_LocalLightBuffer;	//!< 場所ごとの明かり（数と、明かりの並び）の定数バッファ。ピクセルシェーダーだけが読む。
        static bool m_IsDebugLayerRequested;	//!< Direct3Dのデバッグ層を付けるか
        static uint32_t m_DebugLayerMessageCount;	//!< デバッグ層から届いた知らせの数（種類ごとに1回）
        //  デバッグ層の知らせを受け取ってログへ出す。
        static void ReportDebugLayerMessages();
        static std::array<LocalLightData, 32> m_LocalLights;	//!< 今のフレームに送った明かり（物ごとに選ぶ時に読む）
        static uint32_t m_LocalLightCount;		//!< 今のフレームに送った明かりの数
        static uint32_t m_StaticSceneVersion;	//!< 動かない物の配置が変わった回数

        static ComPtr<ID3D11DepthStencilState> m_DepthStateEnable;		//!< 深度を比べて書く状態（DepthMode::ReadWrite）
        static ComPtr<ID3D11DepthStencilState> m_DepthStateReadOnly;	//!< 深度を比べるが書かない状態（DepthMode::ReadOnly）
        static ComPtr<ID3D11DepthStencilState> m_DepthStateDisable;		//!< 深度を使わない状態（DepthMode::Disabled）

        static ComPtr<ID3D11BlendState> m_BlendState[MAX_BLENDSTATE];	//!< 色の混ぜ方の状態（EBlendStateの順）

        static LIGHT m_Light;	//!< 最後に送った平行光源
    public:
        // Init／DisposeはGPU基盤全体、Begin／Endは1フレームの開始と画面表示を担当する。
        //  デバイス・スワップチェーン・描画の状態・定数バッファを作る。
        //! @retval true  作れた
        //! @retval false 作れなかった（理由はログへ出す）。その時は描画しないこと
        static bool Init();
        //  Rendererが持つGPUの物を全部手放す。
        static void Dispose();
        //  1フレームの描画を始める（3Dを描くHDRの画像を、背景色と深度で消す）。
        static void Begin();
        //  描いた画面を表示する。
        static void End();

		//  BackBufferの大きさを変える（ウィンドウのサイズ変更）。
		//! @param [in] width  幅（画素）。0（最小化）の時は何もしない
		//! @param [in] height 高さ（画素）。0（最小化）の時は何もしない
		//! @retval true  変えた（同じ大きさの時も）
		//! @retval false 0×0か、作り直せなかった
        static bool ResizeBackBuffer(uint32_t width, uint32_t height);
        //! BackBufferへ描けるかを返す。
        //! @retval true  描ける
        //! @retval false 作り直しに失敗している間。描画を飛ばして作り直しを再試行する
        static bool IsBackBufferReady() noexcept { return m_RenderTargetView && m_DepthStencilView; }
        //  フルスクリーン（画面の独占）を始める・やめる。
        //! @param [in] fullscreen trueで画面を独占する、falseで窓へ戻す
        //! @retval true  その状態になった（もともとその状態だった時も）
        //! @retval false 切り替えられなかった（窓のまま描き続ける）
        static bool SetExclusiveFullscreen(bool fullscreen);
        //  画面を独占しているかを、スワップチェーンに聞く。
        //! @retval true  独占している
        //! @retval false 独占していない
        static bool IsExclusiveFullscreen();
        //! BackBufferの幅を返す。
        //! @return 幅（画素）
        static uint32_t GetBackBufferWidth() noexcept { return m_BackBufferWidth; }
        //! BackBufferの高さを返す。
        //! @return 高さ（画素）
        static uint32_t GetBackBufferHeight() noexcept { return m_BackBufferHeight; }
		//  描画先をRenderTargetへ切り替えて、シーンの背景色と深度で消す。
		//! @param [in,out] target 描画先。3DはこのRenderTargetのHDRの画像へ描かれる。描き終えたらResolveSceneを呼ぶ
		//! @retval true  切り替えた
		//! @retval false 描画先が空
        static bool BeginRenderTarget(RenderTarget& target);
        //! 今3Dを描いているHDRの画像を返す（BeginSceneColor から ResolveScene まで）。
        //! @return HDRの画像。カメラの視点で描いている間だけ値がある（影の地図・反射のプローブを撮っている間はnullptr）
        static HdrColorTarget* GetSceneTarget() noexcept { return m_ResolveTarget; }
        //  途中で別の画像へ描いた後（深度の下描き・遮蔽の計算）、描画先をHDRの画像とその深度へ戻す。
        static void BindSceneTarget();
        //  画面全体を覆う三角形を1枚描く準備をする（ブレンドなし・深度を使わない・頂点バッファなし）。
        static void PrepareFullscreenPass();
		//  3Dを描き終えた後に呼び、HDRの画像を、表示する描画先へ写す。
        static void ResolveScene();
		//  3Dを描く画像の、1画素の標本の数を返す。
		//! @return 標本の数（描画設定がMSAAの時だけ2以上）。描画設定の数をこのPCが使えない時は、使える数まで下げた値
        static uint32_t GetSceneSampleCount();
		//  sRGBの値（画面で見た通りに決めた色）を、光の計算に使うリニアの値へ直す。
		//! @param [in] value sRGBの値（0〜1の1成分）
		//! @return リニアの値
        static float SrgbToLinear(float value) noexcept;
		//! 露出（HDRの明るさに掛ける倍率）を設定する。カメラが毎フレーム決める。
		//! @param [in] exposure 露出
        static void SetExposure(float exposure) noexcept { m_Exposure = exposure; }
		//! 露出（HDRの明るさに掛ける倍率）を返す。
		//! @return 露出
        static float GetExposure() noexcept { return m_Exposure; }
		//  描画先をBackBufferへ戻して、指定の色で消す（エディタの背景）。
		//! @param [in] clearColor 消す色（RGBA）
        static void BeginBackBuffer(const float clearColor[4]);
		//! 3Dシーンの背景色（sRGBの値）。
        static constexpr float SceneClearColor[4] = { 0.02f, 0.025f, 0.04f, 1.0f };
        //  深度の判定と、深度バッファへの書き込み方を切り替える。
        //! @param [in] mode 深度の使い方
        static void SetDepthMode(DepthMode mode);
        //  深度を使うか使わないかを切り替える。
        //! @param [in] Enable trueならDepthMode::ReadWrite、falseならDepthMode::Disabled
        static void SetDepthEnable(bool Enable);
        // 各Set関数は対応するHLSL定数バッファへ値を転送する。
        //  ワールド行列を、物ごとの箱へ書いて覚える（送るのはCommitObjectConstants）。
        //! @param [in] WorldMatrix ワールド行列
        static void SetWorldMatrix(Matrix4x4* WorldMatrix);
        //  物ごとの値を、変わっていれば送る。物を描く前に呼ぶ。
        static void CommitObjectConstants();
        //  ビュー行列を、視点の箱へ書いてすぐ送る。
        //! @param [in] ViewMatrix ビュー行列。カメラの上書き中は使わない
        static void SetViewMatrix(Matrix4x4* ViewMatrix);
        //  射影行列を、視点の箱へ書いてすぐ送る。
        //! @param [in] ProjectionMatrix 射影行列。カメラの上書き中は使わない
        static void SetProjectionMatrix(Matrix4x4* ProjectionMatrix);
        //  環境光の遮蔽の使い方を、視点の箱へ書いて送る。
        //! @param [in] mode 0：使わない、1：使う、2：遮蔽の値だけを描く
        static void SetScreenOcclusionMode(float mode);
        //  材質を、材質の定数バッファへ送る。
        //! @param [in] Material 材質
        static void SetMaterial(const Resource::MaterialData& Material);
        //  平行光源を、平行光源の定数バッファへ送り、覚えておく。
        //! @param [in] Light 平行光源
        static void SetLight(LIGHT Light);
        //! SetBoneMatricesで送れる行列の数の上限。
        static constexpr uint32_t MaxBoneMatrices = 128;
        //  スキニング用シェーダー（ModelSkinned）のBoneBufferへ、骨ごとのスキン行列を送る。
        //! @param [in] matrices 骨ごとのスキン行列の先頭。nullptrなら何もしない
        //! @param [in] count    行列の数。MaxBoneMatricesを超えた分は送らない
        static void SetBoneMatrices(const Matrix4x4* matrices, uint32_t count);
        //! デバイスを返す。
        //! @return デバイス。Initの前・Disposeの後はnullptr
        static ID3D11Device* GetDevice(void) { return m_Device.Get(); }
        //! デバイスコンテキストを返す。
        //! @return デバイスコンテキスト。Initの前・Disposeの後はnullptr
        static ID3D11DeviceContext* GetDeviceContext(void) { return m_DeviceContext.Get(); }
        //  色の混ぜ方を切り替える。
        //! @param [in] nBlendState EBlendStateの値。範囲の外なら何もしない
        static void SetBlendState(int nBlendState);
        //! スワップチェーンを返す。
        //! @return スワップチェーン。Initの前・Disposeの後はnullptr
        static IDXGISwapChain* GetSwapChain() { return m_SwapChain.Get(); }
        //! BackBufferの深度を、一番奥の値で消す。
        static void ClearDepthBuffer() {
            m_DeviceContext->ClearDepthStencilView(m_DepthStencilView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
        }

        //  最後に送った平行光源を返す。
        //! @return 平行光源
        static LIGHT GetLight();

        //--------------------------------------------------------------
        //! @name 同じ設定の繰り返しを省く
        //! @detail 描画1回ごとに、シェーダーと画像を必ず設定し直していたのをやめ、直前と同じなら飛ばす。
        //! シェーダーは ShaderResource::Bind、材質の画像（t0・t3〜t5）は TextureResource::Bind / Unbind が、ここへ尋ねてから設定する。
        //! それ以外の所でシェーダーや画像を直接変えた後は、InvalidateStateCacheで覚えを捨てる。
        //--------------------------------------------------------------
        //!@{

        //  覚えている、最後に設定したシェーダーと画像を捨てる。
        static void InvalidateStateCache() noexcept;
        //! そのシェーダーを、同じ使い方で設定済みかを返す。
        //! @param [in] shader    調べるシェーダー
        //! @param [in] depthOnly 深度だけを描く使い方か
        //! @retval true  設定済み（設定し直さなくてよい）
        //! @retval false 設定が要る
        static bool IsShaderBound(const void* shader, bool depthOnly) noexcept {
            return m_BoundShader == shader && m_IsBoundShaderDepthOnly == depthOnly;
        }
        //! 設定したシェーダーを覚える。
        //! @param [in] shader    設定したシェーダー
        //! @param [in] depthOnly 深度だけを描く使い方か
        static void SetBoundShader(const void* shader, bool depthOnly) noexcept {
            m_BoundShader = shader;
            m_IsBoundShaderDepthOnly = depthOnly;
        }
        //! 覚える画像のスロットの数（t0〜t5）。
        //! @detail t1・t2は影の地図で、TextureResourceを通さないので使われない。それより上のスロットは毎回設定する。
        static constexpr uint32_t CachedTextureSlots = 6;
        //! そのスロットに、その画像を設定済みかを返す。
        //! @param [in] slot 画像のスロット
        //! @param [in] view 調べる画像
        //! @retval true  設定済み（設定し直さなくてよい）
        //! @retval false 設定が要る（覚えないスロットも）
        static bool IsTextureBound(uint32_t slot, const void* view) noexcept {
            return slot < CachedTextureSlots && m_HasBoundTexture[slot] && m_BoundTexture[slot] == view;
        }
        //! そのスロットに設定した画像を覚える。
        //! @param [in] slot 画像のスロット。CachedTextureSlots以上なら覚えない
        //! @param [in] view 設定した画像
        static void SetBoundTexture(uint32_t slot, const void* view) noexcept {
            if (slot < CachedTextureSlots) {
                m_BoundTexture[slot] = view;
                m_HasBoundTexture[slot] = true;
            }
        }

        //!@}

        // --- 見えない物を描かない ---
        //! 物を包む球が、今のカメラから見えるかの答え。
        //! @detail Visible：見える。OutOfView：映る範囲の外。
        //! TooSmall：映るが、画面上で描画設定の画素数より小さい（影の地図へ描いている時は調べない）。
        enum class Visibility { Visible, OutOfView, TooSmall };
        //  物を包む球が、今のカメラ（影の地図へ描いている時は、その光）から見えるかを調べる。
        //! @param [in] center 球の中心（ワールド）
        //! @param [in] radius 球の半径
        //! @return 見えるか・映る範囲の外か・小さすぎるか
        static Visibility TestSphereVisibility(const Vector3& center, float radius);
        //  球が、映る範囲の中かを調べる（大きさは見ない）。
        //! @param [in] center 球の中心（ワールド）
        //! @param [in] radius 球の半径
        //! @retval true  映る範囲の中（一部でも）
        //! @retval false 映る範囲の外
        static bool IsSphereInView(const Vector3& center, float radius);

        //! 画面へ出す時に、垂直同期を待つかを設定する。
        //! @detail 切ると、1フレームに掛かる本当の時間（CPUとGPUの遅い方）を測れる（`--perf --uncapped`）。
        //! @param [in] enabled trueで垂直同期を待つ
        static void SetVSyncEnabled(bool enabled) noexcept { m_IsVSyncEnabled = enabled; }
        //! 画面へ出す時に、垂直同期を待つかを返す。
        //! @retval true  待つ
        //! @retval false 待たない
        static bool IsVSyncEnabled() noexcept { return m_IsVSyncEnabled; }
        //  画面の絵が次に替わる時まで待つ（ウィンドウを画面へ合成する仕組み＝DWMの、次の合成まで）。
        //! @retval true  待った
        //! @retval false 待てなかった
        static bool WaitForDisplayRefresh() noexcept;
        //! 垂直同期を待つ設定の時に、Present の中で待つかを設定する（既定はtrue）。
        //! @detail 呼ぶ側が WaitForDisplayRefresh で絵の替わる時まで待つ時に、falseにする
        //! （二重に待たない。ウィンドウ表示では、DWMが合成するので絵は裂けない）。
        //! @param [in] wait falseなら、Present はすぐ戻る
        static void SetWaitInPresent(bool wait) noexcept { m_WaitsInPresent = wait; }
        //  描くのに使っているGPUの名前を返す。
        //! @return GPUの名前（UTF-8）。分からなければ空
        static std::string GetAdapterName();
        //  ウィンドウが乗っている画面のリフレッシュレートを返す。
        //! @return リフレッシュレート（Hz。143.98のような端数まで返す）。分からなければ60
        static double GetDisplayRefreshRate();

        // --- 場所ごとの明かり（点光源・スポットライト） ---
        //! SetLocalLightsで送れる明かりの数の上限。
        static constexpr uint32_t MaxLocalLights = 32;
        //  1フレームに描く明かりを、まとめてシェーダーへ送る。
        //! @param [in] lights 明かりの並びの先頭。nullptrなら明かり無しにする
        //! @param [in] count  明かりの数。0なら明かり無し。MaxLocalLightsを超えた分は送らない
        static void SetLocalLights(const LocalLightData* lights, uint32_t count);

        // --- Direct3Dのデバッグ層（起動引数 --gpudebug） ---
        //! Direct3Dのデバッグ層を付けるかを設定する（起動引数 `--gpudebug`）。Initより前に呼ぶ。
        //! @detail 有効にすると、Direct3Dが使い方の間違い（描画先と読む側へ同じ画像を付けた、など）を調べて知らせる。
        //! 知らせは毎フレーム受け取ってログへ出す（同じ内容は1回だけ）。重くなるので、調べる時だけ付ける。
        //! デバッグ層が入っていないPCでは、付けずに起動する。
        //! @param [in] enabled trueでデバッグ層を付ける
        static void SetDebugLayerEnabled(bool enabled) noexcept { m_IsDebugLayerRequested = enabled; }
        //! 描くGPUに、高性能な方を選ぶかを設定する（既定はtrue）。Initより前に呼ぶ。
        //! @detail 起動引数 `--igpu` で切る。前の内蔵GPUと比べる時に使う。
        //! @param [in] preferred trueなら高性能な方（ノートPCの外付けのNVIDIA・AMD）。
        //! falseなら、消費電力の低い方（ノートPCでは内蔵GPU）
        static void SetHighPerformanceGpuPreferred(bool preferred) noexcept { m_IsHighPerformanceGpuPreferred = preferred; }
        //! デバッグ層から届いた知らせの数を返す。
        //! @return 知らせの数（種類ごとに1回と数える）
        static uint32_t GetDebugLayerMessageCount() noexcept { return m_DebugLayerMessageCount; }

        //--------------------------------------------------------------
        //! @name 物ごとの明かりの一覧
        //! @detail 今まで：どの画素も、送った全部の明かり（最大32個）を1つずつ調べていた。
        //! 変更後：描く物ごとに、その物を包む球へ光が届く明かりの番号だけを選んで渡し、画素はその分だけ調べる。
        //! 選び方は「届くかもしれない物は必ず入れる」ので、絵は変わらない。入り切らない時（9個以上）は、全部を調べさせる。
        //--------------------------------------------------------------
        //!@{

        //! 1つの物に渡せる明かりの番号の数の上限。
        static constexpr uint32_t MaxObjectLights = 8;
        //  球へ光が届く明かりの番号を選び、物ごとの値へ書く（送るのはCommitObjectConstants）。
        //! @param [in] center 物を包む球の中心（ワールド）
        //! @param [in] radius 物を包む球の半径
        //! @param [in] fill   その物だけを照らす補助光。nullptrなら補助光なし
        static void SetObjectLights(const Vector3& center, float radius, const ObjectFillLight* fill = nullptr);
        //  明かりの光が、球（中心と半径）へ届くかもしれないかを調べる。
        //! @param [in] light  明かり
        //! @param [in] center 球の中心（ワールド）
        //! @param [in] radius 球の半径
        //! @retval true  届くかもしれない（迷ったら届く、と答える）
        //! @retval false 届かない
        static bool DoesLightReachSphere(const LocalLightData& light, const Vector3& center, float radius) noexcept;
        //  全部の明かりを調べさせるよう、物ごとの値へ書く（物の大きさが分からない時など）。
        //! @param [in] fill その物だけを照らす補助光。nullptrなら補助光なし
        static void SetAllObjectLights(const ObjectFillLight* fill = nullptr);

        //!@}

        //! 動かない物の配置が変わった回数を返す。
        //! @detail 変わったら、明かりが焼いておいた影を描き直す。
        //! @return 変わった回数
        static uint32_t GetStaticSceneVersion() noexcept { return m_StaticSceneVersion; }
        //! 明かりが焼いておいた影を描き直させる（動かない物の配置が変わった回数を増やす）。
        static void InvalidateLocalShadows() noexcept { ++m_StaticSceneVersion; }

        //  描画設定（GraphicsSettings）が変わっていれば、影の地図（ShadowMapRenderer）と画像のサンプラーを作り直す。
        static void ApplyGraphicsSettings();
        // --- 光から見た視点で描く（影の地図。ShadowMapRendererが使う） ---
        //  カメラの行列を光の行列へ差し替え、影の地図へ描き始める。
        //! @param [in] view       光から見たビュー行列
        //! @param [in] projection 光から見た射影行列
        static void BeginLightView(const Matrix4x4& view, const Matrix4x4& projection);
        //  カメラの行列を、BeginLightViewの前の物へ戻す。
        //! @retval true  戻した
        //! @retval false 光から見た視点で描いていなかった（何もしない）
        static bool EndLightView();
        //  描画先の左上から、width × height を覆うビューポートにする。
        //! @param [in] width  幅（画素）
        //! @param [in] height 高さ（画素）。「小さすぎる物を省く」が読む高さも替わる
        static void SetViewportSize(uint32_t width, uint32_t height);
        //  ラスタライザと深度の状態を、ふつうに描く時の物（裏面を省く・深度を比べて書く）へ戻す。
        static void ResetRasterizerAndDepthState();
        //! シャドウマップへ描いている途中か（BeginLightView〜EndLightView）を返す。
        //! @detail 影を落とさせたくない物は、Drawでこれを見て描かない。
        //! @retval true  シャドウマップへ描いている途中
        //! @retval false そうでない
        static bool IsShadowPass() noexcept { return m_IsShadowPass; }
        //! カメラから見た深度だけを先に描いている途中かを返す（深度の下描き）。
        //! @detail 画面の奥行きから環境光の遮蔽を求めるのに使う。
        //! 影の地図と同じく色は要らないが、映る範囲と「小さすぎる物を省く」の判断は、本番の描画と同じにする（同じ物を描くため）。
        //! @retval true  深度の下描きの途中
        //! @retval false そうでない
        static bool IsDepthPrepass() noexcept { return m_IsDepthPrepass; }
        //! 深度の下描きの途中かを設定する。
        //! @param [in] drawing trueで深度の下描きの途中にする
        static void SetDepthPrepass(bool drawing) noexcept { m_IsDepthPrepass = drawing; }
        //! 深度だけを描いている途中か（影の地図か、深度の下描き）を返す。
        //! @detail その間は、画像・材質・明かりを設定せず、ピクセルシェーダーも付けない。
        //! @retval true  深度だけを描いている途中
        //! @retval false そうでない
        static bool IsDepthOnlyPass() noexcept { return m_IsShadowPass || m_IsDepthPrepass; }
        //! 反射のプローブ（ReflectionProbeRenderer）を撮っている途中かを返す。
        //! @detail 映り込みに入れたくない物（当たり判定の線など）は、これを見て描かない。
        //! @retval true  撮っている途中
        //! @retval false そうでない
        static bool IsProbeCapture() noexcept { return m_IsProbeCapture; }
        //! 反射のプローブを撮っている途中かを設定する。
        //! @param [in] capturing trueで撮っている途中にする
        static void SetProbeCapture(bool capturing) noexcept { m_IsProbeCapture = capturing; }
        //! 現在のビュー行列を返す（半透明粒子の描画順を決めるのに使う）。
        //! @return 現在のビュー行列
        static const Matrix4x4& GetCurrentViewMatrix() noexcept { return m_CurrentViewMatrix; }
        //! 現在の射影行列を返す。
        //! @return 現在の射影行列
        static const Matrix4x4& GetCurrentProjectionMatrix() noexcept { return m_CurrentProjectionMatrix; }

        //  カメラの行列を上書きし、その行列をすぐシェーダーへ送る（エディタの自由カメラ用）。
        //! @param [in] view       上書きするビュー行列
        //! @param [in] projection 上書きする射影行列
        static void SetCameraOverride(const Matrix4x4& view, const Matrix4x4& projection);
        //! カメラの行列の上書きをやめる。
        //! @detail 行列は送り直さない。次のSetViewMatrix・SetProjectionMatrixから、渡された行列を使う。
        static void ClearCameraOverride() noexcept { m_HasCameraOverride = false; }

    private:
        //  BackBufferの描画先と、同じ大きさの深度Bufferを作る。
        //! @param [in] width  幅（画素）
        //! @param [in] height 高さ（画素）
        //! @retval true  作れた
        //! @retval false 作れなかった
        static bool CreateBackBufferViews(uint32_t width, uint32_t height);
        //  BackBufferとその深度を、描画先とビューポートへ設定する。
        static void BindBackBuffer();
		//  HDRの描画先へ切り替えて消し、ResolveSceneで写す先を覚える。
		//! @param [in,out] hdr         3Dを描くHDRの画像。大きさ・形式・標本の数が違えば作り直す
		//! @param [in]     destination 写す先
		//! @param [in]     depth       写す先の深度
		//! @param [in]     width       幅（画素）
		//! @param [in]     height      高さ（画素）
        static void BeginSceneColor(HdrColorTarget& hdr, ID3D11RenderTargetView* destination, ID3D11DepthStencilView* depth,
            uint32_t width, uint32_t height);
		//  視点の箱（ビュー・射影の行列、カメラの位置、環境光の遮蔽の使い方）を、シェーダーへ送る。
        static void UploadCameraConstants();
		//  3Dを描くHDRの画像の形式を返す。
		//! @return 画像の形式（描画設定で決まる）
        static DXGI_FORMAT GetSceneColorFormat() noexcept;

		// トーンマップ・FXAA・画面全体の効果のシェーダーは PostProcessRenderer が持つ。
        static HdrColorTarget m_SceneColor;	//!< BackBufferの大きさのHDRの画像
        static ComPtr<ID3D11Buffer> m_CameraBuffer;	//!< 視点の箱（モデル・粒子のシェーダーが読む）
        static float m_Exposure;	//!< 露出（HDRの明るさに掛ける倍率）。PostProcessRenderer が読む
		// 今のフレームでResolveSceneが読む画像と、写す先。
        static ID3D11ShaderResourceView* m_ResolveSource;	//!< 今のフレームでResolveSceneが読む画像
        static ID3D11RenderTargetView* m_ResolveDestination;	//!< 今のフレームでResolveSceneが写す先
        static ID3D11DepthStencilView* m_ResolveDepth;	//!< 写す先の深度
        static bool m_IsResolveSourceMultisampled;	//!< 読む画像が、1画素に複数の標本を持つか
        static HdrColorTarget* m_ResolveTarget;	//!< 読む画像の持ち主（FXAAの時、トーンマップした後の画像を借りる）

        static bool m_IsHighPerformanceGpuPreferred;	//!< 描くGPUに、高性能な方を選ぶか
        static uint32_t m_BackBufferWidth;	//!< BackBufferの幅（画素）
        static uint32_t m_BackBufferHeight;	//!< BackBufferの高さ（画素）
        static Matrix4x4 m_CurrentViewMatrix;	//!< 今シェーダーへ送っているビュー行列
        static Matrix4x4 m_CurrentProjectionMatrix;	//!< 今シェーダーへ送っている射影行列
        static Matrix4x4 m_OverrideViewMatrix;	//!< カメラの上書きのビュー行列
        static Matrix4x4 m_OverrideProjectionMatrix;	//!< カメラの上書きの射影行列
        static bool m_HasCameraOverride;	//!< カメラの行列を上書きしているか

        static bool m_IsShadowPass;	//!< シャドウマップへ描いている途中か
        static bool m_IsDepthPrepass;	//!< 深度の下描きの途中か
        static bool m_IsProbeCapture;	//!< 反射のプローブを撮っている途中か
        static bool m_IsVSyncEnabled;	//!< 画面へ出す時に、垂直同期を待つか
        static bool m_WaitsInPresent;	//!< 垂直同期を待つ設定の時に、Present の中で待つか
        // 同じ設定の繰り返しを省くための覚え（最後に設定したシェーダー・t0の画像・材質）。
        static const void* m_BoundShader;	//!< 最後に設定したシェーダー
        static bool m_IsBoundShaderDepthOnly;	//!< 最後に設定したシェーダーが、深度だけを描く使い方か
        static const void* m_BoundTexture[CachedTextureSlots];	//!< スロットごとの、最後に設定した画像
        static bool m_HasBoundTexture[CachedTextureSlots];	//!< スロットごとの、画像を覚えているか
        static bool m_HasLastMaterial;	//!< 最後に送った材質を覚えているか
        //! 今のカメラから見える範囲を囲む6枚の面（法線は内向き、xyzが法線・wが距離）。
        //! @detail 行列が変わったら作り直す。
        static Vector4 m_FrustumPlanes[6];
        static bool m_IsFrustumDirty;	//!< 見える範囲の面を作り直す必要があるか
        //  今のビュー・射影の行列から、見える範囲を囲む6枚の面を作り直す。
        static void UpdateFrustumPlanes();
        static Matrix4x4 m_SavedViewMatrix;	//!< 光から見た視点で描く前のカメラのビュー行列（EndLightViewで戻す）
        static Matrix4x4 m_SavedProjectionMatrix;	//!< 光から見た視点で描く前のカメラの射影行列（EndLightViewで戻す）
    };
} // namespace Engine
