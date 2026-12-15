//! @file ShadowMapRenderer.h
//! @brief 平行光源と場所ごとの明かりの影の地図（シャドウマップ）を描いて、シェーダーへ渡すShadowMapRenderer

#pragma once

#include <cstdint>

#include "../../Utility/CommonTypes.h"

namespace Engine {
	struct GraphicsSettingsData;

	//! 影（シャドウマップ）。光から見た距離だけを地図へ描いておき、ふつうの描画のシェーダーが、画素ごとに比べて影を付ける。
	//! @detail ふつうの描画のシェーダーは、画素ごとに光からの距離を地図と比べる。
	//! 平行光源の影（1枚。t1）と、場所ごとの明かりの影（明かり1つにつき1層の配列。t2）を持つ。
	//! 比べる時のサンプラー（s1）と影の値は、両方の影で共有する。
	//!
	//! どちらの影も、地図を2組持つ。「焼いた地図」は動かない物だけを描いた物で、配置・光の向き・範囲が変わるまで描き直さない。
	//! 「使う地図」はシェーダーが読む物で、焼いた地図を写した上へ、動く物（人物）だけを描き足す。人物が動くたびに
	//! 壁や床まで描き直さないための分け方。
	//!
	//! 描く時は、各物体のDrawは変えず、カメラの行列だけを光の行列へ差し替える（Renderer::BeginLightView）。
	//! 何を描くか（どの物を、どの明かりへ）は、呼ぶ側（Game::RenderPreparation）が決める。
	//! Init／Dispose／ApplyGraphicsSettings は Renderer が呼ぶ。
	class ShadowMapRenderer {
	public:
		//  地図・影の値・比べるサンプラー（s1）・焼いた地図を戻す道具を作る。
		//! @retval true  全部作れた
		//! @retval false デバイスが無い・どれかを作れなかった（理由はログへ出す）
		static bool Init();
		//  作った物を全部手放す。
		static void Dispose() noexcept;
		//  描画設定の地図の大きさが変わっていれば、地図を作り直す。
		//! @param [in] data 新しい描画設定
		static void ApplyGraphicsSettings(const GraphicsSettingsData& data);

		//  影の有無と濃さを決める。
		//! @param [in] enabled  影を付けるか
		//! @param [in] strength 影の濃さ（0〜1。1で、影の中は環境光だけになる）。範囲の外は収める
		static void SetShadowSettings(bool enabled, float strength) noexcept;
		//  影を付けるかを返す。
		//! @retval true  影を付ける
		//! @retval false 影を付けない
		static bool IsShadowEnabled() noexcept;
		//  影の濃さを返す。
		//! @return 影の濃さ（0〜1）
		static float GetShadowStrength() noexcept;

		//--------------------------------------------------------------
		//! @name 平行光源の影
		//! @detail 描き足す前に、前のフレームで動く物を描いた所だけを焼いた地図から戻す（地図全体を写すと重いので、四角い範囲だけ戻す）。
		//! 1フレームの流れ：
		//! @code{.unparsed}
		//! PrepareShadowPass → （古ければ）BeginStaticShadowPass → 動かない物を描く → EndShadowPass →
		//!   BeginMovingShadowPass → 動く物を描く → EndShadowPass → FinishShadowPass → ふつうの描画（Renderer::Begin以降）。
		//! @endcode
		//--------------------------------------------------------------
		//!@{

