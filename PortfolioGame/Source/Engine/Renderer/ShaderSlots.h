#pragma once

#include <cstdint>

// 定数バッファの番号表は、HLSL と同じファイル（Shaders/Builtin/ShaderSlots.hlsli）を読む。番号はそちらだけで決める。
#include "../../../Shaders/Builtin/ShaderSlots.hlsli"

namespace Engine::ShaderSlot {
	// C++ から付ける時の番号（PSSetConstantBuffers などへ渡す）。意味は ShaderSlots.hlsli を見る。
	inline constexpr std::uint32_t World = CB_SLOT_WORLD;
	inline constexpr std::uint32_t View = CB_SLOT_VIEW;
	inline constexpr std::uint32_t Projection = CB_SLOT_PROJECTION;
	inline constexpr std::uint32_t Material = CB_SLOT_MATERIAL;
	inline constexpr std::uint32_t Light = CB_SLOT_LIGHT;
	inline constexpr std::uint32_t Bone = CB_SLOT_BONE;
	inline constexpr std::uint32_t Shadow = CB_SLOT_SHADOW;
	inline constexpr std::uint32_t LocalLight = CB_SLOT_LOCAL_LIGHT;
	inline constexpr std::uint32_t ObjectLight = CB_SLOT_OBJECT_LIGHT;
	inline constexpr std::uint32_t Camera = CB_SLOT_CAMERA;
	inline constexpr std::uint32_t Probe = CB_SLOT_PROBE;
	inline constexpr std::uint32_t ScreenOcclusion = CB_SLOT_SCREEN_OCCLUSION;
	inline constexpr std::uint32_t PostProcess = CB_SLOT_POST_PROCESS;
	inline constexpr std::uint32_t OcclusionPass = CB_SLOT_OCCLUSION_PASS;
	inline constexpr std::uint32_t ProbePrefilter = CB_SLOT_PROBE_PREFILTER;
} // namespace Engine::ShaderSlot

// C++ の文字列で書いたシェーダーで、番号表の番号から register を作る（文字列をつなげるだけなので、実行時の手間は無い）。
//   "cbuffer PostProcessBuffer : " HLSL_CBUFFER_REGISTER(CB_SLOT_POST_PROCESS) " { ... }"
#define HLSL_SLOT_STRING_INNER(number) #number
#define HLSL_SLOT_STRING(number) HLSL_SLOT_STRING_INNER(number)
#define HLSL_CBUFFER_REGISTER(number) "register(b" HLSL_SLOT_STRING(number) ")"
