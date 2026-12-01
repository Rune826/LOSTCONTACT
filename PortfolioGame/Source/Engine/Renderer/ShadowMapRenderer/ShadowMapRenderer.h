#pragma once

#include <cstdint>

#include "../../Utility/CommonTypes.h"

namespace Engine {
	struct GraphicsSettingsData;

	// 影（シャドウマップ）。光から見た距離だけを地図へ描いておき、ふつうの描画のシェーダーが、画素ごとに光からの距離を
	// 地図と比べて影を付ける。平行光源の影（1枚。t1）と、場所ごとの明かりの影（明かり1つにつき1層の配列。t2）を持つ。
	// 比べる時のサンプラー（s1）と影の値（b6）は、両方の影で共有する。
	//
	// どちらの影も、地図を2組持つ。「焼いた地図」は動かない物だけを描いた物で、配置・光の向き・範囲が変わるまで描き直さない。
	// 「使う地図」はシェーダーが読む物で、焼いた地図を写した上へ、動く物（人物）だけを描き足す。人物が動くたびに
	// 壁や床まで描き直さないための分け方。
	//
	// 描く時は、各物体のDrawは変えず、カメラの行列だけを光の行列へ差し替える（Renderer::BeginLightView）。
	// 何を描くか（どの物を、どの明かりへ）は、呼ぶ側（Game::RenderPreparation）が決める。
	// Init／Dispose／ApplyGraphicsSettings は Renderer が呼ぶ。
	class ShadowMapRenderer {
	public:
		// 地図・影の値（b6）・比べるサンプラー（s1）・焼いた地図を戻す道具を作る。作れなかった時はfalse（理由はログへ出す）。
		static bool Init();
		static void Dispose() noexcept;
		// 描画設定の地図の大きさが変わっていれば、地図を作り直す（Renderer::ApplyGraphicsSettingsから呼ぶ）。
		static void ApplyGraphicsSettings(const GraphicsSettingsData& data);

		// 影の有無と濃さ（0〜1。1で、影の中は環境光だけになる）。
		static void SetShadowSettings(bool enabled, float strength) noexcept;
		static bool IsShadowEnabled() noexcept;
		static float GetShadowStrength() noexcept;

		// --- 平行光源の影 ---
		// 描き足す前に、前のフレームで動く物を描いた所だけを焼いた地図から戻す（地図全体を写すと重いので、四角い範囲だけ戻す）。
		// 1フレームの流れ：PrepareShadowPass → （古ければ）BeginStaticShadowPass → 動かない物を描く → EndShadowPass →
		//   BeginMovingShadowPass → 動く物を描く → EndShadowPass → FinishShadowPass → ふつうの描画（Renderer::Begin以降）。
		// 地図の一辺（画素）。描画設定（GraphicsSettings）の値で作る。
		static uint32_t GetShadowMapSize() noexcept;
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

		// --- 場所ごとの明かりの影（明かり1つにつき1層） ---
		// 1フレームの流れ：BeginLocalShadowPass(番号, 種類) → 影を落とす物を描く → EndLocalShadowPass を、描き直す明かりの数だけ繰り返す。
		static constexpr uint32_t MaxLocalShadows = 32;
		// 地図の一辺（画素）。描画設定（GraphicsSettings）の値で作る。
		static uint32_t GetLocalShadowMapSize() noexcept;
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
		// 明かりごとの影の地図（t2）と比べるサンプラー（s1）を、シェーダーへ付ける（Renderer::SetLocalLightsから呼ぶ）。
		static void BindLocalShadowMaps();

		// シェーダーに読ませる影の地図を、「焼いた地図」（動かない物だけ）にする。falseで「使う地図」（動く物を描き足した物）へ戻す。
		// 反射のプローブを撮る間だけtrueにする。撮るのは動かない物だけなので、使う地図を読むと、写っていない人物の影だけが
		// 床や壁に残った景色が撮られ、撮り直すまで映り込みに残る。平行光源（t1）と明かりごと（t2）の両方を切り替える。
		static void SetStaticShadowMapsOnly(bool staticOnly);
	};
} // namespace Engine
