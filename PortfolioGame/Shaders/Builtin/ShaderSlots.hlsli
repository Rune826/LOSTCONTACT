// 定数バッファの番号表（register(b0)〜register(b13)）。
// HLSL のファイル（#include）と C++（Source/Engine/Renderer/ShaderSlots.h が #include）の両方が、この 1 つのファイルを読む。
// 番号を変える時は、ここだけを直す（C++ の文字列で書いたシェーダーも、ShaderSlots.h を通して同じ番号を使う）。
//
// 定数バッファの枠は、1 つのシェーダーの段（頂点・画素）ごとに 14 枠まで。新しい値は、まず下の箱のどれかへ足せないかを考える。
// ・付けっぱなしの箱：Renderer などが作った時に付け、外さない。モデル・粒子のシェーダーが、いつでも読める。
// ・パス用の箱：そのパスだけが読む値。パスが描く直前に自分で付ける（付けっぱなしを当てにしない）。
//
// このファイルは数と #define だけにする（C++ も読むので、HLSL の型や関数は書かない）。
#ifndef SHADER_SLOTS_HLSLI
#define SHADER_SLOTS_HLSLI

// --- 付けっぱなしの箱 ---
#define CB_SLOT_WORLD 0             // ワールド行列（物ごと。頂点）
#define CB_SLOT_VIEW 1              // ビュー行列（視点を替えるたび。頂点）
#define CB_SLOT_PROJECTION 2        // 射影行列（視点を替えるたび。頂点）
#define CB_SLOT_MATERIAL 3          // 材質（メッシュごと。頂点・画素）
#define CB_SLOT_LIGHT 4             // 平行光源（頂点・画素）
#define CB_SLOT_BONE 5              // 骨の行列（骨で動かすモデルを描くたび。頂点）
#define CB_SLOT_SHADOW 6            // 平行光源の影の値（画素。ShadowMapRenderer）
#define CB_SLOT_LOCAL_LIGHT 7       // 場所ごとの明かり（フレームごと。画素）
#define CB_SLOT_OBJECT_LIGHT 8      // 今描いている物へ光が届く明かりの番号・補助光（物ごと。画素）
#define CB_SLOT_CAMERA 9            // カメラの位置・露出（視点を替えるたび。画素）
#define CB_SLOT_PROBE 10            // 反射のプローブ（画素。ReflectionProbeRenderer）
#define CB_SLOT_SCREEN_OCCLUSION 12 // 環境光の遮蔽を使うか（画素。AmbientOcclusionRenderer）

// --- パス用の箱（1 枠を、画面全体を描くパスどうしで使い回す） ---
// 使っているパス：後処理（トーンマップ・画面全体の効果・ブルーム。PostProcessRenderer）、
//                 環境光の遮蔽を計算・ぼかす（AmbientOcclusionRenderer）、反射のプローブを粗さごとにぼかす（ReflectionProbeRenderer）。
// これらのシェーダーは、この箱だけを読む（付けっぱなしの箱を読まない）ので、モデルの描画の途中で付け替えても、何も壊さない。
#define CB_SLOT_PASS 11

#ifndef __cplusplus
// HLSL で番号から register を作る：cbuffer WorldBuffer : register(CB_SLOT(CB_SLOT_WORLD)) → register(b0)
#define CB_SLOT_JOIN(number) b##number
#define CB_SLOT(number) CB_SLOT_JOIN(number)
#endif

#endif
