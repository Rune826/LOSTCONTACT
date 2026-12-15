//! @file ReflectionProbeRenderer.h
//! @brief 反射のプローブ（IBL）を撮ってぼかし、シェーダーへ渡すReflectionProbeRenderer

#pragma once

#include <array>
#include <cstdint>
#include <d3d11.h>
#include <wrl/client.h>

#include "../../Utility/CommonTypes.h"

namespace Engine {
	//! 反射のプローブ（IBL：周りの景色を写した画像を、環境光と映り込みに使う）を撮り、シェーダーへ渡す。
	//! @detail 1 つのプローブは、置いた位置から 6 方向（キューブマップ）を、ふつうの光の計算で描いて撮る。撮るのは動かない物だけ
	//! （人物は映らない）。撮った画像は、粗さごとにぼかして（GGX の分布で混ぜて）、縮小画像の段（ミップ）へ入れる。
	//! 一番ぼけた段は、面の向きから来る環境光（拡散）にも使う。全部のプローブを 1 つのキューブマップの配列（t6）に入れ、
	//! 位置・箱の大きさ・明るさをプローブの定数バッファ（ShaderSlot::Probe）で渡す。シェーダーは、画素がどの箱の中かで重みを付けて混ぜ、
	//! 映り込みの向きは箱に合わせて直す（箱の壁に映った物が、正しい位置に見えるように）。
	//!
	//! 1 フレームの流れ（Game::Draw の UpdateReflectionProbes）：撮り直しが要るプローブを 1 つだけ選び、
	//! BeginCaptureFace(面, 位置) → 動かない物を描く → EndCaptureFace を 6 回、FinishCapture(番号) でぼかす。
	//! 最後に SetProbes で、今の全部のプローブを渡す（撮っていない番号は渡さない）。
	class ReflectionProbeRenderer {
	public:
		//! 持てるプローブの数（キューブマップの配列の大きさ）。
		static constexpr uint32_t MaxProbes = 16;
		//! 1 つのプローブの値。HLSL の ProbeBuffer の要素と同じ並び。
		struct ProbeData {
			Vector4 CenterIntensity;	//!< xyz: 撮った位置（箱の中心）、w: 明るさの倍率
			//! xyz: 箱の半分の大きさ、w: 箱の縁で、隣のプローブ（または上下 2 色の環境光）へ混ぜていく幅
			Vector4 ExtentsBlend;
			Vector4 Params;				//!< x: 配列の中の番号（キューブ単位）
		};

		//  描画設定の大きさで画像を作る。
		//! @retval true  道具を作れた（画像を作れなかった時・描画設定でプローブが切ってある時も true。IsAvailable で分かる）
		//! @retval false デバイスが無い・道具を作れなかった（IBL なしで描く）
		static bool Init();
		//  画像・シェーダー・定数バッファ・サンプラーを手放す。
		static void Dispose() noexcept;
		//  描画設定（大きさ・入り切り）が変わっていれば作り直す。
		//! @retval true  作り直した（撮り直しが要る）
		//! @retval false 変わっていない・デバイスが無い
		static bool ApplyGraphicsSettings();
		//! プローブを使える（画像を作れた）かを返す。
		//! @retval true  使える
		//! @retval false 作れなかった・描画設定で切ってある
		static bool IsAvailable() noexcept { return s_isAvailable; }
		//! 撮る画像の一辺を返す。
		//! @return 撮る画像の一辺（画素）。使えない時は0
		static uint32_t GetSize() noexcept { return s_size; }
		//! 画像を作り直した回数を返す。
		//! @detail 画像を作り直すたびに増える。撮った時の値と違えば、撮り直しが要る。
		//! @return 画像を作り直した回数
		static uint32_t GetGeneration() noexcept { return s_generation; }

		//  配列の番号を 1 つ借りる。
		//! @return 借りた番号。空きが無ければ -1
		static int AcquireSlot() noexcept;
		//  借りた配列の番号を返す。
		//! @param [in] slot 返す番号。範囲の外なら何もしない
		static void ReleaseSlot(int slot) noexcept;

