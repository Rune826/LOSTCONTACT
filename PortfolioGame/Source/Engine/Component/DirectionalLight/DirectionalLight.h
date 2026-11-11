#pragma once

#include "../Component.h"
#include "../../Renderer/Renderer.h"

namespace Engine {
	namespace Component {
		// Rendererの平行光源を、インスペクターとシーンのJSONから調整できるようにするComponent。
		// Rendererは光の進む向きを持つが、調整しやすいよう「光源のある方位と高さ」で持つ。
		// Initの時点でRendererが持っていた光（Renderer.cppの初期値）を覚え、値を変えられるまでRendererへは書かない。
		// Uninitで覚えた光へ戻すので、Sceneを作り直すたびに同じ初期値から始まる。Transformは使わない。
		class DirectionalLight final : public Component {
		public:
			void Init() override;
			void Uninit() override;

			const char* GetTypeName() const noexcept override { return "DirectionalLight"; }
			void Reflect(Editor::PropertyVisitor& visitor) override;

		private:
			// 今の値から光の進む向きと色を作り、Rendererへ渡す。
			void Apply();

			LIGHT m_originalLight{};
			bool m_hasOriginalLight = false;
			bool m_isEnabled = true;
			float m_azimuth = 0.0f;		// 光源のある方位（+Zを0、+Xへ回すと正。ラジアン）
			float m_elevation = 0.0f;	// 光源の高さ（水平を0、真上を90度。ラジアン）
			float m_ambient = 0.0f;		// 環境光の明るさ（光の当たらない面の明るさ）
			float m_diffuse = 0.0f;		// 拡散光の明るさ（光に正対する面へ足される明るさ）
			// 影（シャドウマップ）。Initの時点でRendererが持っていた設定を覚え、Uninitで戻す。
			bool m_originalShadowEnabled = true;
			float m_originalShadowStrength = 1.0f;
			bool m_hasShadow = true;
			float m_shadowStrength = 1.0f;	// 影の濃さ（0〜1。1で、影の中は環境光だけになる）
		};
	} // namespace Component
} // namespace Engine
