//! @file ReflectionProbe.h
//! @brief 周りの景色を撮って環境光と映り込みに使う、反射のプローブ（ReflectionProbeコンポーネント）

#pragma once

#include <cstdint>

#include "../Component.h"
#include "../../Renderer/ReflectionProbeRenderer/ReflectionProbeRenderer.h"

namespace Engine {
	namespace Component {
		class Transform;

		//! 反射のプローブ（IBL）。周りの景色を撮り、箱の中の物の環境光と映り込みに使う。
		//! @detail 同じGameObjectのTransformの位置から、周りの景色（動かない物）を6方向に撮り、
		//! 箱（位置を中心に、1つごとの大きさ）の中の物の、環境光と映り込みに使う。部屋ごとに1つ置く想定。
		//! 撮るのは、動かない物の配置・明かり・描画設定が変わった時と、この位置を変えた時だけ（→ RenderPreparation::UpdateReflectionProbes）。
		//!
		//! 明るさの倍率と、箱の縁でなだらかに混ぜる幅は種類ごとの調整値、箱の大きさは1つごとの値（部屋の大きさに合わせる）。
		class ReflectionProbe final : public Component {
		public:
			void Init() override;
			void Uninit() override;

			//  撮る位置（Transformの位置）を返す。
			//! @return 撮る位置。Transformが無ければ原点
			Vector3 GetPosition() const noexcept;
			//  撮り直しが要るかを返す。
			//! @param [in] environmentKey 動かない物の配置と見た目・明かりをまとめた値（Game側が作る）
			//! @retval true  撮り直しが要る（使える画像が無い・environmentKeyか位置が撮った時と違う）
			//! @retval false 要らない。配列の番号が無い・無効の時も
			bool NeedsCapture(std::uint64_t environmentKey) const noexcept;
			//  使える画像を持っているかを返す。
			//! @retval true  一度撮っていて、その後に画像（ReflectionProbeRendererの配列）が作り直されていない
			//! @retval false まだ撮っていないか、配列が作り直された（作り直された配列は空なので、撮り直すまでこのプローブは使わない）
			bool HasImage() const noexcept;
			//  撮り終えたことを覚える（その時の位置・environmentKey・画像の世代）。
			//! @param [in] environmentKey 撮った時の、動かない物の配置と見た目・明かりをまとめた値
			void MarkCaptured(std::uint64_t environmentKey) noexcept;
			//! ReflectionProbeRendererから借りた、配列の番号を返す。
			//! @return 配列の番号。借りられなかった時は-1
			int GetSlot() const noexcept { return m_slot; }
			//  シェーダーへ渡す形にする。
			//! @param [out] outData シェーダーへ渡すプローブの値（中心と明るさ・箱の大きさと混ぜる幅・配列の番号）
			//! @retval true  outDataを作った
			//! @retval false 使える画像が無い・番号が無い・無効・明るさの倍率が0
			bool BuildProbeData(ReflectionProbeRenderer::ProbeData& outData) const noexcept;

			//  撮る位置の印と、効く箱を描く。
			void OnDrawGizmos() override;

			//! 型名「ReflectionProbe」を返す。
			//! @return "ReflectionProbe"
			const char* GetTypeName() const noexcept override { return "ReflectionProbe"; }
			//  明るさの倍率と混ぜる幅を種類ごとの調整値、箱の大きさを1つごとの値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Reflection::PropertyVisitor& visitor) override;

		private:
			Transform* m_transform = nullptr;	//!< 撮る位置。同じGameObjectが所有する。
			int m_slot = -1;					//!< ReflectionProbeRendererから借りた、配列の番号
			// 種類ごとの調整値。
			float m_intensity = 1.0f;			//!< 明るさの倍率（撮った景色の明るさに掛ける）
			//! 箱の縁から内側へこの幅で、隣のプローブ（無ければ上下2色の環境光）へ混ぜる。
			float m_blendDistance = 40.0f;
			// 1つごとの値。
			Vector3 m_extents = Vector3(150.0f, 100.0f, 150.0f);	//!< 箱の半分の大きさ（部屋の大きさに合わせる）
			// 撮った時の様子（変わったら撮り直す）。
			bool m_isCaptured = false;					//!< 一度撮ったか
			std::uint64_t m_capturedKey = 0;			//!< 撮った時のenvironmentKey
			std::uint32_t m_capturedGeneration = 0;		//!< 撮った時の、画像の世代（ReflectionProbeRenderer::GetGeneration）
			Vector3 m_capturedPosition = Vector3::Zero;	//!< 撮った時の位置
		};
	} // namespace Component
} // namespace Engine
