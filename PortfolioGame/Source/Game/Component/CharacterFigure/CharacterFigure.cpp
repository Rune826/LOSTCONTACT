#include "CharacterFigure.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../EnemyController/EnemyController.h"
#include "../PlayerController/PlayerController.h"
#include "../../../Engine/Component/Animator/Animator.h"
#include "../../../Engine/Component/ModelRenderer/ModelRenderer.h"
#include "../../../Engine/Component/SkinnedModelRenderer/SkinnedModelRenderer.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Resource/Animation/AnimationClipResource.h"
#include "../../../Engine/Resource/Model/SkinnedModelResource.h"
#include "../../../Engine/Utility/Debug.h"

namespace Game {
	namespace Component {
		namespace {
			using Engine::Component::Animator;

			// Mixamoの骨格の骨の名前。頭の上・右手・上半身の付け根（ここから先が上半身）。
			constexpr const char* HeadTopBone = "mixamorig:HeadTop_End";
			constexpr const char* HeadBone = "mixamorig:Head";
			constexpr const char* RightHandBone = "mixamorig:RightHand";
			constexpr const char* UpperBodyBone = "mixamorig:Spine";

			// これより速く動いていれば歩いているとみなす（units/s）。押し合いでわずかに動いた時は歩かない。
			constexpr float MovingSpeedThreshold = 8.0f;
			// 1フレームでこれより速く動いたら、置き直し（リトライや自己検証）とみなして速さを0として扱う。
			constexpr float TeleportSpeed = 400.0f;
			// 再生の速さを決める速さは、1フレームごとの揺れを均す（この秒数でほぼ追いつく）。
			constexpr float SpeedSmoothingSeconds = 0.08f;
			// 再生の速さの範囲。実際の速さがモーションの自然な速さと大きく違っても、止まって見えたり早回しになり過ぎたりしないようにする。
			constexpr float MinPlaybackSpeed = 0.25f;
			constexpr float MaxPlaybackSpeed = 3.0f;
			// 眠っている間の体の暗さ。
			constexpr float SleepingColorScale = 0.45f;
			// 影は床（Y=0）と重ならないよう、少しだけ浮かせる。
			constexpr float ShadowLift = 0.6f;
			// カバーの体の広がりを骨の位置から測る時に足す、骨から体の表面までの厚み（ワールド単位）。
			// 前後に一番出るのは手足の先の骨（つま先・指先）で、そこは表面のすぐ内側にあるので、薄い厚みで足りる。
			// 胴の厚みは、カバー側が当たり判定の半径を下限にするので、ここでは見なくてよい。
			constexpr float BodyThickness = 2.0f;

			float Approach(float current, float target, float step) noexcept
			{
				return current < target
					? (std::min)(target, current + step)
					: (std::max)(target, current - step);
			}
		}

		CharacterFigure::CharacterFigure(
			Engine::Component::SkinnedModelRenderer* model,
			Engine::Component::Animator* animator,
			Engine::Component::ModelRenderer* shadow,
			Engine::Component::ModelRenderer* weapon,
			Clips clips,
			float height) noexcept
			: m_model(model),
			m_animator(animator),
			m_shadow(shadow),
			m_weapon(weapon),
			m_clips(std::move(clips)),
			m_height(height > 0.0f ? height : 90.0f)
		{
		}

		void CharacterFigure::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_transform || !m_model || !m_model->IsReady() || !m_animator || !m_clips.Idle) {
				Engine::LogError("CharacterFigureには、Transform・読み込めたスキンモデル・Animator・待機のモーションが必要です。");
				SetActive(false);
				return;
			}

			m_headTopBone = m_animator->FindBone(HeadTopBone);
			if (m_headTopBone < 0) {
				m_headTopBone = m_animator->FindBone(HeadBone);
			}
			m_rightHandBone = m_animator->FindBone(RightHandBone);

