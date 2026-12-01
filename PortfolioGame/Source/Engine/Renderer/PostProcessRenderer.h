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

	// 後処理。3Dを描き終えたHDRの画像を、表示する描画先へ写す時に掛ける処理をまとめる。
	//   トーンマップ：露出を掛けてから、明るさを画面に収め（Hableの曲線）、sRGBへ直す。MSAAの画像は、標本ごとにトーンマップしてから平均する。
	//   画面全体へ掛ける効果（ScreenEffect。b11・t7・s4）：トーンマップと同じシェーダーの中で掛ける。
	//   FXAA（描画設定がFXAAの時）：トーンマップした後の画像の縁を見つけて、ぼかす（s3）。
	// どの画像からどこへ写すか（HDRの画像・描画先・深度）と、露出の値（b9。モデルの光の計算も読む）は Renderer が持ち、
	// Renderer::ResolveScene が Resolve を呼ぶ。Init／Dispose も Renderer が呼ぶ。
	class PostProcessRenderer {
	public:
		// シェーダー・サンプラー・効果の値（b11）を作る。トーンマップを作れなかった時だけfalse（MSAA・FXAA・効果の道具は、無くても描ける）。
		static bool Init();
		static void Dispose() noexcept;
		// トーンマップのシェーダーがあるか（無ければ、Rendererは写す先へ直接描く）。
		static bool IsAvailable() noexcept;
		// MSAAの画像用のトーンマップがあるか（無ければ、RendererはMSAAなしで描く）。
		static bool IsMultisampleAvailable() noexcept;

		// sourceを、destinationへ写す（トーンマップ → 画面全体の効果 → 描画設定がFXAAならFXAA）。
		// sourceOwnerは、sourceを持つHDRの画像（FXAAの時、トーンマップした後の画像を借りる）。露出（b9）は呼ぶ前に送っておく。
		// 描いた後は、t0を外す（シェーダー・ブレンド・深度は呼ぶ側が戻す）。
		static void Resolve(ID3D11ShaderResourceView* source, bool isMultisampled, HdrColorTarget* sourceOwner,
			ID3D11RenderTargetView* destination, ID3D11DepthStencilView* depth);

		// 画面全体へ掛ける効果を決める・消す。次の写す時から効く。値は0〜1へ丸める（数でない値は0）。
		static void SetScreenEffect(const ScreenEffect& effect) noexcept;
		static void ClearScreenEffect() noexcept;
		static const ScreenEffect& GetScreenEffect() noexcept;
		// 効果で重ねる画像（透明度つき。透明度の濃い所から順に現れる）。nullptrなら重ねない。PostProcessRendererが参照を持つ。
		static void SetScreenEffectTexture(ID3D11ShaderResourceView* texture) noexcept;
	};
} // namespace Engine
