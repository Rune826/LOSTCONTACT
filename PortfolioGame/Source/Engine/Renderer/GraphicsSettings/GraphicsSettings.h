//! @file GraphicsSettings.h
//! @brief 描画の質の段階と値（描画設定）を持つGraphicsSettings

#pragma once

#include <cstdint>
#include <string>

#include "../../Application/DisplayMode.h"

namespace Engine {
	//! 描画の質の段階。
	//! @detail 「高」は省かない（今後の強化もまずここへ入る）。「標準」は目に付く所を変えずに、ほとんど視界に入らない所だけ省く。
	//! 「低」は弱いPC向けで、見て分かる差が出る代わりに軽い。「個別」は、段階の値を1項目ずつ変えた状態。
	enum class GraphicsQuality : int {
		Low,		//!< 低。弱いPC向けで、見て分かる差が出る代わりに軽い
		Standard,	//!< 標準。目に付く所を変えずに、ほとんど視界に入らない所だけ省く
		High,		//!< 高。何も省かない
		Custom,		//!< 個別。段階の値を1項目ずつ変えた状態
	};

	//! 画面の縁のギザギザを減らす方式。
	enum class AntiAliasingMode : int {
		Off,	//!< 何もしない
		Fxaa,	//!< 描き終えた画像の縁を見つけて、ぼかす（軽い。細かな模様も少しぼける）
		Msaa,	//!< 1画素を複数の点で描き、縁の画素だけ色を混ぜる（きれい。描く途中の画像のメモリが標本の数だけ増える）
	};

	//! 模様の画像（テクスチャ）の細かさ。
	enum class TextureQuality : int {
		Low,	//!< 一番細かい縮小画像の段を読まず、法線の画像も使わない（面の細かな凹凸が消える）
		Medium,	//!< 一番細かい縮小画像の段を読まない（近くで見た模様が少しぼける）
		High,	//!< 全部の段を読む
	};

	//! 描画の質に関わる値。質を上げ下げする所をコードの定数へ散らさず、ここへ集める。
	//! @detail 新しい描画の機能を足す時は、ここへ項目を足し、MakePresetで段階ごとの値を決め、読む側（Renderer・シェーダー）へ渡す。
	//! 構造体の初期値は「高」の値。
	struct GraphicsSettingsData {
		// --- 平行光源の影 ---
		std::uint32_t ShadowMapSize = 4096;			//!< 影の地図の一辺（画素）
		int ShadowFilterTaps = 9;					//!< 影の縁をならすために比べる数（1・4・9）
		float ShadowFilterFadeDistance = 0.0f;		//!< カメラからこれより遠い画素は、1か所だけ比べる（0なら減らさない）

		// --- 照明（場所ごとの明かり）の影 ---
		bool LocalShadowsEnabled = true;			//!< 照明が影を落とすか（切ると、壁の向こうも照らす）
		std::uint32_t LocalShadowMapSize = 512;		//!< 明かり1つの影の地図の一辺（画素）
		int LocalShadowFilterTaps = 4;				//!< 影の縁をならすために比べる数（1・4）
		//! カメラからこれより遠い明かりには、動く物（人物）の影を描き足さない（0なら制限なし）。
		float MovingShadowDistance = 0.0f;
		bool MovingShadowOnlyOnScreen = false;		//!< 照らす範囲が画面に映っている明かりにだけ、動く物の影を描き足す

		// --- 物を省く ---
		float MinScreenPixels = 0.0f;				//!< 画面上でこの画素数より小さくしか映らない物は描かない（0なら省かない）
		bool ThinObjectsCastShadow = true;			//!< 床に張り付いた薄い物（ケーブル・通気口）にも影を落とさせるか

		// --- 照明 ---
		int MaxLocalLights = 32;					//!< 1フレームに計算する明かりの数の上限（1〜32）

		// --- 材質 ---
		//! 模様の画像の細かさ。法線の画像を使うか（AreNormalMapsEnabled）も、これで決まる。
		TextureQuality Texture = TextureQuality::High;
		//! 異方性フィルタの倍率（1・2・4・8・16）。斜めに見た面の奥を、どこまでくっきり読むか。
		//! @detail 1なら異方性を使わない（縮小画像の段の間をなめらかにつなぐだけ）。
		std::uint32_t Anisotropy = 16;

