#include "CapsuleCollider.h"

#include <algorithm>
#include <cmath>

#include "../../ModelRenderer/ModelRenderer.h"
#include "../../Transform/Transform.h"
#include "../../../Reflection/PropertyVisitor.h"
#include "../../../GameObject/GameObject.h"
#include "../../../Resource/Model/ModelResource.h"
#include "../../../Utility/Debug/Debug.h"

namespace Engine {
		namespace Component {
			namespace {
				// 半径や軸がほぼ0のカプセルを判定対象から外すためのしきい値。
				constexpr float BoundsEpsilon = 1.0e-6f;
		}

		CapsuleCollider::CapsuleCollider(
			float radius,
			float height,
			const Vector3& center) noexcept
			: m_center(center)
		{
			SetRadius(radius);
			SetHeight(height);
		}

		CapsuleCollider::CapsuleCollider(
			ModelRenderer* modelRenderer) noexcept
			: m_modelRenderer(modelRenderer),
			m_useModelBounds(true)
		{
		}

		void CapsuleCollider::Init()
		{
			Collider::Init();

			// 明示サイズならTransform同期だけでよく、ModelRendererの検証は不要。
			if (!m_useModelBounds) {
				return;
			}
			if (!m_modelRenderer) {
				m_isAutoFitTargetValid = false;
				LogError("CapsuleColliderの自動フィット対象ModelRendererがnullptrです。");
				return;
			}
			if (!m_owner || m_modelRenderer->GetOwner() != m_owner) {
				m_isAutoFitTargetValid = false;
				LogError("CapsuleColliderとModelRendererは同じGameObjectへ追加してください。");
				return;
			}

			RefreshModelBounds();
		}

		void CapsuleCollider::Uninit()
		{
			Collider::Uninit();
			m_fittedModel.reset();
			m_modelRenderer = nullptr;
			m_hasValidBounds = false;
		}

		void CapsuleCollider::SetRadius(float radius) noexcept
		{
			m_radius = std::abs(radius);
			// 全高が直径未満になると半球が交差するため、最小値を直径にそろえる。
			m_height =
				(std::max)(m_height, m_radius * 2.0f);
		}

		void CapsuleCollider::SetHeight(float height) noexcept
		{
			m_height =
				(std::max)(std::abs(height), m_radius * 2.0f);
		}

		bool CapsuleCollider::SyncBounds()
		{
			// 自動フィットではモデルの読み込み・差し替えを毎回確認する。
			if (m_useModelBounds &&
				(!m_isAutoFitTargetValid || !RefreshModelBounds())) {
				m_hasValidBounds = false;
				return false;
			}

			Transform* transform = GetTransform();
			if (!transform) {
				m_hasValidBounds = false;
				return false;
			}

			const Vector3 scale = transform->GetScale();
			const Vector3 absoluteScale(
				std::abs(scale.x),
				std::abs(scale.y),
				std::abs(scale.z));

			// 非均一Scaleでも真円を保つため、横方向の大きいScaleを使う。
			const float radialScale =
				(std::max)(absoluteScale.x, absoluteScale.z);
			m_capsule.Radius = m_radius * radialScale;
			if (m_capsule.Radius <= BoundsEpsilon) {
				m_hasValidBounds = false;
				return false;
			}

			const Quaternion rotation = transform->GetRotation();
			m_capsule.Axis =
				Vector3::Transform(Vector3::UnitY, rotation);
			if (m_capsule.Axis.LengthSquared() <= BoundsEpsilon) {
				m_hasValidBounds = false;
				return false;
			}
			m_capsule.Axis.Normalize();

			const Vector3 scaledCenter(
				m_center.x * scale.x,
				m_center.y * scale.y,
				m_center.z * scale.z);
			m_capsule.Center =
				transform->GetPosition() +
				Vector3::Transform(scaledCenter, rotation);

			// 全高から上下の半球半径を除いた残りが、円柱中心線の長さになる。
			const float localHalfSegment =
				(std::max)(
					0.0f,
					m_height * 0.5f - m_radius);
			const float worldHalfSegment =
				localHalfSegment * absoluteScale.y;
			m_capsule.PointA =
				m_capsule.Center -
				m_capsule.Axis * worldHalfSegment;
			m_capsule.PointB =
				m_capsule.Center +
				m_capsule.Axis * worldHalfSegment;

			const Vector3 aabbExtents(
				std::abs(m_capsule.Axis.x) * worldHalfSegment +
					m_capsule.Radius,
				std::abs(m_capsule.Axis.y) * worldHalfSegment +
					m_capsule.Radius,
				std::abs(m_capsule.Axis.z) * worldHalfSegment +
					m_capsule.Radius);
			m_aabb.Min = m_capsule.Center - aabbExtents;
			m_aabb.Max = m_capsule.Center + aabbExtents;
			m_hasValidBounds = true;
			return true;
		}

		bool CapsuleCollider::RefreshModelBounds()
		{
			if (!m_modelRenderer) {
				return false;
			}

			const std::shared_ptr<Resource::ModelResource>& model =
				m_modelRenderer->GetModel();
			if (!model || !model->IsLoaded() || !model->HasBounds()) {
				if (!m_hasReportedAutoFitError) {
					LogError("ModelRendererに有効なモデル境界がないため、CapsuleColliderを自動調整できません。");
					m_hasReportedAutoFitError = true;
				}
				m_fittedModel.reset();
				return false;
			}

			const Resource::ModelBounds& bounds = model->GetBounds();
			// XZの大きい方を直径に使い、モデル全体を横方向へ包む。
			const float fittedRadius =
				(std::max)(
					std::abs(bounds.Size.x),
					std::abs(bounds.Size.z)) *
				0.5f;
			if (fittedRadius <= BoundsEpsilon) {
				if (!m_hasReportedAutoFitError) {
					LogError("モデル境界にCapsuleCollider用の横幅がありません。");
					m_hasReportedAutoFitError = true;
				}
				m_fittedModel.reset();
				return false;
			}

			const std::shared_ptr<Resource::ModelResource> fittedModel =
				m_fittedModel.lock();
			if (fittedModel.get() != model.get()) {
				SetRadius(fittedRadius);
				SetHeight((std::max)(
					std::abs(bounds.Size.y),
					fittedRadius * 2.0f));
				SetCenter(bounds.Center);
				m_fittedModel = model;
			}

			m_hasReportedAutoFitError = false;
			return true;
		}

		void CapsuleCollider::Reflect(Reflection::PropertyVisitor& visitor)
		{
			visitor.Text("半径", Reflection::FormatFloat(m_radius));
			visitor.Text("高さ", Reflection::FormatFloat(m_height));
			visitor.Text("中心", Reflection::FormatVector(m_center));
			Collider::Reflect(visitor);
		}
	} // namespace Component
} // namespace Engine
