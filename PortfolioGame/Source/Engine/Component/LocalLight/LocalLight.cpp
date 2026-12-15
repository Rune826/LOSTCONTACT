//! @file LocalLight.cpp
//! @brief LocalLightコンポーネントの実装

#include "LocalLight.h"

#include <algorithm>
#include <cmath>

#include "../Transform/Transform.h"
#include "../../Editor/Gizmos/Gizmos.h"
#include "../../Reflection/PropertyVisitor.h"
#include "../../GameObject/GameObject.h"
#include "../../Renderer/GraphicsSettings/GraphicsSettings.h"
#include "../../Renderer/Renderer.h"
#include "../../Renderer/ShadowMapRenderer/ShadowMapRenderer.h"

namespace Engine {
	namespace Component {
		namespace {
			//! ギズモの色（明かりの印と範囲）。
			constexpr ImU32 GizmoColor = IM_COL32(255, 220, 120, 220);
			//! スポットの広がりの上限（これ以上は、ほぼ半球を照らすので点光源を使う）。
			constexpr float MaxSpotAngle = 1.4f;
			//! ぼかしが始まる角度と縁の角度の、最小の差。
			constexpr float MinimumSpotBlendAngle = 0.002f;
			//! 影を描く時の、近い面の距離。
			constexpr float ShadowNearDistance = 4.0f;
			//! 影を描く時に、スポットの縁の外へ足す画角の余裕（ラジアン。縁の画素が切れないように）。
			constexpr float ShadowFovMargin = 0.12f;
			//! 明かりを動かしたとみなす、位置・向き・形の変化の下限。
			constexpr float ShadowChangeEpsilon = 1.0e-4f;
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのTransformを探し、影の地図の1枚を借りる。
		//! @detail 空きが無ければ、この明かりは影を落とさない。焼いた影の記録は、まだ描いていない状態に戻す。
		//----------------------------------------------------------------------------
		void LocalLight::Init()
		{
			m_transform = m_owner ? m_owner->GetComponent<Transform>() : nullptr;
			// 影の地図の1枚を借りる（空きが無ければ、この明かりは影を落とさない）。
			m_shadowSlot = ShadowMapRenderer::AcquireLocalShadowSlot();
			m_isShadowDrawn = false;
			m_hasMovingShadow = false;
		}

		//----------------------------------------------------------------------------
		//! 借りた影の地図を返し、Transformへの参照を外す。
		//----------------------------------------------------------------------------
		void LocalLight::Uninit()
		{
			ShadowMapRenderer::ReleaseLocalShadowSlot(m_shadowSlot);
			m_shadowSlot = -1;
			m_isShadowDrawn = false;
			m_transform = nullptr;
		}

		//----------------------------------------------------------------------------
		//! 照らす向きを返す。
		//! @detail 真下（-Y）をTransformの回転で回した向き。Transformが無い・長さがほぼ0になる時は真下。
		//----------------------------------------------------------------------------
		Vector3 LocalLight::GetDirection() const noexcept
		{
			// 回していない時は真下を照らす。
			Vector3 direction = m_transform
				? Vector3::Transform(-Vector3::UnitY, m_transform->GetRotation())
				: -Vector3::UnitY;
			if (direction.LengthSquared() <= 1.0e-8f) {
				direction = -Vector3::UnitY;
			}
			direction.Normalize();
			return direction;
		}

		//----------------------------------------------------------------------------
		//! スポットの縁の角度（上限つき）を返す。
		//! @detail スポットの広がりを、下限と上限（MaxSpotAngle）の間に収める。
		//----------------------------------------------------------------------------
		float LocalLight::GetOuterAngle() const noexcept
		{
			return std::clamp(m_spotAngle, 0.05f, MaxSpotAngle);
		}