			// 立って待機している時の頭の上が、指定の背丈になるようにモデルを縮める。
			// TransformのScaleは1のままにし、見た目だけの追加行列で合わせる（当たり判定などへ影響させない）。
			Animator::PlayOptions immediate;
			immediate.FadeSeconds = 0.0f;
			immediate.Restart = true;
			m_animator->Play(m_clips.Idle, immediate);
			m_animator->Evaluate();
			const float idleHeadTop = m_headTopBone >= 0
				? m_animator->GetBoneModelMatrix(m_headTopBone).Translation().y
				: m_model->GetModel()->GetBounds().Max.y;
			m_scale = idleHeadTop > 0.0f ? m_height / idleHeadTop : 1.0f;
			m_model->SetModelOffset(MakeModelOffset());

			MeasureCoverExtents();

			// レイヤーは後に足した物が上に重なる。腰を落とす混ぜ込み（全身）の上に、構え（上半身）を重ねる。
			if (m_clips.CrouchIdle) {
				m_coverLayer = m_animator->AddLayer(m_model->GetModel()->GetBones().front().Name);
				if (m_coverLayer >= 0) {
					m_animator->Play(m_clips.CrouchIdle, immediate, m_coverLayer);
				}
			}
			if (m_clips.Aim) {
				m_upperLayer = m_animator->AddLayer(UpperBodyBone);
				if (m_upperLayer >= 0) {
					m_animator->Play(m_clips.Aim, immediate, m_upperLayer);
				}
			}

