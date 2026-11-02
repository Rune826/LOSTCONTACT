#pragma once

#include <DirectXMath.h>
#include <SimpleMath.h>
#include <numbers>
#include <wrl/client.h>

namespace Engine {
	// DirectXTKで利用する数値型をEngine内の共通名へそろえる。
	// 座標系はDirect3Dに合わせた左手座標系で、角度は特記がなければラジアンを使う。
	using Vector4 = DirectX::SimpleMath::Vector4;
	using Vector3 = DirectX::SimpleMath::Vector3;
	using Vector2 = DirectX::SimpleMath::Vector2;
	using Matrix4x4 = DirectX::SimpleMath::Matrix;
	using Color = DirectX::SimpleMath::Color;
	using Quaternion = DirectX::SimpleMath::Quaternion;
	using Microsoft::WRL::ComPtr;

	// float計算へ型をそろえた円周率。
	constexpr float PI = std::numbers::pi_v<float>;
} // namespace Engine