		//----------------------------------------------------------------------------
		//! 影を描く時の、明かりから見た行列を作る。
		//! @detail 射影の画角は、照らす円すいが縁の少し外まで全部入る広さ。奥の面は届く距離。
		//----------------------------------------------------------------------------
		bool LocalLight::BuildShadowView(Matrix4x4& outView, Matrix4x4& outProjection) const noexcept
		{
			// 描画設定で照明の影を切っている時は、どの明かりも影を落とさない。
			if (!GraphicsSettings::Instance().Get().LocalShadowsEnabled) {
				return false;
			}
			if (!m_transform || !IsActive() || !m_castsShadow || !m_isSpot || m_shadowSlot < 0 ||
				!(m_intensity * m_brightness > 0.0f) || !(m_range > ShadowNearDistance)) {
				return false;
			}
			const Vector3 position = m_transform->GetPosition();
			const Vector3 direction = GetDirection();
			// 真上・真下に近い向きでは、上向きの基準をZへ替える（視線と平行だと行列を作れない）。
			const Vector3 up = std::abs(direction.y) > 0.99f ? Vector3::UnitZ : Vector3::UnitY;
			// 照らす円すいが全部入る画角にする（縁の少し外まで）。
			const float fieldOfView = (std::min)(GetOuterAngle() * 2.0f + ShadowFovMargin, DirectX::XM_PI - 0.1f);
			outView = DirectX::XMMatrixLookToLH(position, direction, up);
			outProjection = DirectX::XMMatrixPerspectiveFovLH(fieldOfView, 1.0f, ShadowNearDistance, m_range);
			return true;
		}

		//----------------------------------------------------------------------------
		//! 焼いてある影（動かない物だけ）が古いかを返す。
		//! @detail 明かりの位置・向き・縁の角度・届く距離が、焼いた時からShadowChangeEpsilonより変わったら、動かしたとみなす。
		//! Transformが無い時も古いとみなす。
		//----------------------------------------------------------------------------
		bool LocalLight::NeedsShadowUpdate(uint32_t staticSceneVersion) const noexcept
		{
			if (!m_isShadowDrawn || m_drawnSceneVersion != staticSceneVersion || !m_transform) {
				return true;
			}
			return Vector3::DistanceSquared(m_drawnPosition, m_transform->GetPosition()) > ShadowChangeEpsilon ||
				Vector3::DistanceSquared(m_drawnDirection, GetDirection()) > ShadowChangeEpsilon ||
				std::abs(m_drawnAngle - GetOuterAngle()) > ShadowChangeEpsilon ||
				std::abs(m_drawnRange - m_range) > ShadowChangeEpsilon;
		}

		//----------------------------------------------------------------------------
		//! 動かない物の影を焼いたことを覚える。
		//! @detail 焼いた時の配置の版と、明かりの位置・向き・形を覚え、NeedsShadowUpdateで比べる。
		//----------------------------------------------------------------------------
		void LocalLight::MarkShadowDrawn(uint32_t staticSceneVersion) noexcept
		{
			m_isShadowDrawn = true;
			// 焼き直すと、使う地図も焼いた地図と同じになる（描き足してあった動く物は消える）。
			m_hasMovingShadow = false;
			m_drawnSceneVersion = staticSceneVersion;
			m_drawnPosition = GetPosition();
			m_drawnDirection = GetDirection();
			m_drawnAngle = GetOuterAngle();
			m_drawnRange = m_range;
		}

		//----------------------------------------------------------------------------
		//! 照らす範囲（スポットの円すい。届く距離まで）を全部包む、一番小さい球を返す。
		//! @detail 照らす範囲が画面に映っているかを調べるのに使う。計算はComputeLitSphere。
		//----------------------------------------------------------------------------
		void LocalLight::GetLitSphere(Vector3& outCenter, float& outRadius) const noexcept
		{
			ComputeLitSphere(GetPosition(), GetDirection(), m_range, GetOuterAngle(), m_isSpot, outCenter, outRadius);
		}

