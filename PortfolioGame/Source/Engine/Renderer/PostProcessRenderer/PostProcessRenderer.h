#pragma once

#include <d3d11.h>

namespace Engine {
	struct HdrColorTarget;

	// 画面全体へ掛ける効果（体力が減った時の、画面の端の血と赤みなど）。値はどれも0で「何もしない」。
	// PostProcessRenderer が、トーンマップと同じシェーダーの中で、明るさを画面に収めた後・sRGBへ直す前に掛ける。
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

	// 光のにじみ（ブルーム）の調整値。カメラ（CameraController）が毎フレーム渡す（露出と同じ。数値の正本はカメラの調整値）。
	// 使うかどうかは描画設定（GraphicsSettingsData::BloomEnabled）で決める。
	// 初期値は、ステージと小物の部屋（--kitpreview）を撮り比べて決めた（2026-12-07）。このゲームは暗く、壁は 0.1 前後、
	// 照らされた床・小物の小さな灯り・発光する線が 0.3〜1 ほど（露出を掛けた後）。
	// 初めはしきい値 0.3・強さ 2・広がり 0.6 だったが、照らされた床や赤い塗装の反射まで大きくにじみ、目が疲れた（利用者が遊んで気づいた）。
	// しきい値を 0.6 へ上げ、強さを 0.7、広がりを 0.35 へ下げた（配管の台の前で、にじみが足す明るさは約 8 割減。小さな灯りには、かすかに残る）。
	// しきい値を 1 以上にすると、小さな灯り（発光の色は 1 まで）がにじまなくなる。
	struct BloomParameters {
		float Intensity = 0.7f;		// にじんだ光を足す強さ（0で足さない）
		float Threshold = 0.6f;		// にじみ始める明るさ（露出を掛けた後のリニアの値。トーンマップの後の画面では、sRGB でおよそ 125）
		float Softness = 0.5f;		// 0〜1。しきい値の前後を、どれだけなめらかにつなぐか（しきい値に対する割合。0なら、超えた分だけ急に出る）
		float Scatter = 0.35f;		// 0〜1。どこまで遠くへにじむか（大きいほど、縮小した深い段の、広くぼけた光の割合が増える）
	};

	// 後処理。3Dを描き終えたHDRの画像を、表示する描画先へ写す時に掛ける処理をまとめる。
	//   光のにじみ（ブルーム。描画設定で入の時）：明るい所だけを取り出して縮小を重ね、拡大しながら混ぜてぼかす（後処理の値・t9・s4）。
	//     トーンマップの前のHDRの値へ足すので、MSAA・FXAAのどちらでも同じに掛かる。
	//     しきい値と足す強さは、画面全体へ掛ける効果と同じ「後処理の値」で渡す。
	//   後処理の値（露出・効果・ブルーム）は、パス用の箱（ShaderSlots.hlsli の CB_SLOT_PASS）へ、Resolve が描く直前に付ける。
	//   トーンマップ：露出を掛けてから、明るさを画面に収め（Hableの曲線）、sRGBへ直す。MSAAの画像は、標本ごとにトーンマップしてから平均する。
	//   画面全体へ掛ける効果（ScreenEffect。後処理の値・t7・s4）：トーンマップと同じシェーダーの中で掛ける。
	//   FXAA（描画設定がFXAAの時）：トーンマップした後の画像の縁を見つけて、ぼかす（s3）。
	// どの画像からどこへ写すか（HDRの画像・描画先・深度）と、露出の値（Renderer::GetExposure）は Renderer が持ち、
	// Renderer::ResolveScene が Resolve を呼ぶ。Init／Dispose も Renderer が呼ぶ。
	class PostProcessRenderer {
	public:
		// シェーダー・サンプラー・後処理の値を作る。トーンマップを作れなかった時だけfalse（MSAA・FXAA・効果・ブルームの道具は、無くても描ける）。
		static bool Init();
		static void Dispose() noexcept;
		// トーンマップのシェーダーがあるか（無ければ、Rendererは写す先へ直接描く）。
		static bool IsAvailable() noexcept;
		// MSAAの画像用のトーンマップがあるか（無ければ、RendererはMSAAなしで描く）。
		static bool IsMultisampleAvailable() noexcept;

		// sourceを、destinationへ写す（ブルーム → トーンマップ → 画面全体の効果 → 描画設定がFXAAならFXAA）。
		// sourceOwnerは、sourceを持つHDRの画像（FXAAの時はトーンマップした後の画像を、ブルームの時は縮小した段を借りる）。
		// 露出は Renderer::GetExposure を読む。写す先は、sourceと同じ大きさ。
		// 描いた後は、t0・t9を外す（シェーダー・ブレンド・深度は呼ぶ側が戻す。ビューポートは写す先の全体）。
		static void Resolve(ID3D11ShaderResourceView* source, bool isMultisampled, HdrColorTarget* sourceOwner,
			ID3D11RenderTargetView* destination, ID3D11DepthStencilView* depth);

		// 画面全体へ掛ける効果を決める・消す。次の写す時から効く。値は0〜1へ丸める（数でない値は0）。
		static void SetScreenEffect(const ScreenEffect& effect) noexcept;
		static void ClearScreenEffect() noexcept;
		static const ScreenEffect& GetScreenEffect() noexcept;
		// 効果で重ねる画像（透明度つき。透明度の濃い所から順に現れる）。nullptrなら重ねない。PostProcessRendererが参照を持つ。
		static void SetScreenEffectTexture(ID3D11ShaderResourceView* texture) noexcept;

		// ブルームの調整値。範囲の外の値は収める（数でない値は、初期値）。次の写す時から効く。
		static void SetBloomParameters(const BloomParameters& parameters) noexcept;
		static const BloomParameters& GetBloomParameters() noexcept;
		// ブルームのシェーダーを用意できたか（できなければ、描画設定が入でもにじませない）。
		static bool IsBloomAvailable() noexcept;

		// 遊ぶ人が決める明るさ。トーンマップと画面全体の効果の後、sRGBへ直す前に、色を (1 ÷ 明るさ) 乗する。
		// 1なら何もしない。大きいほど暗い所を持ち上げ、白（1）は白のまま。ImGuiで描く画面の字・メニューには掛からない。
		// 範囲の外は収める（数でない値は1）。次の写す時から効く。
		static constexpr float MinimumBrightness = 0.5f;
		static constexpr float MaximumBrightness = 2.0f;
		static void SetBrightness(float brightness) noexcept;
		static float GetBrightness() noexcept;
	};
} // namespace Engine
