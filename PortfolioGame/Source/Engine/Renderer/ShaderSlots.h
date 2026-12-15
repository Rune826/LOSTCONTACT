//! @file ShaderSlots.h
//! @brief 定数バッファの番号（HLSLと共通の番号表）をC++から使うための定数とマクロ

#pragma once

#include <cstdint>

// 定数バッファの番号表は、HLSL と同じファイル（Shaders/Builtin/ShaderSlots.hlsli）を読む。番号はそちらだけで決める。
#include "../../../Shaders/Builtin/ShaderSlots.hlsli"

namespace Engine::ShaderSlot {
	// C++ から付ける時の番号（PSSetConstantBuffers などへ渡す）。意味は ShaderSlots.hlsli を見る。
	//! 物ごとの値（ワールド行列・届く明かりの番号・補助光）の定数バッファの番号。
	inline constexpr std::uint32_t Object = CB_SLOT_OBJECT;
	//! 描く視点（ビュー・射影の行列、カメラの位置、環境光の遮蔽の使い方）の定数バッファの番号。
	inline constexpr std::uint32_t Camera = CB_SLOT_CAMERA;
	//! 材質の定数バッファの番号。
	inline constexpr std::uint32_t Material = CB_SLOT_MATERIAL;
	//! 平行光源の定数バッファの番号。
	inline constexpr std::uint32_t Light = CB_SLOT_LIGHT;
	//! 骨の行列（スキニング）の定数バッファの番号。
	inline constexpr std::uint32_t Bone = CB_SLOT_BONE;
	//! 平行光源の影の値の定数バッファの番号（ShadowMapRenderer）。
	inline constexpr std::uint32_t Shadow = CB_SLOT_SHADOW;
	//! 場所ごとの明かりの定数バッファの番号。
	inline constexpr std::uint32_t LocalLight = CB_SLOT_LOCAL_LIGHT;
	//! 反射のプローブの定数バッファの番号（ReflectionProbeRenderer）。
	inline constexpr std::uint32_t Probe = CB_SLOT_PROBE;
	//! パス用の箱の番号。
	//! @detail 使うパスは、描く直前に自分の箱を付ける。
	inline constexpr std::uint32_t Pass = CB_SLOT_PASS;
} // namespace Engine::ShaderSlot

//! 番号を文字列にする（HLSL_SLOT_STRINGの中身。マクロを展開させるために2段にしている）。
#define HLSL_SLOT_STRING_INNER(number) #number
//! 番号表のマクロを展開してから、その番号を文字列にする。
#define HLSL_SLOT_STRING(number) HLSL_SLOT_STRING_INNER(number)
//! 番号表の番号から、HLSLの `register(b番号)` の文字列を作る。
//! @detail C++ の文字列で書いたシェーダーで使う。文字列をつなげるだけなので、実行時の手間は無い。
//! @code{.unparsed}
//! "cbuffer PostProcessBuffer : " HLSL_CBUFFER_REGISTER(CB_SLOT_POST_PROCESS) " { ... }"
//! @endcode
#define HLSL_CBUFFER_REGISTER(number) "register(b" HLSL_SLOT_STRING(number) ")"
