// 描く視点の値（CB_SLOT_CAMERA）。Renderer が、視点を替えるたび（カメラ・影の地図を描く光・反射のプローブを撮る向き）と、
// 環境光の遮蔽の使い方を替えるたびに送る。C++ 側の CameraConstants（Renderer.cpp）と同じ並びで宣言する。
// モデル・粒子の頂点シェーダーが行列を、モデルのピクセルシェーダーがカメラの位置と遮蔽の使い方を読む。
#ifndef CAMERA_BUFFER_HLSLI
#define CAMERA_BUFFER_HLSLI

#include "ShaderSlots.hlsli"

cbuffer CameraBuffer : register(CB_SLOT(CB_SLOT_CAMERA))
{
    matrix ViewMatrix;
    matrix ProjectionMatrix;
    float3 CameraPosition;        // カメラの位置（ワールド）。反射の向きを求めるのに使う
    float ScreenOcclusionEnabled; // 環境光の遮蔽。1：t8 を読む。0：使わない（半透明の物・反射のプローブを撮る時・用意できなかった時）。
                                  // 2：t8 を読み、光の計算の代わりに遮蔽の値だけを描く（調整用）
}

#endif
