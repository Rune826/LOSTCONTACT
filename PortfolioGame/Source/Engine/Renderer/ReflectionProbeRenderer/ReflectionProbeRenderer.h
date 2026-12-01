#pragma once

#include <array>
#include <cstdint>
#include <d3d11.h>
#include <wrl/client.h>

#include "../../Utility/CommonTypes.h"

namespace Engine {
	// 反射のプローブ（IBL：周りの景色を写した画像を、環境光と映り込みに使う）を撮り、シェーダーへ渡す。
	//
	// 1 つのプローブは、置いた位置から 6 方向（キューブマップ）を、ふつうの光の計算で描いて撮る。撮るのは動かない物だけ
	// （人物は映らない）。撮った画像は、粗さごとにぼかして（GGX の分布で混ぜて）、縮小画像の段（ミップ）へ入れる。
	// 一番ぼけた段は、面の向きから来る環境光（拡散）にも使う。全部のプローブを 1 つのキューブマップの配列（t6）に入れ、
	// 位置・箱の大きさ・明るさを b10 で渡す。シェーダーは、画素がどの箱の中かで重みを付けて混ぜ、
	// 映り込みの向きは箱に合わせて直す（箱の壁に映った物が、正しい位置に見えるように）。
	//
	// 1 フレームの流れ（Game::Draw の UpdateReflectionProbes）：撮り直しが要るプローブを 1 つだけ選び、
	// BeginCaptureFace(番号, 面, 位置) → 動かない物を描く → EndCaptureFace を 6 回、FinishCapture(番号) でぼかす。
	// 最後に SetProbes で、今の全部のプローブを渡す（撮っていない番号は渡さない）。
	class ReflectionProbeRenderer {
	public:
		static constexpr uint32_t MaxProbes = 16;
		// 1 つのプローブの値。HLSL の ProbeBuffer（b10）の要素と同じ並び。
		struct ProbeData {
			Vector4 CenterIntensity;	// xyz: 撮った位置（箱の中心）、w: 明るさの倍率
			Vector4 ExtentsBlend;		// xyz: 箱の半分の大きさ、w: 箱の縁で、隣のプローブ（または上下 2 色の環境光）へ混ぜていく幅
			Vector4 Params;				// x: 配列の中の番号（キューブ単位）
		};

		// 描画設定の大きさで画像を作る。作れなかった時は false（IBL なしで描く）。
		static bool Init();
		static void Dispose() noexcept;
		// 描画設定（大きさ・入り切り）が変わっていれば作り直す。作り直した時は true（撮り直しが要る）。
		static bool ApplyGraphicsSettings();
		static bool IsAvailable() noexcept { return s_isAvailable; }
		static uint32_t GetSize() noexcept { return s_size; }
		// 画像を作り直すたびに増える。撮った時の値と違えば、撮り直しが要る。
		static uint32_t GetGeneration() noexcept { return s_generation; }

		// 配列の番号を 1 つ借りる・返す。空きが無ければ -1。
		static int AcquireSlot() noexcept;
		static void ReleaseSlot(int slot) noexcept;

		// 番号 slot のプローブの、面 face（0〜5：+X −X +Y −Y +Z −Z）を、位置 position から撮り始める。
		// 撮っている間は IBL を使わない（上下 2 色の環境光で描く）。Renderer::IsProbeCapture() が true になる。
		static bool BeginCaptureFace(uint32_t face, const Vector3& position);
		static void EndCaptureFace();
		// 撮った 6 面をぼかして、配列の番号 slot へ入れる。
		static void FinishCapture(int slot);

		// 今のプローブを渡す（b10 と t6）。count が 0 なら IBL なし（上下 2 色の環境光だけ）。
		static void SetProbes(const ProbeData* probes, uint32_t count);

	private:
		static bool CreateResources(uint32_t size);
		static bool CreateShaders();
		static void BindForShading();
		static void UnbindForWriting();

		static bool s_isAvailable;
		static uint32_t s_size;
		static uint32_t s_mipCount;
		static std::array<bool, MaxProbes> s_slotUsed;
		static uint32_t s_appliedGraphicsVersion;
		static uint32_t s_generation;
		// 撮る時の描画先（1 つ分のキューブマップ。縮小画像は GenerateMips で作る）と深度。
		static Microsoft::WRL::ComPtr<ID3D11Texture2D> s_captureTexture;
		static std::array<Microsoft::WRL::ComPtr<ID3D11RenderTargetView>, 6> s_captureFaceViews;
		static Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> s_captureResourceView;
		static Microsoft::WRL::ComPtr<ID3D11DepthStencilView> s_captureDepthView;
		// ぼかした全部のプローブ（キューブマップの配列。粗さごとに縮小画像の段へ入る）。
		static Microsoft::WRL::ComPtr<ID3D11Texture2D> s_probeTexture;
		static Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> s_probeResourceView;
		// ぼかす道具（画面全体の三角形のシェーダー・定数・サンプラー）と、シェーダーへ渡す値（b10）とサンプラー（s2）。
		static Microsoft::WRL::ComPtr<ID3D11VertexShader> s_prefilterVertexShader;
		static Microsoft::WRL::ComPtr<ID3D11PixelShader> s_prefilterPixelShader;
		static Microsoft::WRL::ComPtr<ID3D11Buffer> s_prefilterBuffer;
		static Microsoft::WRL::ComPtr<ID3D11Buffer> s_probeBuffer;
		static Microsoft::WRL::ComPtr<ID3D11SamplerState> s_sampler;
		// 撮る前のカメラの行列（撮り終えたら戻す）。
		static Matrix4x4 s_savedView;
		static Matrix4x4 s_savedProjection;
		static bool s_isCapturing;
	};
} // namespace Engine