		// --- 反射のプローブ（IBL） ---
		//! 周りを写した画像を、環境光と映り込みに使うか（切ると、上下2色の環境光だけ）。
		bool ReflectionProbesEnabled = true;
		std::uint32_t ReflectionProbeSize = 128;	//!< プローブ1面の一辺（64・128・256）

		// --- 環境光の遮蔽（SSAO） ---
		//! 画面の奥行きから、角・継ぎ目・物の根元の環境光を暗くするか（切ると、深度の下描きもしない）。
		bool AmbientOcclusionEnabled = true;
		//! 1画素で調べる点の数（6・8・12・16）。少ないほど軽いが、暗さがむらになりやすい。
		int AmbientOcclusionSamples = 12;

		// --- 光のにじみ（ブルーム） ---
		bool BloomEnabled = true;					//!< 明るい照明・光る物の周りに、光をにじませるか（強さ・広がりは、カメラの調整値）

		// --- 色 ---
		//! 3Dを描く途中の画像を、32ビットの形式（R11G11B10）にする（切なら64ビットのR16G16B16A16）。
		//! @detail 読み書きの量が半分になる代わりに、暗い所のなだらかな変化が粗くなる。
		bool HdrCompactFormat = false;

		// --- アンチエイリアス ---
		AntiAliasingMode AntiAliasing = AntiAliasingMode::Msaa;	//!< 縁のギザギザを減らす方式
		std::uint32_t MsaaSamples = 8;				//!< MSAAの標本の数（2・4・8）。PCが使えない数なら、使える数まで下げて描く

		//! 全部の値が同じかを比べる（段階の値と同じかを見るのに使う）。
		//! @retval true  全部の値が同じ
		//! @retval false どれかの値が違う
		bool operator==(const GraphicsSettingsData&) const = default;

		//! 法線の画像で、面の細かな凹凸を光に出すかを返す。
		//! @retval true  法線の画像を使う
		//! @retval false テクスチャの品質が「低」。頂点の法線だけで光を計算する
		bool AreNormalMapsEnabled() const noexcept { return Texture != TextureQuality::Low; }
		//! 模様の画像を読む、一番細かい縮小画像の段を返す。
		//! @return 段の番号（0が元の大きさ。1なら縦横半分の段から読む）
		float GetTextureMinLod() const noexcept { return Texture == TextureQuality::High ? 0.0f : 1.0f; }
	};

	//! 今の描画設定を持つ窓口。Rendererとシェーダーへ渡す値は、毎フレームここから読む。
	//! @detail 値を変えるとGetVersionが増えるので、作り直しが要る物（影の地図）は、それを見て作り直す。
	//! 画面への出し方・窓の大きさ・コマを進める速さも持つ。これらは描画の質の段階とは別で、段階を変えても変わらない。
	class GraphicsSettings {
	public:
		//  ただ1つの描画設定を返す。
		//! @return 描画設定
		static GraphicsSettings& Instance();

		//! 今の値を返す。
		//! @return 今の値
		const GraphicsSettingsData& Get() const noexcept { return m_data; }
		//! 今の段階を返す。
		//! @return 今の段階。どの段階とも違う値なら「個別」
		GraphicsQuality GetQuality() const noexcept { return m_quality; }
		//! 値の版を返す。
		//! @return 値が変わるたびに増える数
		std::uint32_t GetVersion() const noexcept { return m_version; }

		//  段階を選ぶ（その段階の値へ全部そろえる）。
		//! @param [in] quality 選ぶ段階。Customを渡した時は、今の値のまま「個別」にする
		void SetQuality(GraphicsQuality quality);
		//  値を1項目ずつ変えた時に呼ぶ。範囲の外の値は収める。
		//! @param [in] data 新しい値。どの段階とも違えば「個別」になる
		void Set(const GraphicsSettingsData& data);

		//  段階ごとの値を作る。
		//! @param [in] quality 段階
		//! @return その段階の値
		static GraphicsSettingsData MakePreset(GraphicsQuality quality) noexcept;
		//  段階の表示名を返す。
		//! @param [in] quality 段階
		//! @return 表示名（「低」「標準」「高」「個別」）
		static const char* GetQualityLabel(GraphicsQuality quality) noexcept;
		//  アンチエイリアスの方式の表示名を返す。
		//! @param [in] mode 方式
		//! @return 表示名（「なし」「FXAA」「MSAA」）
		static const char* GetAntiAliasingLabel(AntiAliasingMode mode) noexcept;
		//  テクスチャの品質の表示名を返す。
		//! @param [in] quality テクスチャの品質
		//! @return 表示名（「低」「中」「高」）
		static const char* GetTextureQualityLabel(TextureQuality quality) noexcept;

