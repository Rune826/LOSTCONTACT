//! @file DirectionalLight.h
//! @brief Rendererの平行光源・影・環境光の遮蔽を調整するDirectionalLightコンポーネント

#pragma once

#include "../Component.h"
#include "../../Renderer/AmbientOcclusionRenderer/AmbientOcclusionRenderer.h"
#include "../../Renderer/Renderer.h"

namespace Engine {
	namespace Component {
		//! Rendererの平行光源を、インスペクターとシーンのJSONから調整できるようにするComponent。
		//! @detail Rendererは光の進む向きを持つが、調整しやすいよう「光源のある方位と高さ」で持つ。
		//! Initの時点でRendererが持っていた光（Renderer.cppの初期値）を覚え、値を変えられるまでRendererへは書かない。
		//! Uninitで覚えた光へ戻すので、Sceneを作り直すたびに同じ初期値から始まる。Transformは使わない。
		class DirectionalLight final : public Component {
		public:
			void Init() override;
			void Uninit() override;

			//! 型名「DirectionalLight」を返す。
			//! @return "DirectionalLight"
			const char* GetTypeName() const noexcept override { return "DirectionalLight"; }
			//  光・影・環境光の遮蔽の値を、同じ種類のGameObjectで共通の調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Reflection::PropertyVisitor& visitor) override;

		private:
			//  今の値から光の進む向きと色を作り、Rendererへ渡す。
			void Apply();

			LIGHT m_originalLight{};			//!< Initの時点でRendererが持っていた光。Uninitで戻す
			bool m_hasOriginalLight = false;	//!< m_originalLightを覚えているか
			bool m_isEnabled = true;			//!< 平行光源を有効にするか
			float m_azimuth = 0.0f;		//!< 光源のある方位（+Zを0、+Xへ回すと正。ラジアン）
			float m_elevation = 0.0f;	//!< 光源の高さ（水平を0、真上を90度。ラジアン）
			float m_ambient = 0.0f;		//!< 環境光の明るさ（光の当たらない面の明るさ）
			//! 上から来る環境光の色（sRGB。空・天井の照り返し）。明るさを掛けて使う。
			//! @detail 上を向いた面は上の色、下を向いた面は下の色になる。周りを映す反射（金属）は、映る向きの色になる。
			Color m_ambientSkyColor = Color(1.0f, 1.0f, 1.0f, 1.0f);
			//! 下から来る環境光の色（sRGB。床の照り返し）。明るさを掛けて使う。
			Color m_ambientGroundColor = Color(1.0f, 1.0f, 1.0f, 1.0f);
			float m_diffuse = 0.0f;		//!< 拡散光の明るさ（光に正対する面へ足される明るさ）
			//! Initの時点でRendererが持っていた影（シャドウマップ）の入り切り。Uninitで戻す。
			bool m_originalShadowEnabled = true;
			//! Initの時点でRendererが持っていた影（シャドウマップ）の濃さ。Uninitで戻す。
			float m_originalShadowStrength = 1.0f;
			bool m_hasShadow = true;		//!< 影（シャドウマップ）を落とすか
			float m_shadowStrength = 1.0f;	//!< 影の濃さ（0〜1。1で、影の中は環境光だけになる）
			//! Initの時点でAmbientOcclusionRendererが持っていた環境光の遮蔽（SSAO）の値。Uninitで戻す。
			//! @detail 遮蔽は環境光の暗くなり方を決めるので、環境光の色と同じくここで持つ。入り切りと調べる点の数は、描画設定の側。
			AmbientOcclusionRenderer::Parameters m_originalOcclusion{};
			float m_occlusionStrength = 1.0f;	//!< 遮蔽の濃さ（0で効果なし）
			//! 遮蔽を調べる半径（ワールドの長さ。これより遠い物は、遮る物として数えない）。
			float m_occlusionRadius = 40.0f;
		};
	} // namespace Component
} // namespace Engine