		//  面 face を、位置 position から撮り始める。
		//! @param [in] face     撮る面（0〜5：+X −X +Y −Y +Z −Z）
		//! @param [in] position 撮る位置
		//! @retval true  撮り始めた。呼ぶ側が動かない物を描いてから EndCaptureFace を呼ぶ
		//! @retval false 撮れない（使えない・面の番号が範囲の外・撮っている途中）
		static bool BeginCaptureFace(uint32_t face, const Vector3& position);
		//  撮り終えて、カメラの行列と描画先を戻す。
		static void EndCaptureFace();
		//  撮った 6 面をぼかして、配列の番号 slot へ入れる。
		//! @param [in] slot 入れる配列の番号（AcquireSlot で借りた物）
		static void FinishCapture(int slot);

		//  今のプローブを、プローブの定数バッファと t6 で渡す。
		//! @param [in] probes 渡すプローブの値の並び
		//! @param [in] count  probes の数。0 なら IBL なし（上下 2 色の環境光だけ）。MaxProbes より多い分は渡さない
		static void SetProbes(const ProbeData* probes, uint32_t count);

	private:
		//  一辺 size の、撮る画像・深度・ぼかしたプローブの配列を作る。
		//! @param [in] size 撮る画像の一辺（画素）
		//! @retval true  作れた
		//! @retval false 作れなかった
		static bool CreateResources(uint32_t size);
		//  撮った画像をぼかすシェーダーを作る。
		//! @retval true  作れた
		//! @retval false 作れなかった
		static bool CreateShaders();
		//  プローブの定数バッファ・配列・サンプラーを、光の計算のシェーダーへ付ける。
		static void BindForShading();
		//  プローブの配列を、読む物から外す（書く前に呼ぶ）。
		static void UnbindForWriting();

		static bool s_isAvailable;						//!< プローブを使えるか
		static uint32_t s_size;							//!< 撮る画像の一辺（画素）。使えない時は0
		static uint32_t s_mipCount;						//!< ぼかしたプローブの、縮小画像の段の数
		static std::array<bool, MaxProbes> s_slotUsed;	//!< 配列の番号ごとの、借りられているか
		static uint32_t s_appliedGraphicsVersion;		//!< 最後に当てた描画設定の版
		static uint32_t s_generation;					//!< 画像を作り直した回数
		//! 撮る時の描画先（1 つ分のキューブマップ。縮小画像は GenerateMips で作る）。
		static Microsoft::WRL::ComPtr<ID3D11Texture2D> s_captureTexture;
		//! 撮る時の描画先の、面ごとのビュー。
		static std::array<Microsoft::WRL::ComPtr<ID3D11RenderTargetView>, 6> s_captureFaceViews;
		//! 撮った画像を、ぼかす時に読むビュー。
		static Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> s_captureResourceView;
		//! 撮る時の深度。
		static Microsoft::WRL::ComPtr<ID3D11DepthStencilView> s_captureDepthView;
		//! ぼかした全部のプローブ（キューブマップの配列。粗さごとに縮小画像の段へ入る）。
		static Microsoft::WRL::ComPtr<ID3D11Texture2D> s_probeTexture;
		//! ぼかした全部のプローブを、光の計算のシェーダーが読むビュー（t6）。
		static Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> s_probeResourceView;
		//! ぼかす道具：画面全体の三角形の頂点シェーダー。
		static Microsoft::WRL::ComPtr<ID3D11VertexShader> s_prefilterVertexShader;
		//! ぼかす道具：ピクセルシェーダー。
		static Microsoft::WRL::ComPtr<ID3D11PixelShader> s_prefilterPixelShader;
		//! ぼかす道具：シェーダーの値の定数バッファ。
		static Microsoft::WRL::ComPtr<ID3D11Buffer> s_prefilterBuffer;
		//! 光の計算のシェーダーへ渡すプローブの値の定数バッファ（ShaderSlot::Probe）。
		static Microsoft::WRL::ComPtr<ID3D11Buffer> s_probeBuffer;
		//! プローブを読むサンプラー（s2。ぼかす時にも使う）。
		static Microsoft::WRL::ComPtr<ID3D11SamplerState> s_sampler;
		//! 撮る前のカメラのビュー行列（撮り終えたら戻す）。
		static Matrix4x4 s_savedView;
		//! 撮る前のカメラの射影行列（撮り終えたら戻す）。
		static Matrix4x4 s_savedProjection;
		static bool s_isCapturing;						//!< 面を撮っている途中か
	};
} // namespace Engine
