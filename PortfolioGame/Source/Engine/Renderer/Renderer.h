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

    /**
     * @struct WEIGHT
     * @brief ボーンの影響情報を保持する構造体
     * @date 20231225 追加
     */
    struct WEIGHT {
        std::string bonename;   ///< ボーン名
        std::string meshname;   ///< メッシュ名
        float weight;           ///< ウェイト値
        int vertexindex;        ///< 頂点インデックス
    };

    /**
     * @struct BONE
     * @brief ボーン構造体（DX対応版）
     * @date 20231231 修正（DX化）
     */
    struct BONE
    {
        std::string bonename;          ///< ボーン名
        std::string meshname;          ///< メッシュ名
        std::string armaturename;      ///< アーマチュア名
        Matrix4x4 Matrix{};            ///< 親子関係を考慮した行列
        Matrix4x4 AnimationMatrix{};   ///< 自分の変形のみを考慮した行列
        Matrix4x4 OffsetMatrix{};      ///< ボーンオフセット行列
        int idx = 0;                     ///< 配列中のインデックス
        std::vector<WEIGHT> weights;   ///< このボーンが影響を与える頂点とウェイト値のリスト
    };

    /**
     * @struct VERTEX_3D
     * @brief ３次元頂点データを格納する構造体
     */
    struct VERTEX_3D
    {
        Vector3 Position;            ///< 頂点の座標
        Vector3 Normal;              ///< 法線ベクトル
        Color Diffuse;               ///< 拡散反射色
        Vector2 TexCoord;            ///< テクスチャ座標
        int BoneIndex[4];            ///< ボーンインデックス（最大4つ） 20231225
        float BoneWeight[4];         ///< 各ボーンのウェイト値 20231225
        std::string BoneName[4];     ///< 各ボーンの名前 20231226
        int bonecnt = 0;             ///< 影響を与えるボーン数 20231226
    };

    /**
     * @struct LIGHT
     * @brief 平行光源の情報を保持する構造体
     */
    struct LIGHT
    {
        BOOL Enable = FALSE;   ///< ライトの有効/無効フラグ
        BOOL Dummy[3] = {};    ///< パディング用（ダミー）
        Vector4 Direction;     ///< 光の方向
        Color Diffuse;         ///< 拡散光の色
        Color Ambient;         ///< 環境光の色（上から来る分。リニアの値）
        Color AmbientGround;   ///< 環境光の色（下から来る分。リニアの値）。面の向きと反射の向きで、上の色と混ぜる
    };

	// 場所ごとの明かり（点光源・スポットライト）1つぶん。HLSLのLocalLightBuffer(b7)の要素と同じ並び。
	struct LocalLightData
	{
		Vector4 PositionRange;		// xyz: 位置、w: 届く距離
		Vector4 Color;				// rgb: 色 × 明るさ
		Vector4 DirectionCosOuter;	// xyz: 照らす向き（スポット）、w: 縁の角度のcos
		Vector4 Params;				// x: ぼかしが始まる角度のcos、y: 1ならスポット・0なら点光源
		Matrix4x4 ShadowViewProjection;	// ワールドの位置を、この明かりから見た画面の位置へ直す行列（影を落とす明かりだけ）
		Vector4 ShadowParams = Vector4(-1.0f, 0.0f, 0.0f, 0.0f);	// x: 影の地図の番号（負なら影なし）、y・z: 影を描いた時の近い面・遠い面の距離
	};

    /**
     * @struct SUBSET
     * @brief メッシュのサブセット（マテリアル毎）情報を保持する構造体
     */
    struct SUBSET {
        std::string MtrlName;      ///< マテリアル名
        unsigned int IndexNum = 0; ///< インデックス数
        unsigned int VertexNum = 0;///< 頂点数
        unsigned int IndexBase = 0;///< 開始インデックス
        unsigned int VertexBase = 0;///< 頂点ベース
        unsigned int MaterialIdx = 0;///< マテリアルインデックス
    };

    /**
     * @enum EBlendState
     * @brief ブレンドステートの種類
     */
    enum EBlendState {
        BS_NONE = 0,      ///< 半透明合成無し
        BS_ALPHABLEND,    ///< 半透明合成
        BS_ADDITIVE,      ///< 加算合成
        BS_SUBTRACTION,   ///< 減算合成
        MAX_BLENDSTATE    ///< ブレンドステートの最大値
    };

	// 深度判定と深度バッファへの書き込み方法。
	// 不透明物はReadWrite、半透明物は後続描画を隠さないReadOnlyを使う。
	enum class DepthMode {
		ReadWrite, // 手前・奥を判定し、描いた深度も保存する。
		ReadOnly,  // 手前・奥は判定するが、深度は保存しない。
		Disabled,  // 深度を判定せず常に描画する。
	};

    /**
     * @struct CBBoneCombMatrix
     * @brief ボーンコンビネーション行列を保持する構造体
     * @date 20240713
     */
    constexpr int MAX_BONE = 400;
    struct CBBoneCombMatrix {
        DirectX::XMFLOAT4X4 BoneCombMtx[MAX_BONE];  ///< ボーンコンビネーション行列の配列
    };

    class Renderer;

	// 画面全体へ掛ける効果（体力が減った時の、画面の端の血と赤みなど）。値はどれも0で「何もしない」。
	// Renderer::ResolveScene が、トーンマップと同じシェーダーの中で、明るさを画面に収めた後・sRGBへ直す前に掛ける。
	// 別のパスにしないのは、色あせに元の絵が要る（もう1枚の画像が要る）のと、MSAA・FXAA・エディタのシーン窓のどれでも同じ1か所で効かせるため。
	// 何を・いつ・どのくらい出すかは、ゲーム側が毎フレーム決めて渡す（Engineは体力を知らない）。
	struct ScreenEffect {
		float Damage = 0.0f;			// 0〜1。縁の赤みと血が、どこまで内側へ広がるか
		float Flash = 0.0f;				// 0〜1。瞬間的な赤い光（撃たれた瞬間）
		float Desaturation = 0.0f;		// 0〜1。Damageが1の時に、全体の色をどこまで抜くか
		float Pulse = 0.0f;				// 0〜1。縁の赤みを、この瞬間だけ濃くする度合い（鼓動）
		float Fade = 0.0f;				// 0〜1。全体を暗い赤へ沈める度合い（倒れた時）
		float EdgeWidth = 0.6f;			// 縁の赤みの、ぼかす幅（画面の中央から縁までを1として）
		float EdgeStrength = 1.0f;		// 0〜1。縁の赤みの濃さ
		float EdgeReach = 0.4f;			// 0〜1。Damageが1の時に、縁の赤みが中央へどこまで寄るか（0なら縁だけ、1なら中央の近くまで）
		float Tint = 0.0f;				// 0〜1。Damageが1の時に、画面全体をどこまで赤へ寄せるか
		float OverlayWeight = 1.0f;		// 0〜1。重ねる画像（血しぶき）の濃さ
		float OverlaySpread = 1.0f;		// 0〜1。Damageが1の時に、重ねる画像のどこまで（透明度の薄い所まで）を出すか
		float DirectionStrength = 0.0f;	// 0〜1。Directionの側の縁を濃くする度合い（撃たれた向き）
		float DirectionX = 0.0f;		// 画面の上での向き（右が+X、下が+Y。長さ1）
		float DirectionY = 0.0f;
		bool IsActive() const noexcept { return Damage > 0.0f || Flash > 0.0f || Fade > 0.0f; }
	};

	// 3Dを描く途中の、明るさを頭打ちにしない色の画像（HDR）。光の計算はリニアの値でここへ書き、
	// 最後に Renderer::ResolveScene が、明るさを画面に収めて（トーンマップ）sRGBへ直し、表示する描画先へ写す。
	// MSAA（描画設定のアンチエイリアス）の時は、1画素に複数の標本を持つ画像にする。深度は、色と同じ標本の数が要るので、
	// 写す先（BackBufferやエディタの画像）の深度とは別に、この画像が自分の深度を持つ。
	struct HdrColorTarget {
		ComPtr<ID3D11Texture2D> Texture;
		ComPtr<ID3D11RenderTargetView> RenderTargetView;
		ComPtr<ID3D11ShaderResourceView> ShaderResourceView;
		ComPtr<ID3D11DepthStencilView> DepthStencilView;	// 色と同じ大きさ・同じ標本の数の深度
		uint32_t Width = 0;
		uint32_t Height = 0;
		DXGI_FORMAT Format = DXGI_FORMAT_UNKNOWN;
		uint32_t SampleCount = 0;	// 1画素の標本の数（MSAAでなければ1）
		// FXAAの時だけ使う、トーンマップした後の画像（R8G8B8A8・sRGBの値）。FXAAはここを読んで、縁をぼかしながら写す先へ書く。
		// 写す先（BackBuffer）はシェーダーから読めないので、間に1枚要る。FXAAを初めて使う時に作る。
		ComPtr<ID3D11Texture2D> PostTexture;
		ComPtr<ID3D11RenderTargetView> PostRenderTargetView;
		ComPtr<ID3D11ShaderResourceView> PostShaderResourceView;
		// 環境光の遮蔽（SSAO。AmbientOcclusionRenderer）の時だけ使う画像。初めて使う時に作る。
		// 深度の下描き：カメラから見た深度だけを、本番の描画より先に描く先（1画素1標本。上の深度はMSAAの時にシェーダーから読めないので、別に持つ）。
		// 遮蔽の画像：0が白（遮られていない）〜暗いほど遮られている。[0]が計算した物（ぼかした後もここへ戻す）、[1]がぼかしの途中。
		ComPtr<ID3D11Texture2D> PrepassDepthTexture;
		ComPtr<ID3D11DepthStencilView> PrepassDepthView;
		ComPtr<ID3D11ShaderResourceView> PrepassDepthResourceView;
		ComPtr<ID3D11Texture2D> OcclusionTexture[2];
		ComPtr<ID3D11RenderTargetView> OcclusionRenderTargetView[2];
		ComPtr<ID3D11ShaderResourceView> OcclusionShaderResourceView[2];

		// 大きさ・形式・標本の数がこの通りでなければ作り直す。作れなかった時はfalse（空のまま）。
		bool Ensure(uint32_t width, uint32_t height, DXGI_FORMAT format, uint32_t sampleCount);
		// トーンマップした後の画像を、今の大きさで用意する（Ensureの後に呼ぶ）。作れなかった時はfalse。
		bool EnsurePostImage();
		// 深度の下描きの先と遮蔽の画像を、今の大きさで用意する（Ensureの後に呼ぶ）。作れなかった時はfalse。
		bool EnsureOcclusionImages();
		void ReleaseOcclusionImages() noexcept;
		void Release() noexcept;
	};

	// オフスクリーンの描画先（色とその深度）。エディタのシーン窓が、3Dを画像として表示するために使う。
	// 色はシェーダーから読める（ImGui::Imageへ渡せる）。Rendererより先に破棄するか、Releaseで手放す。
	// 3Dは、同じ大きさのHDRの画像へ描いてから、Renderer::ResolveScene で色の画像へ写す。
    class RenderTarget : Engine::NonCopyable {
    public:
        RenderTarget() = default;
        ~RenderTarget() = default;

		// 大きさを変える。同じ大きさなら何もしない。作れなかった時はfalse（描画先は空のまま）。
        bool Resize(uint32_t width, uint32_t height);
        void Release() noexcept;

        bool IsValid() const noexcept { return m_RenderTargetView != nullptr; }
        uint32_t GetWidth() const noexcept { return m_Width; }
        uint32_t GetHeight() const noexcept { return m_Height; }
		// 色をシェーダーから読むためのView（ImGuiのテクスチャIDとして使う）。
        ID3D11ShaderResourceView* GetShaderResourceView() const noexcept { return m_ShaderResourceView.Get(); }

    private:
        friend class Renderer;

        ComPtr<ID3D11Texture2D> m_Texture;
        ComPtr<ID3D11RenderTargetView> m_RenderTargetView;
        ComPtr<ID3D11ShaderResourceView> m_ShaderResourceView;
        ComPtr<ID3D11DepthStencilView> m_DepthStencilView;
        HdrColorTarget m_HdrColor;
        uint32_t m_Width = 0;
        uint32_t m_Height = 0;
    };

    /**
     * @class Renderer
     * @brief DirectXレンダリング処理を管理するレンダラクラス
     *
     * このクラスは、Direct3Dデバイス、コンテキスト、スワップチェーンなどの管理と、
     * レンダリング処理の初期化、開始、終了などの機能を提供します。
     */
    class Renderer : Engine::NonCopyable
    {
    private:
        static D3D_FEATURE_LEVEL m_FeatureLevel;

        static ComPtr<ID3D11Device> m_Device;
        static ComPtr<ID3D11DeviceContext> m_DeviceContext;
        static ComPtr<IDXGISwapChain> m_SwapChain;
        static ComPtr<ID3D11RenderTargetView> m_RenderTargetView;
        static ComPtr<ID3D11DepthStencilView> m_DepthStencilView;

        // HLSLのb0～b4へ対応する、CPUからGPUへ毎描画更新する定数バッファ。
        static ComPtr<ID3D11Buffer> m_WorldBuffer;
        static ComPtr<ID3D11Buffer> m_ViewBuffer;
        static ComPtr<ID3D11Buffer> m_ProjectionBuffer;
        static ComPtr<ID3D11Buffer> m_MaterialBuffer;
        static ComPtr<ID3D11Buffer> m_LightBuffer;
        // スキニング用のボーン行列（b5）。頂点シェーダーだけが読む。
        static ComPtr<ID3D11Buffer> m_BoneBuffer;
        // 影（b6）。光から見た行列と、影の設定。ピクセルシェーダーだけが読む。
        static ComPtr<ID3D11Buffer> m_ShadowBuffer;
        // シャドウマップ（光から見た距離だけを書いた画像）。書く時は深度の描画先、読む時はテクスチャ（t1）として使う。
        static ComPtr<ID3D11Texture2D> m_ShadowTexture;
        static ComPtr<ID3D11DepthStencilView> m_ShadowDepthView;
        static ComPtr<ID3D11ShaderResourceView> m_ShadowResourceView;
        // 焼いた地図（動かない物だけ）と、その書く側・読む側のView。
        static ComPtr<ID3D11Texture2D> m_ShadowStaticTexture;
        static ComPtr<ID3D11DepthStencilView> m_ShadowStaticDepthView;
        static ComPtr<ID3D11ShaderResourceView> m_ShadowStaticResourceView;
        // 焼いた地図から、四角い範囲だけを使う地図へ戻すための道具（画面全体の三角形・深度をそのまま書く設定・範囲を切る設定）。
        static ComPtr<ID3D11VertexShader> m_ShadowRestoreVertexShader;
        static ComPtr<ID3D11PixelShader> m_ShadowRestorePixelShader;
        static ComPtr<ID3D11DepthStencilState> m_DepthStateAlwaysWrite;
        static ComPtr<ID3D11RasterizerState> m_RasterizerState;
        static ComPtr<ID3D11RasterizerState> m_RasterizerStateScissor;
        static uint32_t m_ShadowMapSize;
        static uint32_t m_LocalShadowMapSize;
        // 平行光源の影の、今のフレームの見え方と、焼いた時の様子。
        static Matrix4x4 m_ShadowView;
        static Matrix4x4 m_ShadowProjection;
        static float m_ShadowDepthRange;
        static float m_ShadowTexelsPerUnit;
        static bool m_IsShadowPrepared;
        static bool m_IsShadowBaked;
        static bool m_IsStaticShadowPass;
        static Matrix4x4 m_BakedShadowViewProjection;
        static uint32_t m_BakedShadowSceneVersion;
        // 前のフレームで動く物を描いた範囲（地図の画素）。次のフレームで、焼いた地図から戻す。
        static std::vector<D3D11_RECT> m_ShadowMovingRects;
        static uint32_t m_AppliedGraphicsVersion;
        static bool CreateShadowMaps(uint32_t size);
        static bool CreateLocalShadowMaps(uint32_t size);
        static bool CreateShadowRestoreResources();
        static void RestoreShadowRects(const std::vector<D3D11_RECT>& rects);
        // シャドウマップを「この距離より手前か」で読む、比較用のサンプラー（s1）。
        static ComPtr<ID3D11SamplerState> m_ShadowSampler;
        // モデルの画像と粒子の画像を読むサンプラー（s0）。異方性の倍率は描画設定で決まり、変わったら作り直す。
        static ComPtr<ID3D11SamplerState> m_TextureSampler;
        static uint32_t m_TextureSamplerAnisotropy;
        static HRESULT CreateTextureSampler(uint32_t anisotropy);
        // 場所ごとの明かり（b7）。数と、明かりの並び。ピクセルシェーダーだけが読む。
        static ComPtr<ID3D11Buffer> m_LocalLightBuffer;
        static bool m_IsDebugLayerRequested;
        static uint32_t m_DebugLayerMessageCount;
        // デバッグ層の知らせを受け取ってログへ出す（Endから毎フレーム呼ぶ）。
        static void ReportDebugLayerMessages();
        // 物ごとの明かりの一覧（b8）と、今のフレームに送った明かり（物ごとに選ぶ時に読む）。
        static ComPtr<ID3D11Buffer> m_ObjectLightBuffer;
        static std::array<LocalLightData, 32> m_LocalLights;
        static uint32_t m_LocalLightCount;
        // GPUの時間を測る問い合わせ。結果が出るまで数フレーム掛かるので、何組かを順に使い回す。
        struct GpuTimingQueries {
            ComPtr<ID3D11Query> Disjoint;				// 測っている間に時計が乱れなかったか（乱れたフレームは捨てる）
            ComPtr<ID3D11Query> Timestamps[4];			// 始まりと、3つの区切りの終わりの時刻
            ComPtr<ID3D11Query> Occlusion[2];			// 本番の描画の中の、深度の下描きと遮蔽の計算の始まりと終わりの時刻
            bool IsPending = false;						// 結果待ちか
        };
        static constexpr uint32_t GpuTimingQueryCount = 6;
        static std::array<GpuTimingQueries, 6> m_GpuTimingQueries;
        static uint32_t m_GpuTimingFrame;
        static int m_GpuTimingActive;					// 今のフレームで使っている組（測っていなければ-1）
        static int m_GpuOcclusionTimingState;			// このフレームの遮蔽の時刻：0 まだ、1 始まりを書いた、2 終わりも書いた
        static void ResolveGpuTiming();
        // 場所ごとの明かりの影：使う地図（配列テクスチャ）と、層ごとの書く側のView、全体を読む側のView。番号の貸し出しの有無。
        // 焼いた地図（動かない物だけ）と、その層ごとの書く側のView。描いている途中の番号と種類。
        static ComPtr<ID3D11Texture2D> m_LocalShadowTexture;
        static std::array<ComPtr<ID3D11DepthStencilView>, 32> m_LocalShadowDepthViews;
        static ComPtr<ID3D11Texture2D> m_LocalShadowStaticTexture;
        static std::array<ComPtr<ID3D11DepthStencilView>, 32> m_LocalShadowStaticDepthViews;
        // 焼いた地図を、層ごとに読む側のView（使う地図へ戻す時に読む）。
        static std::array<ComPtr<ID3D11ShaderResourceView>, 32> m_LocalShadowStaticSliceViews;
        static ComPtr<ID3D11PixelShader> m_ShadowRestoreArrayPixelShader;
        static int m_LocalShadowPassSlot;
        static bool m_IsLocalShadowPassStatic;
        // 焼いた地図の層を、使う地図の同じ層へ戻す。深度の画像を複製（Copy）すると重いので、
        // 焼いた地図を読んで深度をそのまま書く三角形を1枚描く（平行光源の影を戻すのと同じ道具）。
        // 使う地図の層を描画先にして、ビューポートを地図の大きさにしてから呼ぶ。
        static void DrawLocalShadowFromStatic(int slot);
        static ComPtr<ID3D11ShaderResourceView> m_LocalShadowResourceView;
        // 焼いた地図の全体を読む側のView（反射のプローブを撮る間だけ、t2へ付ける）。
        static ComPtr<ID3D11ShaderResourceView> m_LocalShadowStaticResourceView;
        // 平行光源の影の地図を、シェーダーへ付けているか（UploadShadowConstantsで決まる）。
        static bool m_IsShadowMapBound;
        static std::array<bool, 32> m_LocalShadowSlotUsed;
        static uint32_t m_StaticSceneVersion;

        static ComPtr<ID3D11DepthStencilState> m_DepthStateEnable;
        static ComPtr<ID3D11DepthStencilState> m_DepthStateReadOnly;
        static ComPtr<ID3D11DepthStencilState> m_DepthStateDisable;

        static ComPtr<ID3D11BlendState> m_BlendState[MAX_BLENDSTATE];

        static LIGHT m_Light;
    public:
        // Init／DisposeはGPU基盤全体、Begin／Endは1フレームの開始と画面表示を担当する。
        // 作れなかった時はfalse（理由はログへ出す）。その時は描画しないこと。
        static bool Init();
        static void Dispose();
        static void Begin();
        static void End();

		// BackBufferの大きさを変える（ウィンドウのサイズ変更）。0×0（最小化）の時は何もしない。
        static bool ResizeBackBuffer(uint32_t width, uint32_t height);
        // BackBufferへ描けるか（作り直しに失敗している間はfalse。描画を飛ばして作り直しを再試行する）。
        static bool IsBackBufferReady() noexcept { return m_RenderTargetView && m_DepthStencilView; }
        // フルスクリーン（画面の独占）を始める・やめる。窓は先に Application::SetDisplayMode で、画面全体を覆う枠の無い窓にしておく。
        // 画面の解像度とリフレッシュレートは変えない（今の画面の設定のまま独占する）。独占できなければfalse（窓のまま描き続ける）。
        // 大きさが変わればWM_SIZEが届き、次のフレームでBackBufferが作り直される。
        static bool SetExclusiveFullscreen(bool fullscreen);
        // 画面を独占しているか。ほかのアプリへ切り替えると、DXGIが独占をやめる（最小化する）ので、毎回スワップチェーンに聞く。
        static bool IsExclusiveFullscreen();
        static uint32_t GetBackBufferWidth() noexcept { return m_BackBufferWidth; }
        static uint32_t GetBackBufferHeight() noexcept { return m_BackBufferHeight; }
		// 描画先をRenderTargetへ切り替えて、シーンの背景色と深度で消す。描画先が空ならfalse。
		// 3DはRenderTargetのHDRの画像へ描かれる。描き終えたらResolveSceneを呼ぶ。
        static bool BeginRenderTarget(RenderTarget& target);
        // 今3Dを描いているHDRの画像（BeginSceneColor から ResolveScene まで）。カメラの視点で描いている間だけ値がある
        // （影の地図・反射のプローブを撮っている間はnullptr）。
        static HdrColorTarget* GetSceneTarget() noexcept { return m_ResolveTarget; }
        // 途中で別の画像へ描いた後（深度の下描き・遮蔽の計算）、描画先をHDRの画像とその深度へ戻す。
        // ビューポート・ブレンド・深度の状態も、不透明な物を描く時の物へ戻す。
        static void BindSceneTarget();
        // 画面全体を覆う三角形を1枚描く準備（ブレンドなし・深度を使わない・頂点バッファなし）。シェーダーと描画先は呼ぶ側が付ける。
        static void PrepareFullscreenPass();
		// 3Dを描き終えた後に呼ぶ。HDRの画像の明るさを、露出を掛けてから画面に収め（Hableの曲線）、sRGBへ直して、
		// 表示する描画先（BackBufferか、BeginRenderTargetで選んだRenderTarget）へ写す。以降の描画（ImGui）はその描画先へ書く。
		// Begin・BeginRenderTargetの後に1回だけ効く（2回目以降は何もしない）。
        static void ResolveScene();
		// 画面全体へ掛ける効果を決める・消す。次のResolveSceneから効く。値は0〜1へ丸める（数でない値は0）。
		static void SetScreenEffect(const ScreenEffect& effect) noexcept;
		static void ClearScreenEffect() noexcept { m_ScreenEffect = ScreenEffect{}; }
		static const ScreenEffect& GetScreenEffect() noexcept { return m_ScreenEffect; }
		// 効果で重ねる画像（透明度つき。透明度の濃い所から順に現れる）。nullptrなら重ねない。Rendererが参照を持つ。
		static void SetScreenEffectTexture(ID3D11ShaderResourceView* texture) noexcept;
		// 3Dを描く画像の、1画素の標本の数（描画設定がMSAAの時だけ2以上）。描画設定の数をこのPCが使えない時は、
		// 使える数まで下げた値（下げた時は、最初に1回だけ警告を出す）。
        static uint32_t GetSceneSampleCount();
		// sRGBの値（画面で見た通りに決めた色）を、光の計算に使うリニアの値へ直す（0〜1の1成分）。
		// 色はsRGBで持ち、明るさの倍率（ライトの強さなど）はリニアで持つ。シェーダーの ColorSpace.hlsli と同じ式。
        static float SrgbToLinear(float value) noexcept;
		// 露出（HDRの明るさに掛ける倍率）。カメラが毎フレーム決める。
        static void SetExposure(float exposure) noexcept { m_Exposure = exposure; }
        static float GetExposure() noexcept { return m_Exposure; }
		// 描画先をBackBufferへ戻して、指定の色で消す（エディタの背景）。
        static void BeginBackBuffer(const float clearColor[4]);
		// 3Dシーンの背景色。
        static constexpr float SceneClearColor[4] = { 0.02f, 0.025f, 0.04f, 1.0f };
        static void SetDepthMode(DepthMode mode);
        static void SetDepthEnable(bool Enable);
        // 各Set関数は対応するHLSL定数バッファへ値を転送する。
        static void SetWorldMatrix(Matrix4x4* WorldMatrix);
        static void SetViewMatrix(Matrix4x4* ViewMatrix);
        static void SetProjectionMatrix(Matrix4x4* ProjectionMatrix);
        static void SetMaterial(const Resource::MaterialData& Material);
        static void SetLight(LIGHT Light);
        // スキニング用シェーダー（ModelSkinned）のBoneBuffer(b5)へ、骨ごとのスキン行列を送る。
        // countがMaxBoneMatricesを超えた分は送らない。matricesがnullptrなら何もしない。
        static constexpr uint32_t MaxBoneMatrices = 128;
        static void SetBoneMatrices(const Matrix4x4* matrices, uint32_t count);
        static ID3D11Device* GetDevice(void) { return m_Device.Get(); }
        static ID3D11DeviceContext* GetDeviceContext(void) { return m_DeviceContext.Get(); }
        static void SetBlendState(int nBlendState);
        static IDXGISwapChain* GetSwapChain() { return m_SwapChain.Get(); }
        static void ClearDepthBuffer() {
            m_DeviceContext->ClearDepthStencilView(m_DepthStencilView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
        }

        static LIGHT GetLight();

        // --- 同じ設定の繰り返しを省く ---
        // 描画1回ごとに、シェーダーと画像を必ず設定し直していたのをやめ、直前と同じなら飛ばす。
        // シェーダーは ShaderResource::Bind、材質の画像（t0・t3〜t5）は TextureResource::Bind / Unbind が、ここへ尋ねてから設定する。
        // それ以外の所でシェーダーや画像を直接変えた後は、InvalidateStateCacheで覚えを捨てる。
        static void InvalidateStateCache() noexcept;
        static bool IsShaderBound(const void* shader, bool depthOnly) noexcept {
            return m_BoundShader == shader && m_IsBoundShaderDepthOnly == depthOnly;
        }
        static void SetBoundShader(const void* shader, bool depthOnly) noexcept {
            m_BoundShader = shader;
            m_IsBoundShaderDepthOnly = depthOnly;
        }
        // 覚えるのはt0〜t5（t1・t2は影の地図で、TextureResourceを通さないので使われない）。それより上のスロットは毎回設定する。
        static constexpr uint32_t CachedTextureSlots = 6;
        static bool IsTextureBound(uint32_t slot, const void* view) noexcept {
            return slot < CachedTextureSlots && m_HasBoundTexture[slot] && m_BoundTexture[slot] == view;
        }
        static void SetBoundTexture(uint32_t slot, const void* view) noexcept {
            if (slot < CachedTextureSlots) {
                m_BoundTexture[slot] = view;
                m_HasBoundTexture[slot] = true;
            }
        }

        // --- 見えない物を描かない ---
        // 物を包む球（ワールドの中心と半径）が、今のカメラ（影の地図へ描いている時は、その光）から見えるか。
        // OutOfView：映る範囲の外。TooSmall：映るが、画面上で描画設定の画素数より小さい（影の地図へ描いている時は調べない）。
        enum class Visibility { Visible, OutOfView, TooSmall };
        static Visibility TestSphereVisibility(const Vector3& center, float radius);
        // 映る範囲の中か（大きさは見ない）。
        static bool IsSphereInView(const Vector3& center, float radius);

        // 画面へ出す時に、垂直同期を待つか。切ると、1フレームに掛かる本当の時間（CPUとGPUの遅い方）を測れる（--perf --uncapped）。
        static void SetVSyncEnabled(bool enabled) noexcept { m_IsVSyncEnabled = enabled; }
        static bool IsVSyncEnabled() noexcept { return m_IsVSyncEnabled; }
        // 画面の絵が次に替わる時まで待つ（ウィンドウを画面へ合成する仕組み＝DWMの、次の合成まで）。待てなければfalse。
        // 1コマの処理が「絵が替わる間隔」に間に合わない時に、コマの始まりを絵の替わる時へそろえるのに使う（Engine::DisplayPacer が決めた回数ぶん待つ）。
        // Present の待ち間隔を2以上にする方法は、ウィンドウ表示（今のスワップチェーンの方式）では守られなかったので使わない。
        static bool WaitForDisplayRefresh() noexcept;
        // 垂直同期を待つ設定の時に、Present の中で待つか（既定はtrue）。falseなら、Present はすぐ戻る。
        // 呼ぶ側が WaitForDisplayRefresh で絵の替わる時まで待つ時に、falseにする（二重に待たない。ウィンドウ表示では、DWMが合成するので絵は裂けない）。
        static void SetWaitInPresent(bool wait) noexcept { m_WaitsInPresent = wait; }
        // 描くのに使っているGPUの名前（性能の計測結果へ、測った時の条件として書く）。分からなければ空。
        static std::string GetAdapterName();
        // ウィンドウが乗っている画面のリフレッシュレート（Hz。143.98のような端数まで返す）。分からなければ60。
        // 垂直同期で絵が画面に出る間隔（1÷この値）を知るのに使う。毎フレーム呼ぶ物ではない（OSへ問い合わせる）。
        static double GetDisplayRefreshRate();

        // --- GPUが描くのに掛かった時間（--perf の計測用。FrameProfilerが有効な時だけ測る） ---
        // 1フレームの流れ：BeginGpuTiming → 影の地図を描く → MarkGpuTiming(Shadow) → 本番の描画 → MarkGpuTiming(Scene) →
        // ImGui → MarkGpuTiming(UI) → EndGpuTiming。結果は数フレーム遅れて出るので、出た分からFrameProfilerへ足す。
        enum class GpuTimingMark : int { Shadow, Scene, UI, Count };
        static void BeginGpuTiming();
        static void MarkGpuTiming(GpuTimingMark mark);
        static void EndGpuTiming();
        // 本番の描画の中で、深度の下描きと環境光の遮蔽（SSAO）の計算に掛かった分を、別に測る（AmbientOcclusionRenderer が呼ぶ）。
        // 1フレームに最初の1回だけ測る（エディタでシーン窓を複数出しても、最初の窓の分）。使わなかったフレームは0になる。
        static void BeginGpuOcclusionTiming();
        static void EndGpuOcclusionTiming();

        // --- 場所ごとの明かり（点光源・スポットライト） ---
        // 1フレームに描く明かりを、まとめてシェーダー（b7）へ送る。countがMaxLocalLightsを超えた分は送らない。
        // lightsがnullptrかcountが0なら、明かり無しにする。
        static constexpr uint32_t MaxLocalLights = 32;
        static void SetLocalLights(const LocalLightData* lights, uint32_t count);

        // --- Direct3Dのデバッグ層（起動引数 --gpudebug） ---
        // 有効にすると、Direct3Dが使い方の間違い（描画先と読む側へ同じ画像を付けた、など）を調べて知らせる。
        // 知らせは毎フレーム受け取ってログへ出す（同じ内容は1回だけ）。重くなるので、調べる時だけ付ける。
        // Initより前に呼ぶ。デバッグ層が入っていないPCでは、付けずに起動する。
        static void SetDebugLayerEnabled(bool enabled) noexcept { m_IsDebugLayerRequested = enabled; }
        // 描くGPUに、高性能な方（ノートPCの外付けのNVIDIA・AMD）を選ぶか（既定はtrue）。falseなら、消費電力の低い方（ノートPCでは内蔵GPU）。
        // Initより前に呼ぶ（起動引数 --igpu。前の内蔵GPUと比べる時に使う）。
        static void SetHighPerformanceGpuPreferred(bool preferred) noexcept { m_IsHighPerformanceGpuPreferred = preferred; }
        // デバッグ層から届いた知らせの数（種類ごとに1回と数える）。
        static uint32_t GetDebugLayerMessageCount() noexcept { return m_DebugLayerMessageCount; }

        // --- 物ごとの明かりの一覧 ---
        // 今まで：どの画素も、送った全部の明かり（最大32個）を1つずつ調べていた。
        // 変更後：描く物ごとに、その物を包む球へ光が届く明かりの番号だけを選んで渡し（b8）、画素はその分だけ調べる。
        // 選び方は「届くかもしれない物は必ず入れる」ので、絵は変わらない。入り切らない時（9個以上）は、全部を調べさせる。
        static constexpr uint32_t MaxObjectLights = 8;
        static void SetObjectLights(const Vector3& center, float radius);
        // 明かりの光が、球（中心と半径）へ届くかもしれないか。届く物を「届かない」と答えない（迷ったら届く、と答える）。
        static bool DoesLightReachSphere(const LocalLightData& light, const Vector3& center, float radius) noexcept;
        // 物の大きさが分からない時など、全部の明かりを調べさせる。
        static void SetAllObjectLights();

        // --- 場所ごとの明かりの影（明かり1つにつき1枚のシャドウマップ） ---
        // 明かりの位置から照らす向きを見た距離を、明かりごとの1枚（配列テクスチャの1層）へ描いておき、ふつうの描画のシェーダーが
        // 画素ごとに比べて、壁や物の向こうへ光を届かせない。描くのは必要な時だけ（→ Game::Draw の UpdateLocalLights）。
        // 地図は2組ある。「焼いた地図」は動かない物だけを描いた物で、配置が変わるまで描き直さない。「使う地図」はシェーダーが読む物で、
        // 焼いた地図を写した上へ、動く物（人物）だけを描き足す。人物が動くたびに壁や床まで描き直さないための分け方。
        // 1フレームの流れ：BeginLocalShadowPass(番号, 種類) → 影を落とす物を描く → EndLocalShadowPass を、描き直す明かりの数だけ繰り返す。
        static constexpr uint32_t MaxLocalShadows = 32;
        // 地図の一辺（画素）。描画設定（GraphicsSettings）の値で作る。
        static uint32_t GetLocalShadowMapSize() noexcept { return m_LocalShadowMapSize; }
        enum class LocalShadowPass {
            Static,		// 動かない物を、焼いた地図へ描く（消してから描く。終わると、使う地図へ写す）
            Moving,		// 焼いた地図を使う地図へ写してから、その上へ動く物を描き足す
        };
        // 影の地図の番号（層）を1つ借りる・返す。空きが無ければ-1（その明かりは影を落とさない）。
        static int AcquireLocalShadowSlot() noexcept;
        static void ReleaseLocalShadowSlot(int slot) noexcept;
        // 番号slotの層へ、明かりから見た行列で描き始める。始められなければfalse。
        static bool BeginLocalShadowPass(int slot, LocalShadowPass pass, const Matrix4x4& view, const Matrix4x4& projection);
        static void EndLocalShadowPass();
        // 番号slotの使う地図を、焼いた地図（動かない物だけ）へ戻す。動く物が照らす範囲から居なくなった時に使う。
        static void RestoreLocalShadow(int slot);
        // シェーダーに読ませる影の地図を、「焼いた地図」（動かない物だけ）にする。falseで「使う地図」（動く物を描き足した物）へ戻す。
        // 反射のプローブを撮る間だけtrueにする。撮るのは動かない物だけなので、使う地図を読むと、写っていない人物の影だけが
        // 床や壁に残った景色が撮られ、撮り直すまで映り込みに残る。平行光源（t1）と明かりごと（t2）の両方を切り替える。
        static void SetStaticShadowMapsOnly(bool staticOnly);
        // 動かない物の配置が変わった回数。変わったら、明かりが焼いておいた影を描き直す。
        static uint32_t GetStaticSceneVersion() noexcept { return m_StaticSceneVersion; }
        static void InvalidateLocalShadows() noexcept { ++m_StaticSceneVersion; }

        // --- 平行光源の影（シャドウマップ） ---
        // 光から見た距離だけを地図へ描いておき、ふつうの描画のシェーダーが、画素ごとに光からの距離を地図と比べて影を付ける。
        // 地図は2枚ある。「焼いた地図」は動かない物だけを描いた物で、配置・光の向き・範囲が変わるまで描き直さない。
        // 「使う地図」はシェーダーが読む物で、焼いた地図の上へ、動く物（人物）だけを毎フレーム描き足す。
        // 描き足す前に、前のフレームで動く物を描いた所だけを焼いた地図から戻す（地図全体を写すと重いので、四角い範囲だけ戻す）。
        // 1フレームの流れ：PrepareShadowPass → （古ければ）BeginStaticShadowPass → 動かない物を描く → EndShadowPass →
        //   BeginMovingShadowPass → 動く物を描く → EndShadowPass → FinishShadowPass → ふつうの描画（Begin以降）。
        // 地図の一辺（画素）。描画設定（GraphicsSettings）の値で作る。
        static uint32_t GetShadowMapSize() noexcept { return m_ShadowMapSize; }
        // 影を落とす範囲（中心と半径の球）と今の光の向きから、地図の見え方（平行投影）を決める。
        // 影を付けられない時（影が無効・光が無効・作れていない）はfalseを返し、影なしで描かれるようにする。
        static bool PrepareShadowPass(const Vector3& center, float radius);
        // 焼いた地図が古いか（まだ焼いていない・見え方が変わった・動かない物の配置が変わった・地図を作り直した）。
        static bool NeedsStaticShadowBake() noexcept;
        // 焼いた地図を消して、動かない物を描き始める。EndShadowPassで、使う地図へ全体を写す。
        static bool BeginStaticShadowPass();
        // 動く物が居る球（ワールドの中心と半径）。
        struct ShadowCaster {
            Vector3 Center;
            float Radius = 0.0f;
        };
        // 前のフレームで動く物を描いた所を焼いた地図から戻し、今のフレームの動く物を描き始める。
        // 描く物が無い時（count が 0）は、戻すだけ行ってfalseを返す。
        static bool BeginMovingShadowPass(const ShadowCaster* casters, uint32_t count);
        static void EndShadowPass();
        // 影の描き込みを終えて、ふつうの描画のシェーダーが地図を読めるようにする。
        static void FinishShadowPass();
        // 描画設定（GraphicsSettings）が変わっていれば、影の地図を作り直す。毎フレーム、描く前に呼ぶ。
        static void ApplyGraphicsSettings();
        // シャドウマップへ描いている途中か。影を落とさせたくない物（当たり判定の線など）は、Drawでこれを見て描かない。
        static bool IsShadowPass() noexcept { return m_IsShadowPass; }
        // カメラから見た深度だけを先に描いている途中か（深度の下描き。画面の奥行きから環境光の遮蔽を求めるのに使う）。
        // 影の地図と同じく色は要らないが、映る範囲と「小さすぎる物を省く」の判断は、本番の描画と同じにする（同じ物を描くため）。
        static bool IsDepthPrepass() noexcept { return m_IsDepthPrepass; }
        static void SetDepthPrepass(bool drawing) noexcept { m_IsDepthPrepass = drawing; }
        // 深度だけを描いている途中か（影の地図か、深度の下描き）。画像・材質・明かりを設定せず、ピクセルシェーダーも付けない。
        static bool IsDepthOnlyPass() noexcept { return m_IsShadowPass || m_IsDepthPrepass; }
        // 反射のプローブ（ReflectionProbeRenderer）を撮っている途中か。映り込みに入れたくない物（当たり判定の線など）は、これを見て描かない。
        static bool IsProbeCapture() noexcept { return m_IsProbeCapture; }
        static void SetProbeCapture(bool capturing) noexcept { m_IsProbeCapture = capturing; }
        // 影の有無と濃さ（0〜1。1で、影の中は環境光だけになる）。
        static void SetShadowSettings(bool enabled, float strength) noexcept;
        static bool IsShadowEnabled() noexcept { return m_IsShadowEnabled; }
        static float GetShadowStrength() noexcept { return m_ShadowStrength; }
        // 半透明粒子の描画順を決めるため、現在のビュー行列を返す。
        static const Matrix4x4& GetCurrentViewMatrix() noexcept { return m_CurrentViewMatrix; }
        static const Matrix4x4& GetCurrentProjectionMatrix() noexcept { return m_CurrentProjectionMatrix; }

        // エディタの自由カメラ用。上書き中は、SetViewMatrix・SetProjectionMatrixへ何を渡されても、
        // ここで渡した行列をシェーダーへ送る（Scene側のカメラのDrawを変えずに視点だけ差し替える）。
        static void SetCameraOverride(const Matrix4x4& view, const Matrix4x4& projection);
        static void ClearCameraOverride() noexcept { m_HasCameraOverride = false; }

    private:
        // BackBufferの描画先と深度Bufferを作る／描画先とビューポートへ設定する。
        static bool CreateBackBufferViews(uint32_t width, uint32_t height);
        static void BindBackBuffer();
		// HDRの描画先へ切り替えて消し、ResolveSceneで写す先を覚える。HDRの画像を作れない時は、写す先へ直接描く。
        static void BeginSceneColor(HdrColorTarget& hdr, ID3D11RenderTargetView* destination, ID3D11DepthStencilView* depth,
            uint32_t width, uint32_t height);
        static bool CreateToneMapResources();
		// FXAA（トーンマップした後の画像の縁を見つけて、ぼかす）のシェーダーとサンプラー。作れなくても描ける（FXAAなしになる）。
        static void CreateFxaaResources();
		// このフレームのカメラの位置（今のビュー行列から求める）と露出を、b9へ送る。
        static void UploadCameraConstants();
		// 3Dを描くHDRの画像の形式（描画設定で決まる）。
        static DXGI_FORMAT GetSceneColorFormat() noexcept;

		// BackBufferの大きさのHDRの画像と、トーンマップの道具（画面全体の三角形のシェーダー・露出を送る定数バッファb9）。
		// MSAAの画像は、標本ごとにトーンマップしてから平均する別のシェーダー（m_ToneMapMultisamplePixelShader）で写す。
        static HdrColorTarget m_SceneColor;
        static ComPtr<ID3D11VertexShader> m_ToneMapVertexShader;
        static ComPtr<ID3D11PixelShader> m_ToneMapPixelShader;
        static ComPtr<ID3D11PixelShader> m_ToneMapMultisamplePixelShader;
        static ComPtr<ID3D11PixelShader> m_FxaaPixelShader;
        static ComPtr<ID3D11SamplerState> m_PostSampler;	// なめらかに読む・端で折り返さない（s3。FXAAが使う）
        static ComPtr<ID3D11Buffer> m_CameraBuffer;
        static float m_Exposure;
		// 画面全体へ掛ける効果（b11・t7・s4。トーンマップのシェーダーが読む）。重ねる画像が無い時は、1×1の透明な画像を付ける。
		static ScreenEffect m_ScreenEffect;
		static ComPtr<ID3D11Buffer> m_ScreenEffectBuffer;
		static ComPtr<ID3D11SamplerState> m_ScreenEffectSampler;
		static ComPtr<ID3D11ShaderResourceView> m_ScreenEffectTexture;
		static ComPtr<ID3D11ShaderResourceView> m_ScreenEffectEmptyTexture;
		// 今のフレームでResolveSceneが読む画像と、写す先。
        static ID3D11ShaderResourceView* m_ResolveSource;
        static ID3D11RenderTargetView* m_ResolveDestination;
        static ID3D11DepthStencilView* m_ResolveDepth;
        static bool m_IsResolveSourceMultisampled;
        static HdrColorTarget* m_ResolveTarget;	// 読む画像の持ち主（FXAAの時、トーンマップした後の画像を借りる）

        static bool m_IsHighPerformanceGpuPreferred;
        static uint32_t m_BackBufferWidth;
        static uint32_t m_BackBufferHeight;
        static Matrix4x4 m_CurrentViewMatrix;
        static Matrix4x4 m_CurrentProjectionMatrix;
        static Matrix4x4 m_OverrideViewMatrix;
        static Matrix4x4 m_OverrideProjectionMatrix;
        static bool m_HasCameraOverride;

        // 影のシェーダー用の値（b6）を送り、シャドウマップとサンプラーをピクセルシェーダーへ設定する。
        static void UploadShadowConstants(bool enabled, const Matrix4x4& lightViewProjection, float depthRange);
        static bool m_IsShadowPass;
        static bool m_IsDepthPrepass;
        static bool m_IsProbeCapture;
        static bool m_IsVSyncEnabled;
        static bool m_WaitsInPresent;
        // 同じ設定の繰り返しを省くための覚え（最後に設定したシェーダー・t0の画像・材質）。
        static const void* m_BoundShader;
        static bool m_IsBoundShaderDepthOnly;
        static const void* m_BoundTexture[CachedTextureSlots];
        static bool m_HasBoundTexture[CachedTextureSlots];
        static bool m_HasLastMaterial;
        // 今のカメラから見える範囲を囲む6枚の面（法線は内向き、xyzが法線・wが距離）。行列が変わったら作り直す。
        static Vector4 m_FrustumPlanes[6];
        static bool m_IsFrustumDirty;
        static void UpdateFrustumPlanes();
        // 影を描く前のカメラの行列（影を描き終えたら戻す）。
        static Matrix4x4 m_SavedViewMatrix;
        static Matrix4x4 m_SavedProjectionMatrix;
        static bool m_IsShadowEnabled;
        static float m_ShadowStrength;
    };
} // namespace Engine
