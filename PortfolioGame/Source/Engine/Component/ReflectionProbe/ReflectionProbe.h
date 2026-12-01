#pragma once

#include <cstdint>

#include "../Component.h"
#include "../../Renderer/ReflectionProbeRenderer/ReflectionProbeRenderer.h"

namespace Engine {
	namespace Component {
		class Transform;

		// 反射のプローブ（IBL）。同じGameObjectのTransformの位置から、周りの景色（動かない物）を6方向に撮り、
		// 箱（位置を中心に、1つごとの大きさ）の中の物の、環境光と映り込みに使う。部屋ごとに1つ置く想定。
		// 撮るのは、動かない物の配置・明かり・描画設定が変わった時と、この位置・箱を変えた時だけ（→ Game::Draw の UpdateReflectionProbes）。
		//
		// 明るさの倍率と、箱の縁でなだらかに混ぜる幅は種類ごとの調整値、箱の大きさは1つごとの値（部屋の大きさに合わせる）。
		class ReflectionProbe final : public Component {
		public:
			void Init() override;
			void Uninit() override;

			// 撮る位置（Transformの位置）。
			Vector3 GetPosition() const noexcept;
			// 撮り直しが要るか。environmentKeyは、動かない物の配置と見た目・明かりをまとめた値（Game側が作る）。
			// 使える画像が無い時（HasImageがfalse）も、撮り直しが要る。
			bool NeedsCapture(std::uint64_t environmentKey) const noexcept;
			// 使える画像を持っているか（一度撮っていて、その後に画像（ReflectionProbeRendererの配列）が作り直されていない）。
			// 作り直された配列は空なので、撮り直すまでこのプローブは使わない。
			bool HasImage() const noexcept;
			// 撮り終えたことを覚える（その時の位置・environmentKey・画像の世代）。
			void MarkCaptured(std::uint64_t environmentKey) noexcept;
			int GetSlot() const noexcept { return m_slot; }
			// シェーダーへ渡す形にする。使える画像が無い・番号が無い・無効の時はfalse。
			bool BuildProbeData(ReflectionProbeRenderer::ProbeData& outData) const noexcept;

			// 撮る位置の印と、効く箱を描く。
			void OnDrawGizmos() override;

			const char* GetTypeName() const noexcept override { return "ReflectionProbe"; }
			void Reflect(Reflection::PropertyVisitor& visitor) override;

		private:
			Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			int m_slot = -1;					// ReflectionProbeRendererから借りた、配列の番号
			// 種類ごとの調整値。
			float m_intensity = 1.0f;			// 明るさの倍率（撮った景色の明るさに掛ける）
			float m_blendDistance = 40.0f;		// 箱の縁から内側へこの幅で、隣のプローブ（無ければ上下2色の環境光）へ混ぜる
			// 1つごとの値。
			Vector3 m_extents = Vector3(150.0f, 100.0f, 150.0f);	// 箱の半分の大きさ（部屋の大きさに合わせる）
			// 撮った時の様子（変わったら撮り直す）。
			bool m_isCaptured = false;
			std::uint64_t m_capturedKey = 0;
			std::uint32_t m_capturedGeneration = 0;	// 撮った時の、画像の世代（ReflectionProbeRenderer::GetGeneration）
			Vector3 m_capturedPosition = Vector3::Zero;
		};
	} // namespace Component
} // namespace Engine
