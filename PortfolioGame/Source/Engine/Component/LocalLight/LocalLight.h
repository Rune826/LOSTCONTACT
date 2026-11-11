#pragma once

#include "../Component.h"
#include "../../Renderer/Renderer.h"

namespace Engine {
	namespace Component {
		class Transform;

		// 場所ごとの明かり（点光源・スポットライト）。同じGameObjectのTransformの位置から照らす。
		// スポットライトは、Transformを回していない時に真下（-Y）を照らし、Transformの回転で傾ける（天井の照明を想定）。
		//
		// 色・明るさ・届く距離・スポットの角度は種類ごとの調整値（同じ種類の全ての明かりで同じ。全体の雰囲気をまとめて変えられる）、
		// 「明るさの倍率」は1つごとの値（この明かりだけ暗くする・消す）。
		// 描画のたびに、Game::Drawが全ての明かりを集めてRenderer::SetLocalLightsへ渡す。影は落とさない（壁の向こうも照らす）。
		class LocalLight final : public Component {
		public:
			void Init() override;
			void Uninit() override;

			// Rendererへ渡す形にする。無効・明るさ0・Transformが無い時はfalse。
			bool BuildLightData(LocalLightData& outData) const noexcept;
			// 明かりの位置（集める時に、カメラに近い順へ並べるために使う）。
			Vector3 GetPosition() const noexcept;

			// 明かりの位置と、照らす範囲（スポットは床に落ちる円、点光源は届く距離の円）を描く。
			void OnDrawGizmos() override;

			const char* GetTypeName() const noexcept override { return "LocalLight"; }
			void Reflect(Editor::PropertyVisitor& visitor) override;

		private:
			Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			// 種類ごとの調整値。
			Color m_color = Color(1.0f, 0.95f, 0.85f, 1.0f);
			float m_intensity = 1.6f;			// 明るさ（真正面・すぐ近くの面へ足される明るさ）
			float m_range = 420.0f;				// 届く距離。この距離で明るさが0になる
			bool m_isSpot = true;				// スポットライトか（falseなら全方向を照らす点光源）
			float m_spotAngle = 0.66f;			// スポットの広がり（照らす向きから縁までの角度。ラジアン。約38°）
			float m_spotSoftness = 0.3f;		// 縁のぼかし（0で縁がくっきり、1で中心から縁までなだらか）
			// 1つごとの値。
			float m_brightness = 1.0f;			// 明るさの倍率（0で消える）
		};
	} // namespace Component
} // namespace Engine
