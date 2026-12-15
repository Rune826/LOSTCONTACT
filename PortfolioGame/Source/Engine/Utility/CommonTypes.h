//! @file CommonTypes.h
//! @brief Engine内で共通に使う数値型の別名と円周率
//! @detail DirectXTKで利用する数値型をEngine内の共通名へそろえる。
//! 座標系はDirect3Dに合わせた左手座標系で、角度は特記がなければラジアンを使う。

#pragma once

#include <DirectXMath.h>
#include <SimpleMath.h>
#include <numbers>
#include <wrl/client.h>

namespace Engine {
	using Vector4 = DirectX::SimpleMath::Vector4;			//!< 4次元のベクトル
	using Vector3 = DirectX::SimpleMath::Vector3;			//!< 3次元のベクトル（位置・向き）
	using Vector2 = DirectX::SimpleMath::Vector2;			//!< 2次元のベクトル
	using Matrix4x4 = DirectX::SimpleMath::Matrix;			//!< 4×4の行列
	using Color = DirectX::SimpleMath::Color;				//!< 色（RGBA）
	using Quaternion = DirectX::SimpleMath::Quaternion;		//!< 回転を表すクォータニオン
	using Microsoft::WRL::ComPtr;

	//! float計算へ型をそろえた円周率。
	constexpr float PI = std::numbers::pi_v<float>;
} // namespace Engine
