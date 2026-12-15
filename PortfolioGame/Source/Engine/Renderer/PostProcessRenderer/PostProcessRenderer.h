//! @file PostProcessRenderer.h
//! @brief 3Dを描き終えたHDRの画像を、表示する描画先へ写す時の後処理（ブルーム・トーンマップ・画面効果・FXAA）

#pragma once

#include <d3d11.h>

namespace Engine {
	struct HdrColorTarget;

	//! 画面全体へ掛ける効果（体力が減った時の、画面の端の血と赤みなど）。値はどれも0で「何もしない」。
	//! @detail PostProcessRenderer が、トーンマップと同じシェーダーの中で、明るさを画面に収めた後・sRGBへ直す前に掛ける。
	//! 別のパスにしないのは、色あせに元の絵が要る（もう1枚の画像が要る）のと、
	//! MSAA・FXAA・エディタのシーン窓のどれでも同じ1か所で効かせるため。
	//! 何を・いつ・どのくらい出すかは、ゲーム側が毎フレーム決めて渡す（Engineは体力を知らない）。
	struct ScreenEffect {
		float Damage = 0.0f;			//!< 0〜1。縁の赤みと血が、どこまで内側へ広がるか
		float Flash = 0.0f;				//!< 0〜1。瞬間的な赤い光（撃たれた瞬間）
		float Desaturation = 0.0f;		//!< 0〜1。Damageが1の時に、全体の色をどこまで抜くか
		float Pulse = 0.0f;				//!< 0〜1。縁の赤みを、この瞬間だけ濃くする度合い（鼓動）
		float Fade = 0.0f;				//!< 0〜1。全体を暗い赤へ沈める度合い（倒れた時）
		float EdgeWidth = 0.6f;			//!< 縁の赤みの、ぼかす幅（画面の中央から縁までを1として）
		float EdgeStrength = 1.0f;		//!< 0〜1。縁の赤みの濃さ
		//! 0〜1。Damageが1の時に、縁の赤みが中央へどこまで寄るか（0なら縁だけ、1なら中央の近くまで）
		float EdgeReach = 0.4f;
		float Tint = 0.0f;				//!< 0〜1。Damageが1の時に、画面全体をどこまで赤へ寄せるか
		float OverlayWeight = 1.0f;		//!< 0〜1。重ねる画像（血しぶき）の濃さ
		//! 0〜1。Damageが1の時に、重ねる画像のどこまで（透明度の薄い所まで）を出すか
		float OverlaySpread = 1.0f;
		float DirectionStrength = 0.0f;	//!< 0〜1。Directionの側の縁を濃くする度合い（撃たれた向き）
		float DirectionX = 0.0f;		//!< 画面の上での向きのX（右が+X、下が+Y。長さ1）
		float DirectionY = 0.0f;		//!< 画面の上での向きのY（右が+X、下が+Y。長さ1）
		//! 効果を掛けるかを返す。
		//! @retval true  Damage・Flash・Fadeのどれかが0より大きい
		//! @retval false 何も掛けない
		bool IsActive() const noexcept { return Damage > 0.0f || Flash > 0.0f || Fade > 0.0f; }
	};

	//! 光のにじみ（ブルーム）の調整値。
	//! @detail カメラ（CameraController）が毎フレーム渡す（露出と同じ。数値の正本はカメラの調整値）。
	//! 使うかどうかは描画設定（GraphicsSettingsData::BloomEnabled）で決める。
	//!
	//! 初期値は、ステージと小物の部屋（`--kitpreview`）を撮り比べて決めた（2026-12-07）。このゲームは暗く、壁は 0.1 前後、
	//! 照らされた床・小物の小さな灯り・発光する線が 0.3〜1 ほど（露出を掛けた後）。
	//! 初めはしきい値 0.3・強さ 2・広がり 0.6 だったが、照らされた床や赤い塗装の反射まで大きくにじみ、
	//! 目が疲れた（利用者が遊んで気づいた）。
	//! しきい値を 0.6 へ上げ、強さを 0.7、広がりを 0.35 へ下げた
	//! （配管の台の前で、にじみが足す明るさは約 8 割減。小さな灯りには、かすかに残る）。
	//! しきい値を 1 以上にすると、小さな灯り（発光の色は 1 まで）がにじまなくなる。
	struct BloomParameters {
		float Intensity = 0.7f;		//!< にじんだ光を足す強さ（0で足さない）
		//! にじみ始める明るさ（露出を掛けた後のリニアの値。トーンマップの後の画面では、sRGB でおよそ 125）
		float Threshold = 0.6f;
		//! 0〜1。しきい値の前後を、どれだけなめらかにつなぐか（しきい値に対する割合。0なら、超えた分だけ急に出る）
		float Softness = 0.5f;
		//! 0〜1。どこまで遠くへにじむか（大きいほど、縮小した深い段の、広くぼけた光の割合が増える）
		float Scatter = 0.35f;
	};