			// 生成直後の1フレーム目から、立って待機している姿勢で描く。
			m_animator->Play(m_clips.Idle, immediate);
			m_animator->Evaluate();
			if (m_shadow) {
				m_shadow->SetPoseOffset(Engine::Matrix4x4::CreateTranslation(0.0f, ShadowLift, 0.0f));
			}
			ApplyVisibility();
			UpdateAttachments();
		}

		void CharacterFigure::Uninit()
		{
			m_model = nullptr;
			m_animator = nullptr;
			m_shadow = nullptr;
			m_weapon = nullptr;
			m_transform = nullptr;
			m_player = nullptr;
			m_enemy = nullptr;
			m_clips = {};
		}

		Engine::Matrix4x4 CharacterFigure::MakeModelOffset() const noexcept
		{
			// Mixamoのモデルは左手座標系へ直すと-Zを向くので、GameObjectの前（+Z）を向くよう半回転させる。
			return Engine::Matrix4x4::CreateScale(m_scale) * Engine::Matrix4x4::CreateRotationY(Engine::PI);
		}

		void CharacterFigure::LateUpdate(float deltaTime)
		{
			if (!m_transform || !m_animator || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			// 押し戻し後に実際に動いた水平距離から、速さを決める。
			const Engine::Vector3 position = m_transform->GetPosition();
			float distance = 0.0f;
			if (m_hasPreviousPosition) {
				distance = Engine::Vector3(position.x - m_previousPosition.x, 0.0f, position.z - m_previousPosition.z).Length();
				if (!std::isfinite(distance) || distance / deltaTime > TeleportSpeed) {
					distance = 0.0f;
				}
			}
			m_previousPosition = position;
			m_hasPreviousPosition = true;
			const float speed = distance / deltaTime;
			m_smoothedSpeed += (speed - m_smoothedSpeed) * (1.0f - std::exp(-deltaTime / SpeedSmoothingSeconds));

			const MotionTargets targets = ReadTargets(speed);
			const float step = deltaTime / (std::max)(m_tuning.BlendSeconds, 0.001f);
			m_aim = Approach(m_aim, targets.Aim, step);
			m_cover = Approach(m_cover, targets.Cover, step);

			// 全身のモーション。歩き・走りは、モーションの自然な速さと実際の速さの比で再生の速さを決める（足を滑らせない）。
			bool isLocomotion = false;
			const Clip& baseClip = SelectBaseClip(targets, isLocomotion);
			Animator::PlayOptions options;
			options.FadeSeconds = m_tuning.BlendSeconds;
			const float naturalSpeed = isLocomotion ? GetNaturalSpeed(baseClip) : 0.0f;
			if (naturalSpeed > 0.0f) {
				options.Speed = std::clamp(m_smoothedSpeed / naturalSpeed, MinPlaybackSpeed, MaxPlaybackSpeed);
				m_motionGroundSpeed = naturalSpeed * options.Speed;
			}
			else {
				m_motionGroundSpeed = 0.0f;
			}
			m_animator->Play(baseClip, options);

			// 重ねるモーションの強さ。カバー中は立ちへしゃがみ待機を少し混ぜて腰を落とし、構え中は上半身を構えのモーションにする。
			if (m_coverLayer >= 0) {
				m_animator->SetLayerWeight(m_coverLayer, m_cover * std::clamp(m_tuning.CoverCrouchDepth, 0.0f, 1.0f));
			}
			if (m_upperLayer >= 0) {
				m_animator->SetLayerWeight(m_upperLayer, m_aim);
			}

			// 眠っている間は体を暗くする（企画書「見た目（初版の値）」）。
			if (targets.IsSleeping != m_isSleeping) {
				m_isSleeping = targets.IsSleeping;
				const float tint = m_isSleeping ? SleepingColorScale : 1.0f;
				m_model->SetColorTint(Engine::Color(tint, tint, tint, 1.0f));
			}

			ApplyVisibility();
			UpdateAttachments();
		}

		void CharacterFigure::SetVisible(bool visible) noexcept
		{
			m_isVisible = visible;
			ApplyVisibility();
		}

		CharacterFigure::MotionTargets CharacterFigure::ReadTargets(float horizontalSpeed) const noexcept
		{
			MotionTargets targets;
			const bool moving = horizontalSpeed > MovingSpeedThreshold;
			if (m_player) {
				targets.IsCrouching = m_player->IsCrouching();
				targets.IsRunning = m_player->IsRunning();
				targets.IsMoving = moving;
				targets.Aim = m_player->IsAiming() ? 1.0f : 0.0f;
				// 低い物陰ではもともとしゃがんでいる。構え中は腰を落とさず、立って（または低い物陰から立ち上がって）狙う。
				targets.Cover = m_player->IsInCover() && !targets.IsCrouching && !m_player->IsAiming() ? 1.0f : 0.0f;
			}
			else if (m_enemy) {
				targets.IsSleeping = m_enemy->IsSleeping();
				targets.IsRunning = m_enemy->GetState() == EnemyController::State::Chase;
				targets.IsMoving = moving && !targets.IsSleeping;
			}
			return targets;
		}

		const CharacterFigure::Clip& CharacterFigure::SelectBaseClip(
			const MotionTargets& targets, bool& outIsLocomotion) const noexcept
		{
			outIsLocomotion = false;
			if (targets.IsSleeping) {
				return m_clips.Sleep ? m_clips.Sleep : m_clips.Idle;
			}
			if (targets.IsCrouching) {
				if (targets.IsMoving && m_clips.CrouchWalk) {
					outIsLocomotion = true;
					return m_clips.CrouchWalk;
				}
				if (m_clips.CrouchIdle) {
					return m_clips.CrouchIdle;
				}
			}
			if (targets.IsMoving) {
				if (targets.IsRunning && m_clips.Run) {
					outIsLocomotion = true;
					return m_clips.Run;
				}
				if (m_clips.Walk) {
					outIsLocomotion = true;
					return m_clips.Walk;
				}
			}
			return m_clips.Idle;
		}

		float CharacterFigure::GetNaturalSpeed(const Clip& clip) const noexcept
		{
			if (!clip || clip->GetDuration() <= 0.0f) {
				return 0.0f;
			}
			// クリップが1周で進む距離（読み込み時に取り除いた前進ぶん）÷ 1周の秒数。
			return clip->GetRootTravel().Length() * m_scale / clip->GetDuration();
		}

		void CharacterFigure::ApplyVisibility()
		{
			if (m_model) {
				m_model->SetActive(m_isVisible);
			}
			if (m_shadow) {
				m_shadow->SetActive(m_isVisible);
			}
			if (m_weapon) {
				// 麻酔銃は、構えている間だけ右手に持つ。
				m_weapon->SetActive(m_isVisible && m_aim >= 0.5f && m_rightHandBone >= 0);
			}
		}

		void CharacterFigure::UpdateAttachments()
		{
			if (!m_animator) {
				return;
			}
			// 自己検証が見た目の背丈を確かめられるよう、頭の上の高さを残す。
			if (m_headTopBone >= 0) {
				m_headTopHeight = m_animator->GetBoneModelMatrix(m_headTopBone).Translation().y * m_scale;
			}
			// 麻酔銃を右手の骨に付ける。銃の形 → 手から見た向きと位置 → 手の骨 → モデルの縮尺と向き、の順に掛ける。
			if (m_weapon && m_rightHandBone >= 0) {
				const Engine::Matrix4x4 grip =
					Engine::Matrix4x4::CreateFromYawPitchRoll(
						m_tuning.WeaponEuler.y, m_tuning.WeaponEuler.x, m_tuning.WeaponEuler.z) *
					Engine::Matrix4x4::CreateTranslation(m_tuning.WeaponOffset);
				m_weapon->SetPoseOffset(
					m_weaponShape * grip * m_animator->GetBoneModelMatrix(m_rightHandBone) * MakeModelOffset());
			}
		}

		void CharacterFigure::MeasureCoverExtents()
		{
			// 止まっている姿勢（待機・しゃがみ待機）の骨の位置から、体の前後の一番遠い所を測る。
			// モデルは-Zが前。手足の先まで、すべての骨を見る。
			const std::size_t boneCount = m_model->GetModel()->GetBones().size();
			const auto measure = [&](const Clip& clip) {
				Animator::PlayOptions immediate;
				immediate.FadeSeconds = 0.0f;
				immediate.Restart = true;
				m_animator->Play(clip, immediate);
				m_animator->Evaluate();
				CoverExtent extent;
				for (std::size_t bone = 0; bone < boneCount; ++bone) {
					const float z = m_animator->GetBoneModelMatrix(static_cast<int>(bone)).Translation().z;
					extent.Front = (std::max)(extent.Front, -z);
					extent.Back = (std::max)(extent.Back, z);
				}
				extent.Front = extent.Front * m_scale + BodyThickness;
				extent.Back = extent.Back * m_scale + BodyThickness;
				return extent;
			};
			m_standExtent = measure(m_clips.Idle);
			m_crouchExtent = m_clips.CrouchIdle ? measure(m_clips.CrouchIdle) : m_standExtent;
		}

		CharacterFigure::CoverExtent CharacterFigure::GetCoverExtent(bool wallOnRight, bool crouching) const noexcept
		{
			(void)wallOnRight;	// モーションは壁の側で姿勢を変えないので、左右で同じ
			if (crouching) {
				return m_crouchExtent;
			}
			// 高い壁では、立ちへしゃがみ待機を混ぜて腰を落としている。広がりも同じ割合で混ぜる。
			const float depth = std::clamp(m_tuning.CoverCrouchDepth, 0.0f, 1.0f);
			return {
				m_standExtent.Front + (m_crouchExtent.Front - m_standExtent.Front) * depth,
				m_standExtent.Back + (m_crouchExtent.Back - m_standExtent.Back) * depth };
		}

		void CharacterFigure::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			visitor.Float("blendSeconds", "モーションを混ぜる秒数", m_tuning.BlendSeconds, { 0.01f, 0.5f, "%.2f" });
			visitor.Float("coverCrouchDepth", "カバーの腰の深さ", m_tuning.CoverCrouchDepth, { 0.0f, 1.0f, "%.2f" });
			// 麻酔銃を持つ人型（プレイヤー）だけ、持ち方を出す。
			if (m_weapon && visitor.BeginGroup("麻酔銃の持ち方")) {
				visitor.Vec3("weaponOffset", "右手からの位置", m_tuning.WeaponOffset, { -40.0f, 40.0f, "%.1f" });
				// 角度は、ほかの調整値と同じく度で出す（中ではラジアンで持つ）。
				visitor.Angle("weaponPitch", "向き（縦）", m_tuning.WeaponEuler.x, -180.0f, 180.0f);
				visitor.Angle("weaponYaw", "向き（横）", m_tuning.WeaponEuler.y, -180.0f, 180.0f);
				visitor.Angle("weaponRoll", "向き（ひねり）", m_tuning.WeaponEuler.z, -180.0f, 180.0f);
				visitor.EndGroup();
			}
		}
	} // namespace Component
} // namespace Game
