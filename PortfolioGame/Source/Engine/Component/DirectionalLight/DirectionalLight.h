#pragma once

#include "../Component.h"
#include "../../Renderer/AmbientOcclusionRenderer/AmbientOcclusionRenderer.h"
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
			void Reflect(Reflection::PropertyVisitor& visitor) override;

		private:
			// 今の値から光の進む向きと色を作り、Rendererへ渡す。
			void Apply();

			LIGHT m_originalLight{};
			bool m_hasOriginalLight = false;
			bool m_isEnabled = true;
			float m_azimuth = 0.0f;		// 光源のある方位（+Zを0、+Xへ回すと正。ラジアン）
			float m_elevation = 0.0f;	// 光源の高さ（水平を0、真上を90度。ラジアン）
			float m_ambient = 0.0f;		// 環境光の明るさ（光の当たらない面の明るさ）
			// 環境光の色（sRGB）。上から来る分（空・天井の照り返し）と、下から来る分（床の照り返し）。明るさを掛けて使う。
			// 上を向いた面は上の色、下を向いた面は下の色になる。周りを映す反射（金属）は、映る向きの色になる。
			Color m_ambientSkyColor = Color(1.0f, 1.0f, 1.0f, 1.0f);
			Color m_ambientGroundColor = Color(1.0f, 1.0f, 1.0f, 1.0f);
			float m_diffuse = 0.0f;		// 拡散光の明るさ（光に正対する面へ足される明るさ）
			// 影（シャドウマップ）。Initの時点でRendererが持っていた設定を覚え、Uninitで戻す。
			bool m_originalShadowEnabled = true;
			float m_originalShadowStrength = 1.0f;
			bool m_hasShadow = true;
			float m_shadowStrength = 1.0f;	// 影の濃さ（0〜1。1で、影の中は環境光だけになる）
			// 環境光の遮蔽（SSAO）の見た目。環境光の暗くなり方を決めるので、環境光の色と同じくここで持つ。
			// Initの時点でAmbientOcclusionRendererが持っていた値を覚え、Uninitで戻す。入り切りと調べる点の数は、描画設定の側。
			AmbientOcclusionRenderer::Parameters m_originalOcclusion{};
			float m_occlusionStrength = 1.0f;	// 遮蔽の濃さ（0で効果なし）
			float m_occlusionRadius = 40.0f;	// 遮蔽を調べる半径（ワールドの長さ。これより遠い物は、遮る物として数えない）
		};
	} // namespace Component
} // namespace Engine