		//----------------------------------------------------------------------------
		//! GetLitSphereの計算だけを取り出した物（自己検証が、いろいろな角度で確かめるのに使う）。
		//----------------------------------------------------------------------------
		void LocalLight::ComputeLitSphere(const Vector3& position, const Vector3& direction, float range, float angle, bool isSpot,
			Vector3& outCenter, float& outRadius) noexcept
		{
			// 照らす範囲は「頂点が明かり・長さが届く距離・縁までの角度が広がり」の円すい（先は球の面）。
			// それを全部包む、一番小さい球を返す。包み切れていないと、照らす範囲の縁だけが画面に映っている時に
			// 「映っていない」と判定して、縁に立つ人物の影を描き足さなくなる。
			if (!isSpot) {
				// 点光源は、届く距離の球そのもの。
				outRadius = range;
				outCenter = position;
				return;
			}
			float along = 0.0f;
			if (angle <= DirectX::XM_PIDIV4) {
				// 細い円すい：頂点と縁の円を通る球（中心は軸の上で、頂点と縁から同じ距離の点）。
				outRadius = range / (2.0f * std::cos(angle));
				along = outRadius;
			}
			else {
				// 広い円すい：縁の円を大円にする球（頂点も先の球の面も、その中に入る）。
				outRadius = range * std::sin(angle);
				along = range * std::cos(angle);
			}
			outCenter = position + direction * along;
		}

		//----------------------------------------------------------------------------
		//! pointが、照らす範囲（スポットの円すい。届く距離まで）からmargin以内にあるかを返す。影へ描く物を選ぶのに使う。
		//! @detail 点光源でも、照らす向きの円すいで調べる。
		//----------------------------------------------------------------------------
		bool LocalLight::IsNearCone(const Vector3& point, float margin) const noexcept
		{
			if (!m_transform) {
				return false;
			}
			// 明かりの軸に沿った距離と、軸からの距離に分けて、円すいの中（とその周り）かを見る。
			const Vector3 toPoint = point - m_transform->GetPosition();
			const Vector3 direction = GetDirection();
			const float along = toPoint.Dot(direction);
			if (along < -margin || along > m_range + margin) {
				return false;
			}
			const float away = (toPoint - direction * along).Length();
			return away <= (std::max)(along, 0.0f) * std::tan(GetOuterAngle()) + margin;
		}

		//----------------------------------------------------------------------------
		//! 明かりの位置を返す。
		//----------------------------------------------------------------------------
		Vector3 LocalLight::GetPosition() const noexcept
		{
			return m_transform ? m_transform->GetPosition() : Vector3::Zero;
		}

		//----------------------------------------------------------------------------
		//! Rendererへ渡す形にする。
		//! @detail 明るさは種類ごとの明るさに、この明かりの倍率を掛けた物。
		//----------------------------------------------------------------------------
		bool LocalLight::BuildLightData(LocalLightData& outData) const noexcept
		{
			const float intensity = m_intensity * m_brightness;
			if (!m_transform || !IsActive() || !(intensity > 0.0f) || !(m_range > 0.0f)) {
				return false;
			}
			const Vector3 position = m_transform->GetPosition();
			const Vector3 direction = GetDirection();
			const float outerAngle = GetOuterAngle();
			// 縁のぼかし：中心からこの角度までは全部の明るさ、そこから縁までで0へ落ちる。
			// ぼかし0でも、ぼかしが始まる角度を縁よりわずかに内側にする（シェーダーのsmoothstepは、両端が同じ値だと結果が決まらない）。
			const float innerAngle = (std::min)(
				outerAngle * (1.0f - std::clamp(m_spotSoftness, 0.0f, 1.0f)), outerAngle - MinimumSpotBlendAngle);
			outData.PositionRange = Vector4(position.x, position.y, position.z, m_range);
			// 色はsRGBで決めてあるのでリニアへ直し、明るさ（リニアの倍率）を掛ける。
			outData.Color = Vector4(
				Renderer::SrgbToLinear(m_color.x) * intensity,
				Renderer::SrgbToLinear(m_color.y) * intensity,
				Renderer::SrgbToLinear(m_color.z) * intensity,
				0.0f);
			outData.DirectionCosOuter = Vector4(direction.x, direction.y, direction.z, std::cos(outerAngle));
			outData.Params = Vector4(std::cos(innerAngle), m_isSpot ? 1.0f : 0.0f, 0.0f, 0.0f);
			// 影：描いてある時だけ、地図の番号と、描いた時と同じ行列を渡す。
			outData.ShadowViewProjection = Matrix4x4::Identity;
			outData.ShadowParams = Vector4(-1.0f, 0.0f, 0.0f, 0.0f);
			Matrix4x4 view;
			Matrix4x4 projection;
			if (m_isShadowDrawn && BuildShadowView(view, projection)) {
				outData.ShadowViewProjection = view * projection;
				outData.ShadowParams = Vector4(static_cast<float>(m_shadowSlot), ShadowNearDistance, m_range, 0.0f);
			}
			return true;
		}