	//! 後処理。3Dを描き終えたHDRの画像を、表示する描画先へ写す時に掛ける処理をまとめる。
	//! @detail 掛ける処理：
	//! @code{.unparsed}
	//!   光のにじみ（ブルーム。描画設定で入の時）：明るい所だけを取り出して縮小を重ね、拡大しながら混ぜてぼかす（後処理の値・t9・s4）。
	//!     トーンマップの前のHDRの値へ足すので、MSAA・FXAAのどちらでも同じに掛かる。
	//!     しきい値と足す強さは、画面全体へ掛ける効果と同じ「後処理の値」で渡す。
	//!   後処理の値（露出・効果・ブルーム）は、パス用の箱（ShaderSlots.hlsli の CB_SLOT_PASS）へ、Resolve が描く直前に付ける。
	//!   トーンマップ：露出を掛けてから、明るさを画面に収め（Hableの曲線）、sRGBへ直す。MSAAの画像は、標本ごとにトーンマップしてから平均する。
	//!   画面全体へ掛ける効果（ScreenEffect。後処理の値・t7・s4）：トーンマップと同じシェーダーの中で掛ける。
	//!   FXAA（描画設定がFXAAの時）：トーンマップした後の画像の縁を見つけて、ぼかす（s3）。
	//! @endcode
	//! どの画像からどこへ写すか（HDRの画像・描画先・深度）と、露出の値（Renderer::GetExposure）は Renderer が持ち、
	//! Renderer::ResolveScene が Resolve を呼ぶ。Init／Dispose も Renderer が呼ぶ。
	class PostProcessRenderer {
	public:
		//  シェーダー・サンプラー・後処理の値を作る。
		//! @retval true  作れた（MSAA・FXAA・効果・ブルームの道具は、作れなくても true）
		//! @retval false デバイスが無い・後処理の値かトーンマップを作れなかった
		static bool Init();
		//  作った物を手放し、効果・ブルームの調整値・明るさを初めの値へ戻す。
		static void Dispose() noexcept;
		//  トーンマップのシェーダーがあるかを返す。
		//! @retval true  ある
		//! @retval false 無い（Rendererは写す先へ直接描く）
		static bool IsAvailable() noexcept;
		//  MSAAの画像用のトーンマップがあるかを返す。
		//! @retval true  ある
		//! @retval false 無い（RendererはMSAAなしで描く）
		static bool IsMultisampleAvailable() noexcept;

		//  sourceを、destinationへ写す（ブルーム → トーンマップ → 画面全体の効果 → 描画設定がFXAAならFXAA）。
		//! @param [in]     source         写す元のHDRの画像
		//! @param [in]     isMultisampled sourceがMSAAの画像（標本が複数）か
		//! @param [in,out] sourceOwner    sourceを持つHDRの画像（FXAAの時はトーンマップした後の画像を、ブルームの時は縮小した段を借りる）。
		//! nullptrならブルームとFXAAを掛けない
		//! @param [in]     destination    写す先（sourceと同じ大きさ）
		//! @param [in]     depth          写す先と一緒に付ける深度
		static void Resolve(ID3D11ShaderResourceView* source, bool isMultisampled, HdrColorTarget* sourceOwner,
			ID3D11RenderTargetView* destination, ID3D11DepthStencilView* depth);

		//  画面全体へ掛ける効果を決める。
		//! @param [in] effect 掛ける効果。値は0〜1へ丸める（数でない値は0）
		static void SetScreenEffect(const ScreenEffect& effect) noexcept;
		//  画面全体へ掛ける効果を消す。
		static void ClearScreenEffect() noexcept;
		//  画面全体へ掛ける効果を返す。
		//! @return 今の効果（丸めた後の値）
		static const ScreenEffect& GetScreenEffect() noexcept;
		//  効果で重ねる画像を決める。
		//! @param [in] texture 重ねる画像（透明度つき。透明度の濃い所から順に現れる）。nullptrなら重ねない
		static void SetScreenEffectTexture(ID3D11ShaderResourceView* texture) noexcept;

		//  ブルームの調整値を、使える範囲に収めて設定する。
		//! @param [in] parameters 設定する調整値。範囲の外の値は収める（数でない値は、初期値）
		static void SetBloomParameters(const BloomParameters& parameters) noexcept;
		//  ブルームの調整値を返す。
		//! @return ブルームの調整値
		static const BloomParameters& GetBloomParameters() noexcept;
		//  ブルームのシェーダーを用意できたかを返す。
		//! @retval true  用意できた
		//! @retval false できなかった（描画設定が入でもにじませない）
		static bool IsBloomAvailable() noexcept;

		static constexpr float MinimumBrightness = 0.5f;	//!< 遊ぶ人が決める明るさの最小
		static constexpr float MaximumBrightness = 2.0f;	//!< 遊ぶ人が決める明るさの最大
		//  遊ぶ人が決める明るさを設定する。
		//! @param [in] brightness 明るさ。1なら何もしない。範囲の外は収める（数でない値は1）
		static void SetBrightness(float brightness) noexcept;
		//  遊ぶ人が決める明るさを返す。
		//! @return 明るさ（1なら何もしない）
		static float GetBrightness() noexcept;
	};
} // namespace Engine
