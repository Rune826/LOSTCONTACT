#include "DirectionalLight.h"

#include <algorithm>
#include <cmath>

#include "../../Reflection/PropertyVisitor.h"
#include "../../Renderer/ShadowMapRenderer/ShadowMapRenderer.h"

namespace Engine {
	namespace Component {
		void DirectionalLight::Init()
		{
			// Rendererの今の光を覚え、そこから方位・高さ・明るさを読み取る。
			m_originalLight = Renderer::GetLight();
			m_hasOriginalLight = true;

			Vector3 toLight(
				-m_originalLight.Direction.x,
				-m_originalLight.Direction.y,
				-m_originalLight.Direction.z);
			if (toLight.LengthSquared() > 0.0f) {
				toLight.Normalize();
			}
			else {
				toLight = Vector3::UnitY;
			}
			m_isEnabled = m_originalLight.Enable != FALSE;
			m_azimuth = std::atan2(toLight.x, toLight.z);
			if (m_azimuth < 0.0f) {
				m_azimuth += PI * 2.0f;
			}
			m_elevation = std::asin(std::clamp(toLight.y, -1.0f, 1.0f));
			m_ambient = m_originalLight.Ambient.x;
			m_diffuse = m_originalLight.Diffuse.x;
			m_originalShadowEnabled = ShadowMapRenderer::IsShadowEnabled();
			m_originalShadowStrength = ShadowMapRenderer::GetShadowStrength();
			m_hasShadow = m_originalShadowEnabled;
			m_shadowStrength = m_originalShadowStrength;
			m_originalOcclusion = AmbientOcclusionRenderer::GetParameters();
			m_occlusionStrength = m_originalOcclusion.Strength;
			m_occlusionRadius = m_originalOcclusion.Radius;
		}

		void DirectionalLight::Uninit()
		{
			if (m_hasOriginalLight) {
				Renderer::SetLight(m_originalLight);
				ShadowMapRenderer::SetShadowSettings(m_originalShadowEnabled, m_originalShadowStrength);
				AmbientOcclusionRenderer::SetParameters(m_originalOcclusion);
				m_hasOriginalLight = false;
			}
		}

		void DirectionalLight::Reflect(Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Reflection::PropertyScope::Kind);
			bool changed = visitor.Bool("enabled", "有効", m_isEnabled);
			changed |= visitor.Angle("azimuth", "光源の方位", m_azimuth, 0.0f, 360.0f);
			changed |= visitor.Angle("elevation", "光源の高さ", m_elevation, 5.0f, 90.0f);
			changed |= visitor.Float("ambient", "環境光", m_ambient, { 0.0f, 1.0f, "%.2f" });
			changed |= visitor.ColorValue("ambientSkyColor", "環境光の上からの色", m_ambientSkyColor);
			changed |= visitor.ColorValue("ambientGroundColor", "環境光の下からの色", m_ambientGroundColor);
			changed |= visitor.Float("diffuse", "拡散光", m_diffuse, { 0.0f, 2.0f, "%.2f" });
			changed |= visitor.Bool("shadow", "影を落とす", m_hasShadow);
			changed |= visitor.Float("shadowStrength", "影の濃さ", m_shadowStrength, { 0.0f, 1.0f, "%.2f" });
			// 環境光の遮蔽（SSAO）。角・継ぎ目・物の根元で、環境光をどれだけ・どの広さで暗くするか。
			changed |= visitor.Float("occlusionStrength", "遮蔽（SSAO）の濃さ", m_occlusionStrength, { 0.0f, 3.0f, "%.2f" });
			changed |= visitor.Float("occlusionRadius", "遮蔽（SSAO）を調べる半径", m_occlusionRadius, { 5.0f, 200.0f, "%.0f" });
			if (changed) {
				Apply();
			}
		}

		void DirectionalLight::Apply()
		{
			if (!m_hasOriginalLight) {
				return;
			}
			const float horizontal = std::cos(m_elevation);
			LIGHT light = Renderer::GetLight();
			light.Enable = m_isEnabled ? TRUE : FALSE;
			light.Direction = Vector4(
				-horizontal * std::sin(m_azimuth),
				-std::sin(m_elevation),
				-horizontal * std::cos(m_azimuth),
				0.0f);
			// 色はsRGBで決めてあるのでリニアへ直し、明るさ（リニアの倍率）を掛ける。
			const auto toAmbient = [this](const Color& color) {
				return Color(
					Renderer::SrgbToLinear(color.x) * m_ambient,
					Renderer::SrgbToLinear(color.y) * m_ambient,
					Renderer::SrgbToLinear(color.z) * m_ambient,
					1.0f);
			};
			light.Ambient = toAmbient(m_ambientSkyColor);
			light.AmbientGround = toAmbient(m_ambientGroundColor);
			light.Diffuse = Color(m_diffuse, m_diffuse, m_diffuse, 1.0f);
			Renderer::SetLight(light);
			ShadowMapRenderer::SetShadowSettings(m_hasShadow, m_shadowStrength);
			AmbientOcclusionRenderer::Parameters occlusion = AmbientOcclusionRenderer::GetParameters();
			occlusion.Strength = m_occlusionStrength;
			occlusion.Radius = m_occlusionRadius;
			AmbientOcclusionRenderer::SetParameters(occlusion);
		}
	} // namespace Component
} // namespace Engine