		//! 画面への出し方（窓・仮想フルスクリーン・フルスクリーン）を返す。
		//! @detail 描画の質の段階とは別に持つ（段階を変えても変わらない）。初期値は仮想フルスクリーン。
		//! @return 画面への出し方
		DisplayMode GetDisplayMode() const noexcept { return m_displayMode; }
		//  画面への出し方を変える。
		//! @param [in] mode 画面への出し方。知らない値なら何もしない
		void SetDisplayMode(DisplayMode mode) noexcept;
		//  画面への出し方の表示名を返す。
		//! @param [in] mode 画面への出し方
		//! @return 表示名（「窓」「仮想フルスクリーン」「フルスクリーン」）
		static const char* GetDisplayModeLabel(DisplayMode mode) noexcept;
		//! 窓の時のクライアント領域の幅を返す。
		//! @detail 出し方と同じく、段階とは別に持つ。
		//! @return 幅（画面の画素）。0なら自動（1280×720 × 表示倍率）
		std::uint32_t GetWindowWidth() const noexcept { return m_windowWidth; }
		//! 窓の時のクライアント領域の高さを返す。
		//! @return 高さ（画面の画素）。0なら自動（1280×720 × 表示倍率）
		std::uint32_t GetWindowHeight() const noexcept { return m_windowHeight; }
		//  窓の時のクライアント領域の大きさを決める。
		//! @param [in] width  幅（画面の画素）。0なら自動
		//! @param [in] height 高さ（画面の画素）。0なら自動
		void SetWindowSize(std::uint32_t width, std::uint32_t height) noexcept;
		//! 垂直同期が入かを返す。
		//! @detail 入なら画面のリフレッシュレートに合わせてコマを進め、切なら上限まで進める。出し方と同じく、段階とは別に持つ。
		//! @retval true  垂直同期が入
		//! @retval false 垂直同期が切
		bool IsVSyncEnabled() const noexcept { return m_isVSyncEnabled; }
		//! 垂直同期が切の時の、コマを進める速さの上限を返す。
		//! @return 毎秒のコマの上限。0なら上限なし
		int GetFrameRateCap() const noexcept { return m_frameRateCap; }
		//  コマを進める速さを決める。
		//! @param [in] vsyncEnabled trueなら画面のリフレッシュレートに合わせる
		//! @param [in] frameRateCap 垂直同期が切の時の、毎秒のコマの上限。0以下なら上限なし
		void SetFrameRate(bool vsyncEnabled, int frameRateCap) noexcept;
		//  コマを進める速さを、FrameRateLimit へ渡す。
		void ApplyFrameRateLimit() const noexcept;

		//  設定ファイルを読む。
		//! @retval true  読んだ
		//! @retval false 読めない・無い。描画設定は「標準」のまま
		bool Load();
		//  設定ファイルへ書く。
		//! @retval true  書いた
		//! @retval false 書き込めなかった
		bool Save() const;
		//  設定ファイルの場所を返す。
		//! @return 実行フォルダからの相対の場所（`Settings/Graphics.json`）
		static const char* GetFilePath() noexcept;

		//  今の値の説明を作る。
		//! @return 段階と、全部の値を並べた文字列
		std::string Describe() const;

	private:
		//  「標準」の値で作る。
		GraphicsSettings();
		//  範囲の外の値を収める。
		//! @param [in] data 収める前の値
		//! @return 収めた値
		static GraphicsSettingsData Sanitize(GraphicsSettingsData data) noexcept;

		GraphicsQuality m_quality = GraphicsQuality::Standard;	//!< 今の段階
		GraphicsSettingsData m_data;							//!< 今の値
		std::uint32_t m_version = 1;							//!< 値の版（値が変わるたびに増える）
		DisplayMode m_displayMode = DisplayMode::Borderless;	//!< 画面への出し方
		std::uint32_t m_windowWidth = 0;						//!< 窓の時のクライアント領域の幅（0なら自動）
		std::uint32_t m_windowHeight = 0;						//!< 窓の時のクライアント領域の高さ（0なら自動）
		bool m_isVSyncEnabled = true;							//!< 垂直同期が入か
		int m_frameRateCap = 0;									//!< 垂直同期が切の時の、毎秒のコマの上限（0なら上限なし）
	};
} // namespace Engine
