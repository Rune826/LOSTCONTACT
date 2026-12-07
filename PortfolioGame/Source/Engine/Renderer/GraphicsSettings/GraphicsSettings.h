#pragma once

#include <cstdint>
#include <string>

#include "../../Application/DisplayMode.h"

namespace Engine {
	// 描画の質の段階。「高」は省かない（今後の強化もまずここへ入る）。「標準」は目に付く所を変えずに、
	// ほとんど視界に入らない所だけ省く。「低」は弱いPC向けで、見て分かる差が出る代わりに軽い。
	// 「個別」は、段階の値を1項目ずつ変えた状態。
	enum class GraphicsQuality : int {
		Low,
		Standard,
		High,
		Custom,
	};

	// 画面の縁のギザギザを減らす方式。
	enum class AntiAliasingMode : int {
		Off,	// 何もしない
		Fxaa,	// 描き終えた画像の縁を見つけて、ぼかす（軽い。細かな模様も少しぼける）
		Msaa,	// 1画素を複数の点で描き、縁の画素だけ色を混ぜる（きれい。描く途中の画像のメモリが標本の数だけ増える）
	};

	// 模様の画像（テクスチャ）の細かさ。
	enum class TextureQuality : int {
		Low,	// 一番細かい縮小画像の段を読まず、法線の画像も使わない（面の細かな凹凸が消える）
		Medium,	// 一番細かい縮小画像の段を読まない（近くで見た模様が少しぼける）
		High,	// 全部の段を読む
	};

	// 描画の質に関わる値。質を上げ下げする所をコードの定数へ散らさず、ここへ集める。
	// 新しい描画の機能を足す時は、ここへ項目を足し、MakePresetで段階ごとの値を決め、読む側（Renderer・シェーダー）へ渡す。
	struct GraphicsSettingsData {
		// --- 平行光源の影 ---
		std::uint32_t ShadowMapSize = 4096;			// 影の地図の一辺（画素）
		int ShadowFilterTaps = 9;					// 影の縁をならすために比べる数（1・4・9）
		float ShadowFilterFadeDistance = 0.0f;		// カメラからこれより遠い画素は、1か所だけ比べる（0なら減らさない）

		// --- 照明（場所ごとの明かり）の影 ---
		bool LocalShadowsEnabled = true;			// 照明が影を落とすか（切ると、壁の向こうも照らす）
		std::uint32_t LocalShadowMapSize = 512;		// 明かり1つの影の地図の一辺（画素）
		int LocalShadowFilterTaps = 4;				// 影の縁をならすために比べる数（1・4）
		float MovingShadowDistance = 0.0f;			// カメラからこれより遠い明かりには、動く物（人物）の影を描き足さない（0なら制限なし）
		bool MovingShadowOnlyOnScreen = false;		// 照らす範囲が画面に映っている明かりにだけ、動く物の影を描き足す

		// --- 物を省く ---
		float MinScreenPixels = 0.0f;				// 画面上でこの画素数より小さくしか映らない物は描かない（0なら省かない）
		bool ThinObjectsCastShadow = true;			// 床に張り付いた薄い物（ケーブル・通気口）にも影を落とさせるか

		// --- 照明 ---
		int MaxLocalLights = 32;					// 1フレームに計算する明かりの数の上限（1〜32）

		// --- 材質 ---
		TextureQuality Texture = TextureQuality::High;	// 模様の画像の細かさ。法線の画像を使うか（AreNormalMapsEnabled）も、これで決まる
		std::uint32_t Anisotropy = 16;				// 異方性フィルタの倍率（1・2・4・8・16）。斜めに見た面の奥を、どこまでくっきり読むか。
													// 1なら異方性を使わない（縮小画像の段の間をなめらかにつなぐだけ）

		// --- 反射のプローブ（IBL） ---
		bool ReflectionProbesEnabled = true;		// 周りを写した画像を、環境光と映り込みに使うか（切ると、上下2色の環境光だけ）
		std::uint32_t ReflectionProbeSize = 128;	// プローブ1面の一辺（64・128・256）

		// --- 環境光の遮蔽（SSAO） ---
		bool AmbientOcclusionEnabled = true;		// 画面の奥行きから、角・継ぎ目・物の根元の環境光を暗くするか（切ると、深度の下描きもしない）
		int AmbientOcclusionSamples = 12;			// 1画素で調べる点の数（6・8・12・16）。少ないほど軽いが、暗さがむらになりやすい

		// --- 光のにじみ（ブルーム） ---
		bool BloomEnabled = true;					// 明るい照明・光る物の周りに、光をにじませるか（強さ・広がりは、カメラの調整値）

		// --- 色 ---
		bool HdrCompactFormat = false;				// 3Dを描く途中の画像を、32ビットの形式（R11G11B10）にする（切なら64ビットのR16G16B16A16）。
													// 読み書きの量が半分になる代わりに、暗い所のなだらかな変化が粗くなる