		//----------------------------------------------------------------------------
		//! 明かりの位置と、照らす範囲（スポットは床に落ちる円、点光源は届く距離の円）を描く。
		//! @detail 円は床（Y=0）に描き、明かりから床までの線も引く。
		//----------------------------------------------------------------------------
		void LocalLight::OnDrawGizmos()
		{
			if (!m_transform) {
				return;
			}
			const Vector3 position = m_transform->GetPosition();
			Editor::Gizmos::Marker(position, GizmoColor);
			// 床（Y=0）に、照らす範囲の円を描く。スポットは、真下を向いている時に床へ落ちる円の大きさ。
			const Vector3 onFloor(position.x, 0.0f, position.z);
			const float height = (std::max)(position.y, 0.0f);
			const float radius = m_isSpot
				? height * std::tan(std::clamp(m_spotAngle, 0.05f, MaxSpotAngle))
				: std::sqrt((std::max)(m_range * m_range - height * height, 0.0f));
			Editor::Gizmos::Line(position, onFloor, GizmoColor);
			if (radius > 0.0f) {
				Editor::Gizmos::CircleXZ(onFloor, radius, GizmoColor);
			}
		}

		//----------------------------------------------------------------------------
		//! 色・明るさ・届く距離・スポットの形・影を種類ごとの調整値、明るさの倍率を1つごとの値としてvisitorへ渡す。
		//----------------------------------------------------------------------------
		void LocalLight::Reflect(Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Reflection::PropertyScope::Kind);
			visitor.ColorValue("color", "色", m_color);
			// 明るさは、光の計算をリニアにしてHDRの画像へ描くようになってから、頭打ちにならないので大きい値も使える。
			visitor.Float("intensity", "明るさ（全部の照明）", m_intensity, { 0.0f, 20.0f, "%.2f" });
			visitor.Float("range", "届く距離", m_range, { 50.0f, 1500.0f, "%.0f" });
			visitor.Bool("spot", "スポットライト", m_isSpot);
			visitor.Angle("spotAngle", "スポットの広がり", m_spotAngle, 5.0f, 80.0f);
			visitor.Float("spotSoftness", "縁のぼかし", m_spotSoftness, { 0.0f, 1.0f, "%.2f" });
			visitor.Bool("shadow", "影を落とす", m_castsShadow);

			visitor.SetScope(Reflection::PropertyScope::Instance);
			// この照明だけの明るさ。種類ごとの明るさに掛ける倍率（1で同じ、0で消える）。マップに1つずつ保存する。
			visitor.Float("brightness", "明るさの倍率（この照明だけ）", m_brightness, { 0.0f, 10.0f, "%.2f" });
		}
	} // namespace Component
} // namespace Engine