		//  平行光源の影の地図の一辺を返す。
		//! @return 地図の一辺（画素）。描画設定（GraphicsSettings）の値で作る
		static uint32_t GetShadowMapSize() noexcept;
		//  影を落とす範囲（中心と半径の球）と今の光の向きから、地図の見え方（平行投影）を決める。
		//! @param [in] center 影を落とす範囲の球の中心（ワールド）
		//! @param [in] radius 影を落とす範囲の球の半径
		//! @retval true  見え方を決めた
		//! @retval false 影を付けられない（影が無効・光が無効・作れていない）。影なしで描かれる
		static bool PrepareShadowPass(const Vector3& center, float radius);
		//  焼いた地図が古いかを返す。
		//! @retval true  古い（まだ焼いていない・見え方が変わった・動かない物の配置が変わった・地図を作り直した）
		//! @retval false 焼き直さなくてよい
		static bool NeedsStaticShadowBake() noexcept;
		//  焼いた地図を消して、動かない物を描き始める。
		//! @retval true  描き始めた。呼ぶ側が動かない物を描いてから EndShadowPass を呼ぶ
		//! @retval false PrepareShadowPass で見え方を決めていない
		static bool BeginStaticShadowPass();
		//! 動く物が居る球（ワールドの中心と半径）。
		struct ShadowCaster {
			Vector3 Center;			//!< 球の中心（ワールド）
			float Radius = 0.0f;	//!< 球の半径
		};
		//  前のフレームで動く物を描いた所を焼いた地図から戻し、今のフレームの動く物を描き始める。
		//! @param [in] casters 動く物が居る球の並び
		//! @param [in] count   casters の数
		//! @retval true  描き始めた。呼ぶ側が動く物を描いてから EndShadowPass を呼ぶ
		//! @retval false 描く物が無い（count が 0・地図の外）・まだ焼いていない・見え方を決めていない。戻す所があれば戻すだけ行う
		static bool BeginMovingShadowPass(const ShadowCaster* casters, uint32_t count);
		//  影の地図へ描くのを終え、カメラの行列と描画先を戻す。
		static void EndShadowPass();
		//  影の描き込みを終えて、ふつうの描画のシェーダーが地図を読めるようにする。
		static void FinishShadowPass();

		//!@}

		//--------------------------------------------------------------
		//! @name 場所ごとの明かりの影（明かり1つにつき1層）
		//! @detail 1フレームの流れ：BeginLocalShadowPass(番号, 種類, …) → 影を落とす物を描く → EndLocalShadowPass を、
		//! 描き直す明かりの数だけ繰り返す。
		//--------------------------------------------------------------
		//!@{

		//! 明かりごとの影の地図の層の数（影を落とせる明かりの数）。
		static constexpr uint32_t MaxLocalShadows = 32;
		//  明かりごとの影の地図の一辺を返す。
		//! @return 地図の一辺（画素）。描画設定（GraphicsSettings）の値で作る
		static uint32_t GetLocalShadowMapSize() noexcept;
		//! 明かりごとの影の地図へ描く種類。
		enum class LocalShadowPass {
			Static,		//!< 動かない物を、焼いた地図へ描く（消してから描く。終わると、使う地図へ写す）
			Moving,		//!< 焼いた地図を使う地図へ写してから、その上へ動く物を描き足す
		};
		//  影の地図の番号（層）を1つ借りる。
		//! @return 借りた番号。空きが無ければ-1（その明かりは影を落とさない）
		static int AcquireLocalShadowSlot() noexcept;
		//  借りた影の地図の番号（層）を返す。
		//! @param [in] slot 返す番号。範囲の外なら何もしない
		static void ReleaseLocalShadowSlot(int slot) noexcept;
		//  番号slotの層へ、明かりから見た行列で描き始める。
		//! @param [in] slot       描く層の番号（AcquireLocalShadowSlot で借りた物）
		//! @param [in] pass       描く種類
		//! @param [in] view       明かりから見たビュー行列
		//! @param [in] projection 明かりから見た射影行列
		//! @retval true  描き始めた。呼ぶ側が影を落とす物を描いてから EndLocalShadowPass を呼ぶ
		//! @retval false 始められない（番号が範囲の外・その層の地図が無い）
		static bool BeginLocalShadowPass(int slot, LocalShadowPass pass, const Matrix4x4& view, const Matrix4x4& projection);
		//  明かりごとの影の地図へ描くのを終え、カメラの行列と描画先を戻す。
		static void EndLocalShadowPass();
		//  番号slotの使う地図を、焼いた地図（動かない物だけ）へ戻す。
		//! @param [in] slot 戻す層の番号
		static void RestoreLocalShadow(int slot);
		//  明かりごとの影の地図（t2）と比べるサンプラー（s1）を、シェーダーへ付ける。
		static void BindLocalShadowMaps();

		//!@}

		//  シェーダーに読ませる影の地図を、「焼いた地図」（動かない物だけ）にする。
		//! @param [in] staticOnly true で「焼いた地図」、false で「使う地図」（動く物を描き足した物）へ戻す
		static void SetStaticShadowMapsOnly(bool staticOnly);
	};
} // namespace Engine
