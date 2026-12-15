//! @file ReflectionProbe.cpp
//! @brief ReflectionProbeコンポーネントの実装

#include "ReflectionProbe.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "../Transform/Transform.h"
#include "../../Editor/Gizmos/Gizmos.h"
#include "../../Reflection/PropertyVisitor.h"
#include "../../GameObject/GameObject.h"
#include "../../Utility/Debug/Debug.h"

namespace Engine {
	namespace Component {
		namespace {
			//! ギズモの色（撮る位置の印と、効く箱）。
			constexpr ImU32 GizmoColor = IM_COL32(120, 220, 255, 200);
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのTransformを探し、ReflectionProbeRendererの配列の番号を1つ借りる。
		//! @detail 空きが無ければ警告を出し、このプローブは使われない。撮った記録は、まだ撮っていない状態に戻す。
		//----------------------------------------------------------------------------
		void ReflectionProbe::Init()
		{
			m_transform = m_owner ? m_owner->GetComponent<Transform>() : nullptr;
			// 配列の番号を1つ借りる（空きが無ければ、このプローブは使われない）。
			m_slot = ReflectionProbeRenderer::AcquireSlot();
			m_isCaptured = false;
			if (m_slot < 0) {
				// 名前は、まだ付いていない（作った後、名前と値を入れる前に呼ばれる）。
				LogWarning("反射のプローブは " + std::to_string(ReflectionProbeRenderer::MaxProbes) +
					" 個までです。超えた分は使われません（マップの後ろの方に書いてある物から）。");
			}
		}

		//----------------------------------------------------------------------------
		//! 借りた配列の番号を返し、Transformへの参照を外す。
		//----------------------------------------------------------------------------
		void ReflectionProbe::Uninit()
		{
			ReflectionProbeRenderer::ReleaseSlot(m_slot);
			m_slot = -1;
			m_isCaptured = false;
			m_transform = nullptr;
		}

		//----------------------------------------------------------------------------
		//! 撮る位置（Transformの位置）を返す。
		//----------------------------------------------------------------------------
		Vector3 ReflectionProbe::GetPosition() const noexcept
		{
			return m_transform ? m_transform->GetPosition() : Vector3::Zero;
		}

		//----------------------------------------------------------------------------
		//! 撮り直しが要るかを返す。
		//! @detail 使える画像が無い時（HasImageがfalse）も、撮り直しが要る。箱の大きさは比べない（変えても撮り直さない）。
		//----------------------------------------------------------------------------
		bool ReflectionProbe::NeedsCapture(std::uint64_t environmentKey) const noexcept
		{
			if (m_slot < 0 || !IsActive()) {
				return false;
			}
			return !HasImage() || m_capturedKey != environmentKey || m_capturedPosition != GetPosition();
		}

		//----------------------------------------------------------------------------
		//! 使える画像を持っているかを返す。
		//! @detail 撮った時の画像の世代と、今のReflectionProbeRendererの世代が同じなら、配列は作り直されていない。
		//----------------------------------------------------------------------------
		bool ReflectionProbe::HasImage() const noexcept
		{
			return m_isCaptured && m_capturedGeneration == ReflectionProbeRenderer::GetGeneration();
		}

		//----------------------------------------------------------------------------
		//! 撮り終えたことを覚える（その時の位置・environmentKey・画像の世代）。
		//----------------------------------------------------------------------------
		void ReflectionProbe::MarkCaptured(std::uint64_t environmentKey) noexcept
		{
			m_isCaptured = true;
			m_capturedKey = environmentKey;
			m_capturedGeneration = ReflectionProbeRenderer::GetGeneration();
			m_capturedPosition = GetPosition();
		}

		//----------------------------------------------------------------------------
		//! シェーダーへ渡す形にする。
		//! @detail 箱の大きさは各方向の絶対値を取り、混ぜる幅とともに1より小さくならないようにする。
		//----------------------------------------------------------------------------
		bool ReflectionProbe::BuildProbeData(ReflectionProbeRenderer::ProbeData& outData) const noexcept
		{
			if (m_slot < 0 || !HasImage() || !IsActive() || !(m_intensity > 0.0f)) {
				return false;
			}
			const Vector3 position = GetPosition();
			const Vector3 extents(
				(std::max)(std::abs(m_extents.x), 1.0f), (std::max)(std::abs(m_extents.y), 1.0f), (std::max)(std::abs(m_extents.z), 1.0f));
			outData.CenterIntensity = Vector4(position.x, position.y, position.z, m_intensity);
			outData.ExtentsBlend = Vector4(extents.x, extents.y, extents.z, (std::max)(m_blendDistance, 1.0f));
			outData.Params = Vector4(static_cast<float>(m_slot), 0.0f, 0.0f, 0.0f);
			return true;
		}

		//----------------------------------------------------------------------------
		//! 撮る位置の印と、効く箱を描く。
		//----------------------------------------------------------------------------
		void ReflectionProbe::OnDrawGizmos()
		{
			const Vector3 center = GetPosition();
			Editor::Gizmos::Marker(center, GizmoColor);
			// 箱の 8 つの角（番号の下位 3 ビットが、x・y・z それぞれの − / ＋）を、12 本の辺でつなぐ。
			Vector3 corners[8];
			for (int index = 0; index < 8; ++index) {
				corners[index] = center + Vector3(
					(index & 1) ? m_extents.x : -m_extents.x,
					(index & 2) ? m_extents.y : -m_extents.y,
					(index & 4) ? m_extents.z : -m_extents.z);
			}
			for (int index = 0; index < 8; ++index) {
				for (int bit = 1; bit < 8; bit <<= 1) {
					if (!(index & bit)) {
						Editor::Gizmos::Line(corners[index], corners[index | bit], GizmoColor);
					}
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 明るさの倍率と混ぜる幅を種類ごとの調整値、箱の大きさを1つごとの値としてvisitorへ渡す。
		//----------------------------------------------------------------------------
		void ReflectionProbe::Reflect(Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Reflection::PropertyScope::Kind);
			visitor.Float("intensity", "明るさの倍率", m_intensity, { 0.0f, 4.0f, "%.2f" });
			visitor.Float("blendDistance", "箱の縁で混ぜる幅", m_blendDistance, { 1.0f, 300.0f, "%.0f" });

			visitor.SetScope(Reflection::PropertyScope::Instance);
			visitor.Vec3("extents", "効く箱の大きさ（半分）", m_extents);
		}
	} // namespace Component
} // namespace Engine
