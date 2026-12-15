//! @file AmbientOcclusionRenderer.h
//! @brief 環境光の遮蔽（SSAO）を計算して、光の計算のシェーダーへ渡すAmbientOcclusionRenderer

#pragma once

#include <cstdint>

namespace Engine {
	//! 環境光の遮蔽（SSAO：Screen-Space Ambient Occlusion）を計算し、環境光だけを暗くする。
	//! @detail 画面の奥行きから、角・継ぎ目・物の根元のような「周りを囲まれていて、環境光が届きにくい所」を見つけて、
	//! 環境光（上下 2 色と反射のプローブ）だけを暗くする。
	//! 平行光源・照明の光と自己発光は暗くしない（それらが届くかどうかは、影の地図が決める）。
	//!
	//! 1 つの視点を描く流れ（GameObjectManager::Draw）：
	//! @code{.unparsed}
	//!   BeginDepthPrepass → 不透明な物を、深度だけ描く（深度の下描き） → EndDepthPrepass（遮蔽を計算して、ぼかす）
	//!   → 不透明な物を、ふつうに描く（光の計算のシェーダーが、遮蔽の画像 t8 を読む） → EndOpaque（外す）
	//!   → 半透明の物（遮蔽は使わない。下描きに入っていないので、後ろの物の遮蔽を読んでしまうため）
	//! @endcode
	//!
	//! 本番の深度は、MSAA の時は 1 画素に複数の標本を持ち、シェーダーから読める形でもないので、下描きは別の深度
	//! （1 画素 1 標本）へ描く。画像は HdrColorTarget が持つ（ゲームの画面と、エディタのシーン窓のそれぞれに 1 組）。
	//!
	//! 計算のしかた：画素ごとに、深度からカメラ空間の位置と面の向き（隣の画素との差から）を出す。画面上の円の中を
	//! 渦巻きの順に何点か調べ、その点が「面より手前に張り出していて、近い」ほど遮られているとする
	//! （Scalable Ambient Obscurance 風）。点の並びは画素ごとに回す（同じ並びだと縞になる）。回す角度は画素の位置だけで
	//! 決めるので、時間でちらつかない。回した分のざらつきは、奥行きの近い画素だけを混ぜるぼかし（縦・横）でならす。
	class AmbientOcclusionRenderer {
	public:
		//! 見た目の調整値。
		struct Parameters {
			float Strength = 1.0f;		//!< 濃さ（0 で効果なし）
			float Radius = 40.0f;		//!< 調べる半径（ワールドの長さ）。これより遠い物は、遮る物として数えない
			float Power = 1.5f;			//!< 暗さの乗数（大きいほど、少し遮られた所は薄く、強く遮られた所は濃くなる）
			//! カメラからこれより遠い所は、だんだん薄くする（遠くは深度が粗く、ざらつくため）
			float FadeStart = 1200.0f;
			float FadeEnd = 1800.0f;	//!< これより遠い所は、遮蔽なし
		};

		//  シェーダーと定数バッファを作る。
		//! @retval true  作れた
		//! @retval false 作れなかった（遮蔽なしで描く）
		static bool Init();
		//  シェーダーと定数バッファを手放す。
		static void Dispose() noexcept;
		//! 遮蔽を使える（Initで作れた）かを返す。
		//! @retval true  使える
		//! @retval false 作れなかった・手放した後
		static bool IsAvailable() noexcept { return s_isAvailable; }

		//! 見た目の調整値を返す。
		//! @return 見た目の調整値
		static const Parameters& GetParameters() noexcept { return s_parameters; }
		//  見た目の調整値を、使える範囲に収めて設定する。
		//! @param [in] parameters 設定する調整値
		static void SetParameters(const Parameters& parameters) noexcept;
		//! 遮蔽の画像だけを見る（調整用）かを返す。
		//! @detail 入にすると、不透明な物が、光の計算の代わりに遮蔽の値（白：遮られていない）で描かれる。
		//! 起動引数 `--aoview` と、Debug のエディタの描画設定の窓で切り替える。
		//! @retval true  遮蔽の画像だけを見る
		//! @retval false ふつうに描く
		static bool IsDebugView() noexcept { return s_isDebugView; }
		//! 遮蔽の画像だけを見る（調整用）かを設定する。
		//! @param [in] enabled true で遮蔽の画像だけを見る
		static void SetDebugView(bool enabled) noexcept { s_isDebugView = enabled; }

		//  深度の下描きを始める。
		//! @retval true  始めた。呼ぶ側が不透明な物を描いてから EndDepthPrepass を呼ぶ
		//! @retval false 使わない（作れなかった・描画設定で切ってある・影の地図や反射のプローブを撮っている・カメラの視点で描いていない）
		static bool BeginDepthPrepass();
		//  下描きを終え、遮蔽を計算してぼかし、描画先を元へ戻して、光の計算のシェーダーへ渡す。
		static void EndDepthPrepass();
		//  不透明な物を描き終えた時に、遮蔽の画像を外す。
		static void EndOpaque();

	private:
		//  遮蔽を計算するシェーダーと、ぼかすシェーダーを作る。
		//! @retval true  作れた
		//! @retval false 作れなかった
		static bool CreateShaders();
		//  光の計算のシェーダーへ、遮蔽の使い方を渡す。
		//! @param [in] enabled 遮蔽の画像を使うか
		static void UploadLitConstants(bool enabled);

		static bool s_isAvailable;			//!< 遮蔽を使えるか（Initで作れたか）
		static bool s_isBoundForShading;	//!< 遮蔽の画像を、光の計算のシェーダーへ付けているか
		static bool s_isDebugView;			//!< 遮蔽の画像だけを見るか（調整用）
		static Parameters s_parameters;		//!< 見た目の調整値
	};
} // namespace Engine