		// --- アンチエイリアス ---
		AntiAliasingMode AntiAliasing = AntiAliasingMode::Msaa;	// 縁のギザギザを減らす方式
		std::uint32_t MsaaSamples = 8;				// MSAAの標本の数（2・4・8）。PCが使えない数なら、使える数まで下げて描く

		bool operator==(const GraphicsSettingsData&) const = default;

		// 法線の画像で、面の細かな凹凸を光に出すか（テクスチャの品質が「低」の時は切り、頂点の法線だけで光を計算する）。
		bool AreNormalMapsEnabled() const noexcept { return Texture != TextureQuality::Low; }
		// 模様の画像を読む、一番細かい縮小画像の段（0が元の大きさ。1なら縦横半分の段から読む）。
		float GetTextureMinLod() const noexcept { return Texture == TextureQuality::High ? 0.0f : 1.0f; }
	};

	// 今の描画設定を持つ窓口。Rendererとシェーダーへ渡す値は、毎フレームここから読む。
	// 値を変えるとGetVersionが増えるので、作り直しが要る物（影の地図）は、それを見て作り直す。
	class GraphicsSettings {
	public:
		static GraphicsSettings& Instance();

		const GraphicsSettingsData& Get() const noexcept { return m_data; }
		GraphicsQuality GetQuality() const noexcept { return m_quality; }
		// 値が変わるたびに増える。
		std::uint32_t GetVersion() const noexcept { return m_version; }

		// 段階を選ぶ（その段階の値へ全部そろえる）。Customを渡した時は、今の値のまま「個別」にする。
		void SetQuality(GraphicsQuality quality);
		// 値を1項目ずつ変えた時に呼ぶ。範囲の外の値は収める。どの段階とも違えば「個別」になる。
		void Set(const GraphicsSettingsData& data);

		// 段階ごとの値。
		static GraphicsSettingsData MakePreset(GraphicsQuality quality) noexcept;
		static const char* GetQualityLabel(GraphicsQuality quality) noexcept;
		// アンチエイリアスの方式の表示名（「なし」「FXAA」「MSAA」）。
		static const char* GetAntiAliasingLabel(AntiAliasingMode mode) noexcept;
		// テクスチャの品質の表示名（「低」「中」「高」）。
		static const char* GetTextureQualityLabel(TextureQuality quality) noexcept;

		// 画面への出し方（窓・仮想フルスクリーン・フルスクリーン）。描画の質の段階とは別に持つ（段階を変えても変わらない）。
		// 初期値は仮想フルスクリーン。変えると、次のフレームの初めに Game が窓と画面の独占を合わせる。
		DisplayMode GetDisplayMode() const noexcept { return m_displayMode; }
		void SetDisplayMode(DisplayMode mode) noexcept;
		// 画面への出し方の表示名（「窓」「仮想フルスクリーン」「フルスクリーン」）。
		static const char* GetDisplayModeLabel(DisplayMode mode) noexcept;
		// 窓の時のクライアント領域の大きさ（画面の画素）。0×0なら自動（1280×720 × 表示倍率）。出し方と同じく、段階とは別に持つ。
		std::uint32_t GetWindowWidth() const noexcept { return m_windowWidth; }
		std::uint32_t GetWindowHeight() const noexcept { return m_windowHeight; }
		void SetWindowSize(std::uint32_t width, std::uint32_t height) noexcept;
		// コマを進める速さ。垂直同期が入なら画面のリフレッシュレートに合わせ、切なら上限（毎秒のコマ。0なら上限なし）まで進める。
		// 出し方と同じく、段階とは別に持つ。ApplyFrameRateLimit で FrameRateLimit へ渡す（起動引数 --fps・--perf の時は渡さない）。
		bool IsVSyncEnabled() const noexcept { return m_isVSyncEnabled; }
		int GetFrameRateCap() const noexcept { return m_frameRateCap; }
		void SetFrameRate(bool vsyncEnabled, int frameRateCap) noexcept;
		void ApplyFrameRateLimit() const noexcept;

		// 設定ファイル（実行フォルダの Settings/Graphics.json）。素材（Assets）とは分ける（遊ぶ人ごとの設定なので）。
		// 読めない・無い時は「標準」のままfalse。知らない項目は読み飛ばし、無い項目は段階の値を使う。
		bool Load();
		bool Save() const;
		static const char* GetFilePath() noexcept;

		// 今の値の説明（--perf の結果ファイルへ、測った時の条件として書く）。
		std::string Describe() const;

	private:
		GraphicsSettings();
		// 範囲の外の値を収める。
		static GraphicsSettingsData Sanitize(GraphicsSettingsData data) noexcept;

		GraphicsQuality m_quality = GraphicsQuality::Standard;
		GraphicsSettingsData m_data;
		std::uint32_t m_version = 1;
		DisplayMode m_displayMode = DisplayMode::Borderless;
		std::uint32_t m_windowWidth = 0;
		std::uint32_t m_windowHeight = 0;
		bool m_isVSyncEnabled = true;
		int m_frameRateCap = 0;
	};
} // namespace Engine
