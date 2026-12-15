//! @file BoxCollider.cpp
//! @brief BoxColliderの実装

#include "BoxCollider.h"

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
				//! 体積のない箱を有効な衝突形状として扱わないためのしきい値。
				constexpr float BoundsEpsilon = 1.0e-6f;
		}

		//----------------------------------------------------------------------------
		//! 大きさと中心を指定して作る。
		//----------------------------------------------------------------------------
		BoxCollider::BoxCollider(
			const Vector3& size,
			const Vector3& center) noexcept
			: m_center(center)
		{
			SetSize(size);
		}

		//----------------------------------------------------------------------------
		//! ModelRendererのモデル全体を包むサイズと中心へ自動調整する。
		//! @detail 大きさと中心は、SyncBoundsのたびにモデルの境界から取り直す（モデルが同じなら前回の値を使う）。
		//----------------------------------------------------------------------------
		BoxCollider::BoxCollider(
			ModelRenderer* modelRenderer) noexcept
			: m_modelRenderer(modelRenderer),
			m_useModelBounds(true)
		{
		}

		//----------------------------------------------------------------------------
		//! ColliderManagerへ登録し、自動調整なら合わせるModelRendererを確かめる。
		//! @detail ModelRendererがnullptrか、別のGameObjectの物なら、エラーを出して境界を作らないようにする。
		//----------------------------------------------------------------------------
		void BoxCollider::Init()
		{
			Collider::Init();

			// 明示サイズならTransform同期だけでよく、ModelRendererの検証は不要。
			if (!m_useModelBounds) {
				return;
			}
			if (!m_modelRenderer) {
				m_isAutoFitTargetValid = false;
				LogError("BoxColliderの自動フィット対象ModelRendererがnullptrです。");
				return;
			}
			if (!m_owner || m_modelRenderer->GetOwner() != m_owner) {
				m_isAutoFitTargetValid = false;
				LogError("BoxColliderとModelRendererは同じGameObjectへ追加してください。");
				return;
			}

			RefreshModelBounds();
		}

		//----------------------------------------------------------------------------
		//! ColliderManagerから外し、ModelRendererとモデルへの参照を手放す。
		//----------------------------------------------------------------------------
		void BoxCollider::Uninit()
		{
			Collider::Uninit();
			m_fittedModel.reset();
			m_modelRenderer = nullptr;
			m_hasValidBounds = false;
		}

		//----------------------------------------------------------------------------
		//! 大きさを設定する。
		//! @detail 負の成分は絶対値にする。
		//----------------------------------------------------------------------------
		void BoxCollider::SetSize(const Vector3& size) noexcept
		{
			m_size = Vector3(
				std::abs(size.x),
				std::abs(size.y),
				std::abs(size.z));
		}

		//----------------------------------------------------------------------------
		//! 現在のTransformからワールド境界を再計算する。
		//! @detail 大きさにTransformの拡大率を掛け、回転と位置で中心と3軸を決めてから、全体を包むAABBを作る。
		//! 作れなかった時は、HasValidBoundsをfalseにする。
		//----------------------------------------------------------------------------
		bool BoxCollider::SyncBounds()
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

			// 符号付きScaleはCenterの反転へ使い、幅には絶対値を使う。
			const Vector3 scale = transform->GetScale();
			const Vector3 absoluteScale(
				std::abs(scale.x),
				std::abs(scale.y),
				std::abs(scale.z));
			m_obb.HalfExtents = Vector3(
				m_size.x * absoluteScale.x * 0.5f,
				m_size.y * absoluteScale.y * 0.5f,
				m_size.z * absoluteScale.z * 0.5f);

			if (m_obb.HalfExtents.x <= BoundsEpsilon ||
				m_obb.HalfExtents.y <= BoundsEpsilon ||
				m_obb.HalfExtents.z <= BoundsEpsilon) {
				m_hasValidBounds = false;
				return false;
			}

			const Quaternion rotation = transform->GetRotation();
			m_obb.Axis[0] =
				Vector3::Transform(Vector3::UnitX, rotation);
			m_obb.Axis[1] =
				Vector3::Transform(Vector3::UnitY, rotation);
			m_obb.Axis[2] =
				Vector3::Transform(Vector3::UnitZ, rotation);
			for (Vector3& axis : m_obb.Axis) {
				axis.Normalize();
			}

			const Vector3 scaledCenter(
				m_center.x * scale.x,
				m_center.y * scale.y,
				m_center.z * scale.z);
			m_obb.Center =
				transform->GetPosition() +
				Vector3::Transform(scaledCenter, rotation);

			// OBBの各軸をワールド軸へ投影し、全体を包むAABBを作る。
			const Vector3 aabbExtents(
				std::abs(m_obb.Axis[0].x) * m_obb.HalfExtents.x +
					std::abs(m_obb.Axis[1].x) * m_obb.HalfExtents.y +
					std::abs(m_obb.Axis[2].x) * m_obb.HalfExtents.z,
				std::abs(m_obb.Axis[0].y) * m_obb.HalfExtents.x +
					std::abs(m_obb.Axis[1].y) * m_obb.HalfExtents.y +
					std::abs(m_obb.Axis[2].y) * m_obb.HalfExtents.z,
				std::abs(m_obb.Axis[0].z) * m_obb.HalfExtents.x +
					std::abs(m_obb.Axis[1].z) * m_obb.HalfExtents.y +
					std::abs(m_obb.Axis[2].z) * m_obb.HalfExtents.z);

			m_aabb.Min = m_obb.Center - aabbExtents;
			m_aabb.Max = m_obb.Center + aabbExtents;
			m_hasValidBounds = true;
			return true;
		}

		//----------------------------------------------------------------------------
		//! ModelRendererの共有モデルが差し替わった場合だけ、ローカル境界を再取得する。
		//! @detail 使えない間のエラーは1回だけログへ出す（使えるようになったら、また出せるように戻す）。
		//----------------------------------------------------------------------------
		bool BoxCollider::RefreshModelBounds()
		{
			if (!m_modelRenderer) {
				return false;
			}

			const std::shared_ptr<Resource::ModelResource>& model =
				m_modelRenderer->GetModel();
			if (!model || !model->IsLoaded() || !model->HasBounds()) {
				if (!m_hasReportedAutoFitError) {
					LogError("ModelRendererに有効なモデル境界がないため、BoxColliderを自動調整できません。");
					m_hasReportedAutoFitError = true;
				}
				m_fittedModel.reset();
				return false;
			}

			const Resource::ModelBounds& bounds = model->GetBounds();
			if (bounds.Size.x <= BoundsEpsilon ||
				bounds.Size.y <= BoundsEpsilon ||
				bounds.Size.z <= BoundsEpsilon) {
				if (!m_hasReportedAutoFitError) {
					LogError("モデル境界に体積がないため、BoxColliderを自動調整できません。");
					m_hasReportedAutoFitError = true;
				}
				m_fittedModel.reset();
				return false;
			}

			// 同じ共有モデルなら前回取得したSizeとCenterを再利用する。
			const std::shared_ptr<Resource::ModelResource> fittedModel =
				m_fittedModel.lock();
			if (fittedModel.get() != model.get()) {
				SetSize(bounds.Size);
				SetCenter(bounds.Center);
				m_fittedModel = model;
			}

			m_hasReportedAutoFitError = false;
			return true;
		}

		//----------------------------------------------------------------------------
		//! 大きさと中心を、表示だけの値としてvisitorへ渡す。
		//! @detail モデルに合わせる時は、大きさの代わりにその事を出し、中心は出さない。最後に基底の値を足す。
		//----------------------------------------------------------------------------
		void BoxCollider::Reflect(Reflection::PropertyVisitor& visitor)
		{
			visitor.Text("大きさ", m_useModelBounds ? "モデルに合わせる" : Reflection::FormatVector(m_size));
			if (!m_useModelBounds) {
				visitor.Text("中心", Reflection::FormatVector(m_center));
			}
			Collider::Reflect(visitor);
		}
	} // namespace Component
} // namespace Engine
