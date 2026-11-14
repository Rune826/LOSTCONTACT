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
#include "../../../Engine/Utility/Easing.h"

namespace Game {
	namespace Component {
		namespace {
			using Engine::Component::Animator;

			// Mixamoの骨格の骨の名前。頭の上・右手・上半身の付け根（ここから先が上半身）。
			constexpr const char* HeadTopBone = "mixamorig:HeadTop_End";
			constexpr const char* HeadBone = "mixamorig:Head";
			constexpr const char* RightHandBone = "mixamorig:RightHand";
			constexpr const char* LeftArmBone = "mixamorig:LeftArm";
			constexpr const char* LeftForeArmBone = "mixamorig:LeftForeArm";
			constexpr const char* LeftHandBone = "mixamorig:LeftHand";
			constexpr const char* UpperBodyBone = "mixamorig:Spine";
			// 腕（肩から先）の付け根と、足の運びを測る足。
			constexpr const char* LeftShoulderBone = "mixamorig:LeftShoulder";
			constexpr const char* RightShoulderBone = "mixamorig:RightShoulder";
			constexpr const char* LeftFootBone = "mixamorig:LeftFoot";
			constexpr const char* RightFootBone = "mixamorig:RightFoot";
			// 脚（太ももから先）の付け根と、膝。這う動きで、曲がらない側の脚へ、曲がる側の動きを左右反転して当てる。
			constexpr const char* LeftUpLegBone = "mixamorig:LeftUpLeg";
			constexpr const char* RightUpLegBone = "mixamorig:RightUpLeg";
			constexpr const char* LeftLegBone = "mixamorig:LeftLeg";
			constexpr const char* RightLegBone = "mixamorig:RightLeg";
			// 這う動きで、左右を映した側の膝を、床からこれより上（ワールド単位）に保つ（映した元の側の膝は、床から約3.5〜5）。
			constexpr float ProneKneeFloor = 3.5f;
			// 歩きの足の運びを測る時に、1周を何か所で見るか。
			constexpr int StridePhaseSamples = 64;

			// これより速く動いていれば歩いているとみなす（units/s）。押し合いでわずかに動いた時は歩かない。
			constexpr float MovingSpeedThreshold = 8.0f;
			// 1フレームでこれより速く動いたら、置き直し（リトライや自己検証）とみなして速さを0として扱う。
			constexpr float TeleportSpeed = 400.0f;
			// 再生の速さの範囲。実際の速さがモーションの自然な速さと大きく違っても、止まって見えたり早回しになり過ぎたりしないようにする。
			constexpr float MinPlaybackSpeed = 0.25f;
			constexpr float MaxPlaybackSpeed = 3.0f;
			// モデルの座標（左手座標系へ直した後）での向き。体の前は-Z、体の右は-X、体の左は+X。
			const Engine::Vector3 ModelForward(0.0f, 0.0f, -1.0f);
			const Engine::Vector3 ModelRight(-1.0f, 0.0f, 0.0f);
			const Engine::Vector3 ModelLeft(1.0f, 0.0f, 0.0f);
			// 眠っている間の体の暗さ。
			constexpr float SleepingColorScale = 0.45f;
			// カバーの体の広がりを骨の位置から測る時に足す、骨から体の表面までの厚み（ワールド単位）。
			// 前後に一番出るのは手足の先の骨（つま先・指先）で、そこは表面のすぐ内側にあるので、薄い厚みで足りる。
			// 胴の厚みは、カバー側が当たり判定の半径を下限にするので、ここでは見なくてよい。
			constexpr float BodyThickness = 2.0f;
			// 背中を壁に付けている度合いを移す、ばねの秒数（体を回す秒数に対する割合）。ばねは秒数の約2倍で9割がた着くので、半分にする。
			constexpr float CoverPoseSmoothScale = 0.5f;
			// 背中を付けている度合いが、向かう先に着いたとみなす差。これより近ければ、ぴったり合わせる。
			constexpr float CoverPoseEpsilon = 0.002f;
			// 伏せた体を前後へずらす時に、ずらし量を追う速さ（ワールド単位/秒）。上限30を約0.25秒で動く。
			constexpr float ProneShiftSpeed = 120.0f;
			// 伏せた体の前後の長さを、伏せた待機・這う動きの1周の何か所で測るか。
			constexpr int ProneExtentSamples = 32;
			// 向きのベクトルを、長さ0とみなす長さの2乗。
			constexpr float DirectionEpsilon = 1.0e-8f;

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
			Engine::Component::ModelRenderer* weapon,
			Clips clips,
			float height) noexcept
			: m_model(model),
			m_animator(animator),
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
			m_leftArmBone = m_animator->FindBone(LeftArmBone);
			m_leftForeArmBone = m_animator->FindBone(LeftForeArmBone);
			m_leftHandBone = m_animator->FindBone(LeftHandBone);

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

			// レイヤーは後に足した物が上に重なる。腰を落とす混ぜ込み（全身）の上に素手の腕を、その上に構え（上半身）を重ねる。
			if (m_clips.CrouchIdle) {
				m_coverLayer = m_animator->AddLayer(m_model->GetModel()->GetBones().front().Name);
				if (m_coverLayer >= 0) {
					m_animator->Play(m_clips.CrouchIdle, immediate, m_coverLayer);
				}
			}
			// しゃがみのモーションはライフルを両手で持つ腕なので、しゃがむ人型には、両肩から先を素手の腕で上書きするレイヤーを足す。
			if (m_clips.CrouchIdle || m_clips.CrouchWalk) {
				m_leftArmLayer = m_animator->AddLayer(LeftShoulderBone);
				m_rightArmLayer = m_animator->AddLayer(RightShoulderBone);
				for (const int layer : { m_leftArmLayer, m_rightArmLayer }) {
					if (layer >= 0) {
						m_animator->Play(m_clips.Idle, immediate, layer);
					}
				}
			}
			if (m_clips.Aim) {
				// 上半身は、構えのモーションを単独で再生した時の向きを保つ。しゃがんだ脚の上でも、腰の傾きにつられず、
				// 立って構えた時と同じ向きで前を狙う（腰から見た角度のまま重ねると、しゃがんだ時に体が後ろへ反って腕が上を向く）。
				m_upperLayer = m_animator->AddLayer(UpperBodyBone, true);
				if (m_upperLayer >= 0) {
					m_animator->Play(m_clips.Aim, immediate, m_upperLayer);
				}
			}

			MeasureCoverExtents();
			m_walkStridePhase = MeasureStridePhase(m_clips.Walk);
			m_crouchWalkStridePhase = MeasureStridePhase(m_clips.CrouchWalk);
			SetupProneLegMirror();
			SetupProneArms();

			// 生成直後の1フレーム目から、立って待機している姿勢で描く。
			m_animator->Play(m_clips.Idle, immediate);
			m_animator->Evaluate();
			ApplyVisibility();
			UpdateAttachments();
		}

		void CharacterFigure::Uninit()
		{
			m_model = nullptr;
			m_animator = nullptr;
			m_weapon = nullptr;
			m_transform = nullptr;
			m_player = nullptr;
			m_enemy = nullptr;
			m_clips = {};
		}

		Engine::Matrix4x4 CharacterFigure::MakeModelOffset() const noexcept
		{
			// Mixamoのモデルは左手座標系へ直すと-Zを向くので、GameObjectの前（+Z）を向くよう半回転させる。
			// 背中を壁に付けている間は、さらに壁と反対の向きへ回し（Transformは壁に沿って進む向きのまま）、壁の方へ寄せる。
			// 寄せる向きは、Transformから見た壁のある向き（止まっている時は真横。向きを変える途中は、Transformが回るにつれて後ろへ回る）。
			// 背中を付けている度合いで、寄せる量を増やす。
			// 伏せている間は、前後の壁に収まるよう、体の向き（Transformの+Z）の前後へずらす（PlayerController::GetProneBodyShift）。
			return Engine::Matrix4x4::CreateScale(m_scale) *
				Engine::Matrix4x4::CreateRotationY(Engine::PI + m_coverYaw) *
				Engine::Matrix4x4::CreateTranslation(
					m_coverWallDirection * (m_coverPose * m_coverWallShift) + Engine::Vector3(0.0f, 0.0f, m_proneShift));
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
			if (m_smoothedSpeed <= MovingSpeedThreshold && speed > MovingSpeedThreshold) {
				// 動き出した瞬間は、均さずに今の速さから始める。0から均すと、追いつくまでの間だけ再生が遅くなり、足が滑る。
				m_smoothedSpeed = speed;
			}
			else {
				m_smoothedSpeed += (speed - m_smoothedSpeed) *
					(1.0f - std::exp(-deltaTime / (std::max)(m_tuning.SpeedSmoothingSeconds, 0.001f)));
			}

			const MotionTargets targets = ReadTargets(speed);
			const float step = deltaTime / (std::max)(m_tuning.BlendSeconds, 0.001f);
			m_aim = Approach(m_aim, targets.Aim, step);
			// 左手を銃へ添える度合い。銃を手に持っている間（プレイヤーは構えている間、警備兵は起きている間）だけ添える。
			const bool holdsWeapon = m_weapon && ((m_isWeaponAlwaysHeld && !targets.IsSleeping) || targets.Aim > 0.5f);
			m_support = Approach(m_support, holdsWeapon ? 1.0f : 0.0f, step);
			// 腰を落とす度合いは、カバーの秒数で移す（カバーに入る・出る、止まる・歩き出すのたびに変わる）。
			m_cover = Approach(m_cover, targets.Cover, deltaTime / (std::max)(m_tuning.CoverBlendSeconds, 0.001f));

			// 全身のモーション。歩き・走りは、モーションの自然な速さと実際の速さの比で再生の速さを決める（足を滑らせない）。
			bool isLocomotion = false;
			bool isCoverPose = false;
			// 伏せる・起きる途中は、その移り変わりのモーションを、操作側が決めた秒数で再生し終えるよう、速さを合わせて1回だけ再生する。
			const bool isTransition = targets.TransitionClip && *targets.TransitionClip && targets.TransitionSeconds > 0.0f;
			const Clip& baseClip = isTransition ? *targets.TransitionClip : SelectBaseClip(targets, isLocomotion, isCoverPose);
			Animator::PlayOptions options;
			// カバー中（と、カバーを出たフレーム）の切り替えは、ふだんより長い秒数で混ぜる。背中を付けた姿勢・歩き・反対向きの姿勢は
			// 互いに大きく違うので、ふだんの秒数（約0.1秒）では、向きを変えるたびに姿勢がぱっと替わって見える。
			options.FadeSeconds = (targets.IsInCover || m_wasInCover) ? m_tuning.CoverBlendSeconds : m_tuning.BlendSeconds;
			// 立ち⇔しゃがみを切り替えた時は、PlayerControllerのしゃがむ・立つ秒数で混ぜる（カメラの高さは、PlayerCameraが別の秒数で移す）。
			// その秒数の間に歩き出しても同じ秒数で混ぜ、腕の上書きも同じ速さで移す。
			// 伏せる・起きる移り変わりと、カバー中（腰を落とす・立ち上がるのはカバーの秒数）は除く。
			const float crouchSeconds = m_player ? m_player->GetCrouchChangeSeconds() : m_tuning.BlendSeconds;
			const bool isStandCrouchChange = targets.IsCrouching != m_wasCrouching && !targets.IsProne && !m_wasProne &&
				!isTransition && !targets.IsInCover && !m_wasInCover;
			if (isStandCrouchChange) {
				m_crouchBlendRemaining = crouchSeconds;
			}
			else if (targets.IsProne || isTransition || targets.IsInCover) {
				m_crouchBlendRemaining = 0.0f;
			}
			if (m_crouchBlendRemaining > 0.0f) {
				// 0秒（すぐ切り替える）は、混ぜずに切り替える。
				options.FadeSeconds = crouchSeconds;
				m_crouchBlendRemaining -= deltaTime;
			}
			m_wasCrouching = targets.IsCrouching;
			m_wasProne = targets.IsProne;
			m_wasInCover = targets.IsInCover;
			if (isTransition) {
				options.Loop = false;
				options.Speed = baseClip->GetDuration() / targets.TransitionSeconds;
				options.Restart = targets.TransitionKind != m_lastTransitionKind;
			}
			m_lastTransitionKind = targets.TransitionKind;
			const float naturalSpeed = isLocomotion ? GetNaturalSpeed(baseClip) : 0.0f;
			if (naturalSpeed > 0.0f) {
				options.Speed = std::clamp(m_smoothedSpeed / naturalSpeed, MinPlaybackSpeed, MaxPlaybackSpeed);
				m_motionGroundSpeed = naturalSpeed * options.Speed;
			}
			else {
				m_motionGroundSpeed = 0.0f;
			}
			m_animator->Play(baseClip, options);

			// しゃがんでいる間（高い壁で腰を落としている間も）は、ライフルを持つ腕を素手の腕で上書きする。
			// 背中を壁に付けた姿勢・眠りは、そのモーションの腕のまま。構えは、この上に上半身ごと重なる。
			const bool wantsBareArms =
				(targets.IsCrouching || targets.Cover > 0.0f) && !isCoverPose && !targets.IsSleeping && baseClip != m_clips.Run;
			m_bareArms = Approach(m_bareArms, wantsBareArms ? 1.0f : 0.0f,
				deltaTime / (std::max)(options.FadeSeconds, 0.001f));
			UpdateBareArms(baseClip, isLocomotion, options.FadeSeconds, options.Speed);

			// 這っている間は、曲がらない側の脚へ、曲がる側の脚の動きを左右反転・半周ずらしで当てる（両膝を交互に曲げて這う）。
			if (m_proneLegLayer >= 0) {
				const bool isCrawling = baseClip && baseClip == m_clips.ProneForward;
				m_proneLegMirror = Approach(m_proneLegMirror, isCrawling ? 1.0f : 0.0f,
					deltaTime / (std::max)(options.FadeSeconds, 0.001f));
				if (isCrawling) {
					Animator::PlayOptions mirrorOptions;
					mirrorOptions.FadeSeconds = 0.0f;
					mirrorOptions.Speed = options.Speed;
					m_animator->Play(m_clips.ProneForward, mirrorOptions, m_proneLegLayer);
					m_animator->SetTime(m_animator->GetTime(0) + m_clips.ProneForward->GetDuration() * 0.5f, m_proneLegLayer);
				}
			}

			// 匍匐の素手の腕を効かせる度合い。伏せている間は1、伏せる途中は後半で0→1、起きる途中は前半で1→0。
			if (m_proneArmBones[0][0] >= 0) {
				using Transition = PlayerController::PostureTransition;
				const float progress = std::clamp(targets.TransitionProgress, 0.0f, 1.0f);
				if (targets.TransitionKind == static_cast<int>(Transition::ToProne)) {
					m_proneArms = Engine::Easing::SmoothStep(std::clamp(progress * 2.0f - 1.0f, 0.0f, 1.0f));
				}
				else if (targets.TransitionKind != 0) {
					m_proneArms = 1.0f - Engine::Easing::SmoothStep(std::clamp(progress * 2.0f, 0.0f, 1.0f));
				}
				else {
					m_proneArms = Approach(m_proneArms, targets.IsProne ? 1.0f : 0.0f, step);
				}
				// 這っている間は、這う動きの再生位置で手を運ぶ。止まると、止まっている時の置き場所へ寄せる。
				const bool isCrawling = baseClip && baseClip == m_clips.ProneForward;
				m_proneCrawl = Approach(m_proneCrawl, isCrawling ? 1.0f : 0.0f, step * 0.5f);
				if (isCrawling) {
					m_pronePhase = m_animator->GetNormalizedTime(0);
				}
			}

			// 背中を壁に付ける姿勢では、体を壁と反対へ向ける（壁が右なら左へ90°）。顔はモーションが進む向きへ向けている。
			const float turnSeconds = (std::max)(m_tuning.CoverTurnSeconds, 0.001f);
			UpdateCoverYaw(isCoverPose, turnSeconds, deltaTime);
			// 当たり判定の円は壁に付いているが、背中を付けた体の一番後ろは円の縁より内側にあるので、その差だけ壁へ寄せる。
			// 立ちとしゃがみで差が違うので、姿勢が変わった時は同じ時間をかけて変える。
			const float backDepth = targets.IsCrouching ? m_coverCrouchBackDepth : m_coverStandBackDepth;
			const float targetShift = isCoverPose ? (std::max)(0.0f, m_bodyRadius - backDepth) : m_coverWallShift;
			m_coverWallShift = Approach(m_coverWallShift, targetShift, deltaTime / turnSeconds * m_bodyRadius);
			// 伏せた体を前後の壁に収めるずらし量は、一定の速さで追う（壁際で伏せる・向きを変える時に、体が飛ばないように）。
			m_proneShift = Approach(m_proneShift, m_player ? m_player->GetProneBodyShift() : 0.0f, deltaTime * ProneShiftSpeed);
			ApplyBlendState();

			// 眠っている間は体を暗くする（企画書「見た目（初版の値）」）。
			if (targets.IsSleeping != m_isSleeping) {
				m_isSleeping = targets.IsSleeping;
				const float tint = m_isSleeping ? SleepingColorScale : 1.0f;
				m_model->SetColorTint(Engine::Color(tint, tint, tint, 1.0f));
			}

			ApplyVisibility();
			UpdateAttachments();
		}

		void CharacterFigure::UpdateCoverYaw(bool isCoverPose, float turnSeconds, float deltaTime)
		{
			// 背中を付けている度合い。だいたいturnSecondsで着くよう、ばねの秒数はその半分にする（ばねは、秒数の約2倍で9割がた着く）。
			m_coverPose = Engine::Easing::SmoothDamp(
				m_coverPose, isCoverPose ? 1.0f : 0.0f, m_coverPoseVelocity, turnSeconds * CoverPoseSmoothScale, deltaTime);
			if (std::abs((isCoverPose ? 1.0f : 0.0f) - m_coverPose) <= CoverPoseEpsilon) {
				m_coverPose = isCoverPose ? 1.0f : 0.0f;
				m_coverPoseVelocity = 0.0f;
			}

			// 壁の外向きが分からない（プレイヤーでない・まだカバーに入っていない）か、背中を付けていなければ、Transformの向きのまま。
			Engine::Vector3 normal = m_player ? m_player->GetCoverNormal() : Engine::Vector3::Zero;
			normal.y = 0.0f;
			Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
			forward.y = 0.0f;
			if (m_coverPose <= 0.0f || normal.LengthSquared() <= DirectionEpsilon || forward.LengthSquared() <= DirectionEpsilon) {
				m_coverYaw = 0.0f;
				m_hasCoverOutYaw = false;
				return;
			}

			// 壁の外向きのヨー。付け始めは実際の向きから。その後に壁の向きが変わったら（角を回り込んだ瞬間に90°変わる）、近い回り方で寄せる。
			const float normalYaw = std::atan2(normal.x, normal.z);
			if (!m_hasCoverOutYaw) {
				m_coverOutYaw = normalYaw;
				m_hasCoverOutYaw = true;
			}
			else {
				const float maxStep = deltaTime / turnSeconds * 0.5f * Engine::PI;
				m_coverOutYaw = DirectX::XMScalarModAngle(m_coverOutYaw +
					std::clamp(DirectX::XMScalarModAngle(normalYaw - m_coverOutYaw), -maxStep, maxStep));
			}

			// Transformの向きから、壁の外向きまでの角度（+Xへ回すと正）。止まっている時は±90°（壁が右なら左へ90°）。
			// カバーの中で向きを変える時、Transformは壁の外側を通って回る。その間（±90°の内側）は、この角度をそのまま使うので、
			// Transformの回転をちょうど打ち消して、見た目の体は壁の外を向いたままになる（背中が壁から離れない）。
			// 壁の方を向いている時（±90°の外側。構えを離した直後など）は、真後ろで0になるよう折り返す。
			// 真後ろ（±180°）で符号が入れ替わっても、そこは0なので、体が一瞬で裏返らない。
			const float angle = DirectX::XMScalarModAngle(m_coverOutYaw - std::atan2(forward.x, forward.z));
			const float folded = std::abs(angle) <= 0.5f * Engine::PI
				? angle
				: (angle < 0.0f ? -1.0f : 1.0f) * (Engine::PI - std::abs(angle));
			m_coverYaw = m_coverPose * folded;
			// 壁は、外向きの反対にある。
			m_coverWallDirection = Engine::Vector3(-std::sin(angle), 0.0f, -std::cos(angle));
		}

		void CharacterFigure::ApplyBlendState()
		{
			m_model->SetModelOffset(MakeModelOffset());
			// 重ねるモーションの強さ。高い壁に沿って動く間は立ちへしゃがみ待機を少し混ぜて腰を落とし、構え中は上半身を構えのモーションにする。
			// 腰を落とす度合いは、始めと終わりを緩やかにする。
			if (m_coverLayer >= 0) {
				m_animator->SetLayerWeight(
					m_coverLayer, Engine::Easing::SmoothStep(m_cover) * std::clamp(m_tuning.CoverCrouchDepth, 0.0f, 1.0f));
			}
			const float bareArms = Engine::Easing::SmoothStep(m_bareArms) * std::clamp(m_tuning.CrouchBareArms, 0.0f, 1.0f);
			m_animator->SetLayerWeight(m_leftArmLayer, bareArms);
			m_animator->SetLayerWeight(m_rightArmLayer, bareArms);
			m_animator->SetLayerWeight(m_proneLegLayer, Engine::Easing::SmoothStep(m_proneLegMirror));
			m_animator->SetLayerWeight(m_proneFingerLayers[0], Engine::Easing::SmoothStep(m_proneArms));
			m_animator->SetLayerWeight(m_proneFingerLayers[1], Engine::Easing::SmoothStep(m_proneArms));
			if (m_upperLayer >= 0) {
				m_animator->SetLayerWeight(m_upperLayer, m_aim);
			}
			// エディタでモーションを確かめる時も、同じ秒数で混ぜる。
			m_animator->SetPreviewFadeSeconds(m_tuning.BlendSeconds);
		}

		void CharacterFigure::OnEditorValuesChanged()
		{
			if (!m_transform || !m_model || !m_animator) {
				return;
			}
			// LateUpdateの後半と同じ順で、時間を進めずに作り直す（ゲームを止めている間も、変えた値がすぐ見える）。
			ApplyBlendState();
			m_animator->Evaluate();
			ApplyVisibility();
			UpdateAttachments();
		}

		bool CharacterFigure::IsWeaponShown() const noexcept
		{
			return m_weapon && m_weapon->IsActive();
		}

		Engine::Vector3 CharacterFigure::GetWeaponDirection() const noexcept
		{
			if (!m_weapon || !m_transform) {
				return Engine::Vector3::Zero;
			}
			return Engine::Vector3::Transform(m_weaponLocalDirection, m_transform->GetRotation());
		}

		bool CharacterFigure::IsPreviewingAim() const noexcept
		{
			return m_animator && m_clips.Aim && m_animator->IsPreviewing() && m_animator->GetPreviewClip() == m_clips.Aim;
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
				targets.IsProne = m_player->IsProne();
				using Transition = PlayerController::PostureTransition;
				const Transition transition = m_player->GetPostureTransition();
				targets.TransitionKind = static_cast<int>(transition);
				targets.TransitionSeconds = m_player->GetPostureTransitionSeconds(transition);
				targets.TransitionProgress = m_player->GetPostureTransitionProgress();
				// 伏せた所から立つモーションが無ければ、しゃがみへ起きるモーションを使う（起きた後、立ち・走りへ混ぜる）。
				const Clip& proneToStand = m_clips.ProneToStand ? m_clips.ProneToStand : m_clips.ProneToCrouch;
				targets.TransitionClip =
					transition == Transition::ToProne ? &m_clips.CrouchToProne :
					transition == Transition::ProneToCrouch ? &m_clips.ProneToCrouch :
					transition == Transition::ProneToStand ? &proneToStand : nullptr;
				targets.IsRunning = m_player->IsRunning();
				targets.IsMoving = moving;
				targets.Aim = m_player->IsAiming() ? 1.0f : 0.0f;
				// 構え中はカバーの姿勢をやめ、立って（または低い物陰から立ち上がって）狙う。
				targets.IsInCover = m_player->IsInCover() && !m_player->IsAiming();
				if (targets.IsInCover && m_transform) {
					// 壁が体の右（+1）か左（-1）か。体の右は、正面(+Z)を回した向きから求める（PlayerCoverと同じ）。
					const Engine::Vector3 forward =
						Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
					const Engine::Vector3 right(forward.z, 0.0f, -forward.x);
					targets.WallSide = std::clamp((-m_player->GetCoverNormal()).Dot(right), -1.0f, 1.0f);
				}
				// 高い壁のカバーでは腰を落とす。止まっていて背中を付けるモーションがあれば、そちらが腰を落とした姿勢なので混ぜない。
				// 低い物陰ではもともとしゃがんでいる。
				const bool hasCoverPose =
					!targets.IsMoving && SelectCoverClip(targets.IsCrouching, targets.WallSide >= 0.0f) != nullptr;
				targets.Cover = targets.IsInCover && !targets.IsCrouching && !hasCoverPose ? 1.0f : 0.0f;
			}
			else if (m_enemy) {
				targets.IsSleeping = m_enemy->IsSleeping();
				targets.IsRunning = m_enemy->GetState() == EnemyController::State::Chase;
				targets.IsMoving = moving && !targets.IsSleeping;
			}
			return targets;
		}

		const CharacterFigure::Clip& CharacterFigure::SelectCoverClip(bool crouching, bool wallOnRight) const noexcept
		{
			// 壁が体の右にある時は、体を左へ向けて背中を付け、右（進む向き）へ顔を向ける。左にある時はその逆。
			if (crouching) {
				return wallOnRight ? m_clips.CoverCrouchRight : m_clips.CoverCrouchLeft;
			}
			return wallOnRight ? m_clips.CoverStandRight : m_clips.CoverStandLeft;
		}

		const CharacterFigure::Clip& CharacterFigure::SelectBaseClip(
			const MotionTargets& targets, bool& outIsLocomotion, bool& outIsCoverPose) const noexcept
		{
			outIsLocomotion = false;
			outIsCoverPose = false;
			if (targets.IsSleeping) {
				return m_clips.Sleep ? m_clips.Sleep : m_clips.Idle;
			}
			// カバーで止まっている間は、背中を壁に付けた姿勢にする。壁に沿って動く間は、進む向きを向いて歩く（下の通常の選び方）。
			if (targets.IsInCover && !targets.IsMoving) {
				const Clip& coverClip = SelectCoverClip(targets.IsCrouching, targets.WallSide >= 0.0f);
				if (coverClip) {
					outIsCoverPose = true;
					return coverClip;
				}
			}
			// 伏せている間は、這い進む・伏せた待機。無ければ、しゃがみのモーションで代用する。
			if (targets.IsProne) {
				if (targets.IsMoving && m_clips.ProneForward) {
					outIsLocomotion = true;
					return m_clips.ProneForward;
				}
				if (m_clips.ProneIdle) {
					return m_clips.ProneIdle;
				}
			}
			if (targets.IsCrouching || targets.IsProne) {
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
			if (m_weapon) {
				// プレイヤーの麻酔銃は、構えている間だけ右手に持つ（エディタで構えのモーションを確かめている間も出して、持ち方を合わせられるようにする）。
				// 警備兵のライフルは、姿が見えていて起きている間ずっと持つ。眠っている間は出さない
				// （座り込んでうなだれる姿勢では、手に付けたライフルが体や床にめり込む）。
				const bool isHeld = (m_isWeaponAlwaysHeld && !m_isSleeping) || m_aim >= 0.5f || IsPreviewingAim();
				m_weapon->SetActive(m_isVisible && isHeld && m_rightHandBone >= 0);
			}
		}

		void CharacterFigure::UpdateAttachments()
		{
			if (!m_animator) {
				return;
			}
			// 匍匐の脚と腕は、作った姿勢を直接直す（映した側の膝を床の上へ、手のひらを床へ）。
			ClampProneMirroredKnee();
			UpdateProneArms();
			// 自己検証が見た目の背丈を確かめられるよう、頭の上の高さを残す。
			if (m_headTopBone >= 0) {
				m_headTopHeight = m_animator->GetBoneModelMatrix(m_headTopBone).Translation().y * m_scale;
			}
			// 銃を右手の骨に付ける。銃の大きさ → 手から見た向きと位置 → 手の骨 → モデルの縮尺と向き、の順に掛ける。
			if (m_weapon && m_rightHandBone >= 0) {
				const Engine::Matrix4x4 grip =
					Engine::Matrix4x4::CreateFromYawPitchRoll(
						m_tuning.WeaponEuler.y, m_tuning.WeaponEuler.x, m_tuning.WeaponEuler.z) *
					Engine::Matrix4x4::CreateTranslation(m_tuning.WeaponOffset);
				const Engine::Matrix4x4 pose =
					m_weaponShape * grip * m_animator->GetBoneModelMatrix(m_rightHandBone) * MakeModelOffset();
				m_weapon->SetPoseOffset(pose);
				// 銃のモデルは、銃口が+Xを向いている。
				m_weaponLocalDirection = Engine::Vector3(pose._11, pose._12, pose._13);
				m_weaponLocalDirection.Normalize();

				// 左手を銃へ添える。銃の上の点を、人型のモデルの座標へ直し、そこへ左の手のひらが来るよう、左腕を曲げる。
				// 手首を届かせる先は「銃の上の点 − 手首から手のひらまでのずれ」（手の向きはモーションのままなので、今の手の骨の向きで測る）。
				// 指は曲げない。モーションの指が、もう握る形になっている（右手は握りを、左手は銃身を包む形）ので、手のひらの位置だけ合わせれば、指が銃を包む。
				m_weaponSupportGap = -1.0f;
				if (m_hasWeaponSupport && m_support > 0.0f && m_leftHandBone >= 0) {
					const Engine::Matrix4x4 weaponModel = m_weaponShape * grip * m_animator->GetBoneModelMatrix(m_rightHandBone);
					const Engine::Vector3 supportPoint = Engine::Vector3::Transform(m_tuning.SupportGunPoint, weaponModel);
					const Engine::Vector3 palmFromWrist = Engine::Vector3::TransformNormal(
						m_tuning.SupportPalmOffset, m_animator->GetBoneModelMatrix(m_leftHandBone));
					m_animator->ReachWithLimb(m_leftArmBone, m_leftForeArmBone, m_leftHandBone, supportPoint - palmFromWrist, m_support);
					// 腕を曲げた後の、手のひらと添える点の距離を残す（腕の長さが足りず届かなかった時や、添える途中は、0より大きい）。
					const Engine::Vector3 palm = m_animator->GetBoneModelMatrix(m_leftHandBone).Translation() + palmFromWrist;
					m_weaponSupportGap = Engine::Vector3::Distance(palm, supportPoint) * m_scale;
				}
			}
		}

		void CharacterFigure::MeasureCoverExtents()
		{
			// 止まっている姿勢の骨の位置から、壁に沿って進む向きの前後の一番遠い所を測る。手足の先まで、すべての骨を見る。
			// frontは、その姿勢で「進む向き」になるモデルの座標での向き。
			const std::size_t boneCount = m_model->GetModel()->GetBones().size();
			const auto measure = [&](const Clip& clip, const Engine::Vector3& front) {
				Animator::PlayOptions immediate;
				immediate.FadeSeconds = 0.0f;
				immediate.Restart = true;
				m_animator->Play(clip, immediate);
				m_animator->Evaluate();
				CoverExtent extent;
				for (std::size_t bone = 0; bone < boneCount; ++bone) {
					const float along = m_animator->GetBoneModelMatrix(static_cast<int>(bone)).Translation().Dot(front);
					extent.Front = (std::max)(extent.Front, along);
					extent.Back = (std::max)(extent.Back, -along);
				}
				extent.Front = extent.Front * m_scale + BodyThickness;
				extent.Back = extent.Back * m_scale + BodyThickness;
				return extent;
			};
			// 直前にmeasureした姿勢のまま、体の一番後ろ（背中を付けた時に壁の側になる所）までの距離を測る。
			const auto measureBackDepth = [&]() {
				float depth = 0.0f;
				for (std::size_t bone = 0; bone < boneCount; ++bone) {
					depth = (std::max)(depth,
						-m_animator->GetBoneModelMatrix(static_cast<int>(bone)).Translation().Dot(ModelForward));
				}
				return depth * m_scale + BodyThickness;
			};
			// 進む向きを向いて立つ・しゃがむ姿勢は、体の前が進む向き。
			m_standExtent = measure(m_clips.Idle, ModelForward);
			// しゃがみ待機は、遊んでいる時と同じく、腕を素手の待機の腕で上書きした姿勢で測る。
			const float bareArms = std::clamp(m_tuning.CrouchBareArms, 0.0f, 1.0f);
			m_animator->SetLayerWeight(m_leftArmLayer, bareArms);
			m_animator->SetLayerWeight(m_rightArmLayer, bareArms);
			m_crouchExtent = m_clips.CrouchIdle ? measure(m_clips.CrouchIdle, ModelForward) : m_standExtent;
			m_animator->SetLayerWeight(m_leftArmLayer, 0.0f);
			m_animator->SetLayerWeight(m_rightArmLayer, 0.0f);
			// 伏せた体の前後（PlayerControllerが、壁へめり込まないように這う距離と向きを決めるのに使う）。
			// 伏せた待機・這う動きは手を前へ伸ばしたり引いたりするので、1周を通した一番遠い所を測る。
			// 確かめ用の再生（重ねるレイヤーを使わず、クリップだけで姿勢を作る）で測る。
			for (const Clip* clip : { &m_clips.ProneIdle, &m_clips.ProneForward }) {
				if (!*clip || (*clip)->GetDuration() <= 0.0f) {
					continue;
				}
				m_animator->BeginPreview(*clip);
				for (int sample = 0; sample <= ProneExtentSamples; ++sample) {
					m_animator->SetPreviewTime((*clip)->GetDuration() * static_cast<float>(sample) / static_cast<float>(ProneExtentSamples));
					for (std::size_t bone = 0; bone < boneCount; ++bone) {
						const float along = m_animator->GetBoneModelMatrix(static_cast<int>(bone)).Translation().Dot(ModelForward) * m_scale;
						m_proneExtent.Front = (std::max)(m_proneExtent.Front, along + BodyThickness);
						m_proneExtent.Back = (std::max)(m_proneExtent.Back, -along + BodyThickness);
					}
				}
				m_animator->EndPreview();
				m_hasProneExtent = true;
			}
			// 背中を壁に付けた姿勢は、顔を向けた側（右を向くモーションなら体の右）が進む向き。
			// 左右のモーションは鏡写しなので、ある方を1つ測れば足りる。
			if (m_clips.CoverStandRight) {
				m_coverStandExtent = measure(m_clips.CoverStandRight, ModelRight);
				m_hasCoverStandExtent = true;
			}
			else if (m_clips.CoverStandLeft) {
				m_coverStandExtent = measure(m_clips.CoverStandLeft, ModelLeft);
				m_hasCoverStandExtent = true;
			}
			if (m_hasCoverStandExtent) {
				m_coverStandBackDepth = measureBackDepth();
			}
			if (m_clips.CoverCrouchRight) {
				m_coverCrouchExtent = measure(m_clips.CoverCrouchRight, ModelRight);
				m_hasCoverCrouchExtent = true;
			}
			else if (m_clips.CoverCrouchLeft) {
				m_coverCrouchExtent = measure(m_clips.CoverCrouchLeft, ModelLeft);
				m_hasCoverCrouchExtent = true;
			}
			if (m_hasCoverCrouchExtent) {
				m_coverCrouchBackDepth = measureBackDepth();
			}
		}

		float CharacterFigure::MeasureStridePhase(const Clip& clip)
		{
			const int leftFoot = m_animator->FindBone(LeftFootBone);
			const int rightFoot = m_animator->FindBone(RightFootBone);
			if (!clip || clip->GetDuration() <= 0.0f || leftFoot < 0 || rightFoot < 0) {
				return 0.0f;
			}
			// 確かめ用の再生で、クリップの姿勢だけを作り、左足が右足よりどれだけ前にあるかを1周ぶん見る。
			const float duration = clip->GetDuration();
			m_animator->BeginPreview(clip);
			float bestLead = -1.0e30f;
			float bestPhase = 0.0f;
			for (int sample = 0; sample < StridePhaseSamples; ++sample) {
				const float phase = static_cast<float>(sample) / static_cast<float>(StridePhaseSamples);
				m_animator->SetPreviewTime(phase * duration);
				const Engine::Vector3 left = m_animator->GetBoneModelMatrix(leftFoot).Translation();
				const Engine::Vector3 right = m_animator->GetBoneModelMatrix(rightFoot).Translation();
				const float lead = (left - right).Dot(ModelForward);
				if (lead > bestLead) {
					bestLead = lead;
					bestPhase = phase;
				}
			}
			m_animator->EndPreview();
			return bestPhase;
		}

		void CharacterFigure::SetupProneLegMirror()
		{
			const Clip& crawl = m_clips.ProneForward;
			const int bones[2][3] = {
				{ m_animator->FindBone(LeftUpLegBone), m_animator->FindBone(LeftLegBone), m_animator->FindBone(LeftFootBone) },
				{ m_animator->FindBone(RightUpLegBone), m_animator->FindBone(RightLegBone), m_animator->FindBone(RightFootBone) } };
			if (!crawl || crawl->GetDuration() <= 0.0f ||
				bones[0][0] < 0 || bones[0][1] < 0 || bones[0][2] < 0 || bones[1][0] < 0 || bones[1][1] < 0 || bones[1][2] < 0) {
				return;
			}
			// 確かめ用の再生で、1周の何か所かの膝の曲がり（太ももの向きと、すねの向きの間の角度）を測る。
			const float duration = crawl->GetDuration();
			float maxBend[2] = { 0.0f, 0.0f };
			float maxPhase[2] = { 0.0f, 0.0f };
			m_animator->BeginPreview(crawl);
			for (int sample = 0; sample < StridePhaseSamples; ++sample) {
				const float phase = static_cast<float>(sample) / static_cast<float>(StridePhaseSamples);
				m_animator->SetPreviewTime(phase * duration);
				for (int side = 0; side < 2; ++side) {
					const Engine::Vector3 hip = m_animator->GetBoneModelMatrix(bones[side][0]).Translation();
					const Engine::Vector3 knee = m_animator->GetBoneModelMatrix(bones[side][1]).Translation();
					const Engine::Vector3 ankle = m_animator->GetBoneModelMatrix(bones[side][2]).Translation();
					Engine::Vector3 thigh = knee - hip;
					Engine::Vector3 shin = ankle - knee;
					if (thigh.LengthSquared() <= DirectionEpsilon || shin.LengthSquared() <= DirectionEpsilon) {
						continue;
					}
					thigh.Normalize();
					shin.Normalize();
					const float bend = DirectX::XMConvertToDegrees(std::acos(std::clamp(thigh.Dot(shin), -1.0f, 1.0f)));
					if (bend > maxBend[side]) {
						maxBend[side] = bend;
						maxPhase[side] = phase;
					}
				}
			}
			m_animator->EndPreview();
			m_proneKneeBendLeft = maxBend[0];
			m_proneKneeBendRight = maxBend[1];
			m_isProneBentLegLeft = maxBend[0] >= maxBend[1];
			m_proneBentPhase = maxPhase[m_isProneBentLegLeft ? 0 : 1];
			// 曲がらない側の太ももから先を、左右を映した這う動きで上書きする。
			m_proneLegLayer = m_animator->AddLayer(m_isProneBentLegLeft ? RightUpLegBone : LeftUpLegBone, false, true);
			m_proneMirrorHipBone = bones[m_isProneBentLegLeft ? 1 : 0][0];
			m_proneMirrorKneeBone = bones[m_isProneBentLegLeft ? 1 : 0][1];
			if (m_proneLegLayer >= 0) {
				Animator::PlayOptions immediate;
				immediate.FadeSeconds = 0.0f;
				immediate.Restart = true;
				m_animator->Play(crawl, immediate, m_proneLegLayer);
			}
		}

		Engine::Vector3 CharacterFigure::GetBoneWorldPosition(const std::string& boneName) const
		{
			if (!m_transform) {
				return Engine::Vector3::Zero;
			}
			const int bone = m_animator ? m_animator->FindBone(boneName) : -1;
			if (bone < 0) {
				return m_transform->GetPosition();
			}
			// モデルの座標 → 見た目の追加行列（縮尺・向き・ずらし）→ Transformの向きと位置。
			const Engine::Vector3 local = Engine::Vector3::Transform(
				m_animator->GetBoneModelMatrix(bone).Translation(), MakeModelOffset());
			return Engine::Vector3::Transform(local, m_transform->GetRotation()) + m_transform->GetPosition();
		}

		void CharacterFigure::SetupProneArms()
		{
			if (!m_clips.ProneIdle && !m_clips.ProneForward) {
				return;
			}
			const char* sides[2] = { "Left", "Right" };
			const std::vector<Engine::Resource::SkeletonBone>& bones = m_model->GetModel()->GetBones();
			// バインド姿勢（Tの字。手のひらは下）のモデルの座標の行列。手の向きと、手首から中指の付け根への向き（指の向き）を取る。
			std::vector<Engine::Matrix4x4> bindModel(bones.size(), Engine::Matrix4x4::Identity);
			for (std::size_t bone = 0; bone < bones.size(); ++bone) {
				const Engine::Matrix4x4 local = Engine::Matrix4x4::CreateFromQuaternion(bones[bone].BindRotation) *
					Engine::Matrix4x4::CreateTranslation(bones[bone].BindTranslation);
				const int parent = bones[bone].Parent;
				bindModel[bone] = parent >= 0 ? local * bindModel[static_cast<std::size_t>(parent)] : local;
			}
			for (int side = 0; side < 2; ++side) {
				const std::string prefix = std::string("mixamorig:") + sides[side];
				const int arm = m_animator->FindBone(prefix + "Arm");
				const int foreArm = m_animator->FindBone(prefix + "ForeArm");
				const int hand = m_animator->FindBone(prefix + "Hand");
				const int middle = m_animator->FindBone(prefix + "HandMiddle1");
				if (arm < 0 || foreArm < 0 || hand < 0 || middle < 0) {
					m_proneArmBones[0][0] = -1;
					return;
				}
				m_proneArmBones[side][0] = arm;
				m_proneArmBones[side][1] = foreArm;
				m_proneArmBones[side][2] = hand;
				Engine::Vector3 scale;
				Engine::Vector3 position;
				Engine::Quaternion rotation;
				Engine::Matrix4x4 handBind = bindModel[static_cast<std::size_t>(hand)];
				handBind.Decompose(scale, rotation, position);
				rotation.Normalize();
				m_proneHandBindRotation[side] = rotation;
				Engine::Vector3 finger = bindModel[static_cast<std::size_t>(middle)].Translation() - position;
				finger.y = 0.0f;
				finger.Normalize();
				m_proneHandBindFinger[side] = finger;
				// 指は、銃を握る形をやめ、素手の待機の指にする（手の骨から先を上書き）。
				m_proneFingerLayers[side] = m_animator->AddLayer(prefix + "Hand");
				if (m_proneFingerLayers[side] >= 0) {
					Animator::PlayOptions immediate;
					immediate.FadeSeconds = 0.0f;
					m_animator->Play(m_clips.Idle, immediate, m_proneFingerLayers[side]);
				}
			}
		}

		void CharacterFigure::UpdateProneArms()
		{
			if (m_proneArmBones[0][0] < 0 || m_proneArms <= 0.0f || !m_transform) {
				m_isProneHandPlanted[0] = m_isProneHandPlanted[1] = false;
				return;
			}
			const float weight = Engine::Easing::SmoothStep(m_proneArms);
			const float toModel = 1.0f / (std::max)(m_scale, 1.0e-4f);
			const float stanceRatio = std::clamp(m_tuning.ProneStanceRatio, 0.1f, 0.9f);
			const float crawl = Engine::Easing::SmoothStep(m_proneCrawl);
			// モデルの座標 ⇔ 世界の座標（見た目の追加行列 → Transformの向きと位置）。床に付けた手の地点を、世界に止めておくのに使う。
			const Engine::Matrix4x4 modelToWorld = MakeModelOffset() *
				Engine::Matrix4x4::CreateFromQuaternion(m_transform->GetRotation()) *
				Engine::Matrix4x4::CreateTranslation(m_transform->GetPosition());
			Engine::Matrix4x4 worldToModel;
			modelToWorld.Invert(worldToModel);
			for (int side = 0; side < 2; ++side) {
				const int arm = m_proneArmBones[side][0];
				const int foreArm = m_proneArmBones[side][1];
				const int hand = m_proneArmBones[side][2];
				const Engine::Vector3 shoulder = m_animator->GetBoneModelMatrix(arm).Translation();
				const Engine::Vector3 outward = side == 0 ? ModelLeft : ModelRight;
				const float along = shoulder.Dot(ModelForward);
				const float floorY = m_tuning.PronePalmHeight * toModel;
				// 肩から外へ・床の高さで、肩より前へalongAheadだけ伸ばした地点（モデルの座標）。
				const auto pointAhead = [&](float alongAhead) {
					return ModelForward * (along + alongAhead) + Engine::Vector3(shoulder.x, 0.0f, 0.0f) +
						outward * (m_tuning.ProneHandSpread * toModel) + Engine::Vector3(0.0f, floorY, 0.0f);
				};
				// 止まっている時の置き場所。曲げる膝と反対の側の手を、少し前へ。
				const bool isLeadHand = (side == 0) != m_isProneBentLegLeft;
				const Engine::Vector3 idle = pointAhead((m_tuning.ProneIdleReach + (isLeadHand ? 3.0f : 0.0f)) * toModel);
				// 這う時：曲げる膝と反対の側の手は、その膝が一番引き寄せられた時に前へ突き、もう片方は半周ずれる。
				float phase = m_pronePhase - m_proneBentPhase + (isLeadHand ? 0.0f : 0.5f);
				phase -= std::floor(phase);
				const Engine::Vector3 front = pointAhead(m_tuning.ProneHandReach * toModel);
				Engine::Vector3 crawlTarget = front;
				if (phase < stanceRatio) {
					// 床に付けている間：突いた地点を世界に止める（体が進んでも、手は地面に対して動かない）。
					// 突いた瞬間（付け始め）と、止めた地点が腕の届かないほど離れた時（置き直し）は、肩の前へ突き直す。
					Engine::Vector3 planted = Engine::Vector3::Transform(m_proneHandPlant[side], worldToModel);
					const float reach = Engine::Vector3::Distance(planted, shoulder);
					if (!m_isProneHandPlanted[side] || reach > (m_tuning.ProneHandReach + 25.0f) * toModel) {
						planted = front;
						m_proneHandPlant[side] = Engine::Vector3::Transform(front, modelToWorld);
						m_isProneHandPlanted[side] = true;
					}
					planted.y = floorY;
					crawlTarget = planted;
					m_proneHandLiftOff[side] = planted;
				}
				else {
					// 浮かせている間：離れた地点から、肩の前の次に突く地点へ、山なりに運ぶ。
					m_isProneHandPlanted[side] = false;
					const float swing = (phase - stanceRatio) / (1.0f - stanceRatio);
					crawlTarget = Engine::Vector3::Lerp(m_proneHandLiftOff[side], front, Engine::Easing::SmoothStep(swing));
					crawlTarget.y = floorY + m_tuning.ProneHandLift * toModel * std::sin(Engine::PI * swing);
				}
				if (crawl <= 0.0f) {
					m_isProneHandPlanted[side] = false;
				}
				const Engine::Vector3 target = Engine::Vector3::Lerp(idle, crawlTarget, crawl);
				m_animator->ReachWithLimb(arm, foreArm, hand, target, weight);

				// 手のひらを下、指を前（少し外）へ向ける。バインド姿勢（手のひらは下）の手を、指の向きが合うよう、上下の軸で回した向きにする。
				Engine::Vector3 wantedFinger = ModelForward + outward * 0.3f;
				wantedFinger.Normalize();
				const Engine::Vector3 bindFinger = m_proneHandBindFinger[side];
				const float angle = std::acos(std::clamp(bindFinger.Dot(wantedFinger), -1.0f, 1.0f));
				// 回す向きは、実際に回して近い方を選ぶ（行列の作り方の決まりに左右されないように）。
				const Engine::Quaternion turnA = Engine::Quaternion::CreateFromAxisAngle(Engine::Vector3::UnitY, angle);
				const Engine::Quaternion turnB = Engine::Quaternion::CreateFromAxisAngle(Engine::Vector3::UnitY, -angle);
				const Engine::Quaternion turn =
					Engine::Vector3::Transform(bindFinger, turnA).Dot(wantedFinger) >= Engine::Vector3::Transform(bindFinger, turnB).Dot(wantedFinger)
					? turnA : turnB;
				Engine::Quaternion wanted = Engine::Quaternion::CreateFromRotationMatrix(
					Engine::Matrix4x4::CreateFromQuaternion(m_proneHandBindRotation[side]) * Engine::Matrix4x4::CreateFromQuaternion(turn));
				wanted.Normalize();
				m_animator->SetBoneModelRotation(hand, wanted, weight);
			}
		}

		void CharacterFigure::ClampProneMirroredKnee()
		{
			// 這う動きは片膝を引き寄せる時に骨盤が傾くので、映した側の股関節は、映した元の側より低い所にある。
			// そのまま映すと、膝が床へ潜ることがあるので、潜る時は、脚全体を股関節を中心に外へ開いて、膝を床の高さまで持ち上げる。
			if (m_proneLegLayer < 0 || m_proneLegMirror <= 0.0f || m_proneMirrorHipBone < 0 || m_proneMirrorKneeBone < 0) {
				return;
			}
			const Engine::Vector3 hip = m_animator->GetBoneModelMatrix(m_proneMirrorHipBone).Translation();
			const Engine::Vector3 knee = m_animator->GetBoneModelMatrix(m_proneMirrorKneeBone).Translation();
			const float floor = ProneKneeFloor / (std::max)(m_scale, 1.0e-4f);
			if (knee.y >= floor) {
				return;
			}
			// 体の前後の軸（モデルの座標のZ）まわりに回す。股関節から膝への向きの、前後の軸に垂直な成分（横と上下）を回す。
			const Engine::Vector3 toKnee = knee - hip;
			const Engine::Vector3 across(toKnee.x, toKnee.y, 0.0f);
			const float radius = across.Length();
			if (radius <= 1.0e-3f) {
				return;
			}
			const float wantedY = std::clamp(floor - hip.y, -radius * 0.99f, radius * 0.99f);
			// 横は、今の膝の側（無ければ体の外側）へ開く。
			const float outward = m_isProneBentLegLeft ? ModelRight.x : ModelLeft.x;
			const float side = std::abs(across.x) > 1.0e-3f ? (across.x > 0.0f ? 1.0f : -1.0f) : (outward > 0.0f ? 1.0f : -1.0f);
			const Engine::Vector3 lifted(side * std::sqrt(radius * radius - wantedY * wantedY), wantedY, 0.0f);
			m_animator->TurnBone(m_proneMirrorHipBone, across, lifted, Engine::Easing::SmoothStep(m_proneLegMirror));
		}

		void CharacterFigure::UpdateBareArms(const Clip& baseClip, bool isMoving, float fadeSeconds, float baseSpeed)
		{
			if (m_leftArmLayer < 0 && m_rightArmLayer < 0) {
				return;
			}
			// 歩いている間は素手の歩きの腕を振り、止まっている間は素手の待機の腕にする。
			const bool swingsArms = isMoving && m_clips.Walk && baseClip &&
				(baseClip == m_clips.CrouchWalk || baseClip == m_clips.Walk);
			Animator::PlayOptions options;
			options.FadeSeconds = fadeSeconds;
			float armsTime = 0.0f;
			if (swingsArms) {
				// 脚と同じ足の運びで腕を振る（左足が前の時に右腕が前）。全身のモーションの再生位置から、
				// 「左足が一番前の時刻」をそろえて歩きの再生位置を決め、同じ周期になる速さで進める。
				const float walkDuration = m_clips.Walk->GetDuration();
				const float baseDuration = baseClip->GetDuration();
				const float basePhase = baseClip == m_clips.Walk ? m_walkStridePhase : m_crouchWalkStridePhase;
				float phase = m_animator->GetNormalizedTime(0) - basePhase + m_walkStridePhase;
				phase -= std::floor(phase);
				armsTime = phase * walkDuration;
				options.Speed = baseDuration > 0.0f ? baseSpeed * walkDuration / baseDuration : 1.0f;
			}
			const Clip& armsClip = swingsArms ? m_clips.Walk : m_clips.Idle;
			for (const int layer : { m_leftArmLayer, m_rightArmLayer }) {
				if (layer < 0) {
					continue;
				}
				m_animator->Play(armsClip, options, layer);
				if (swingsArms) {
					m_animator->SetTime(armsTime, layer);
				}
			}
		}

		CharacterFigure::CoverExtent CharacterFigure::GetCoverExtent(bool wallOnRight, bool crouching) const noexcept
		{
			// 止まると背中を壁に付ける。そのモーションがある側は、その姿勢の広がりを返す（左右は鏡写しなので同じ値）。
			if (SelectCoverClip(crouching, wallOnRight)) {
				if (crouching && m_hasCoverCrouchExtent) {
					return m_coverCrouchExtent;
				}
				if (!crouching && m_hasCoverStandExtent) {
					return m_coverStandExtent;
				}
			}
			if (crouching) {
				return m_crouchExtent;
			}
			// 背中を付けるモーションが無い高い壁では、立ちへしゃがみ待機を混ぜて腰を落としている。広がりも同じ割合で混ぜる。
			const float depth = std::clamp(m_tuning.CoverCrouchDepth, 0.0f, 1.0f);
			return {
				m_standExtent.Front + (m_crouchExtent.Front - m_standExtent.Front) * depth,
				m_standExtent.Back + (m_crouchExtent.Back - m_standExtent.Back) * depth };
		}

		void CharacterFigure::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			visitor.Float("blendSeconds", "モーションを混ぜる秒数", m_tuning.BlendSeconds, { 0.01f, 0.5f, "%.2f" });
			visitor.Float("coverBlendSeconds", "カバーでモーションを混ぜる秒数", m_tuning.CoverBlendSeconds, { 0.01f, 1.0f, "%.2f" });
			visitor.Float("coverCrouchDepth", "カバーの腰の深さ", m_tuning.CoverCrouchDepth, { 0.0f, 1.0f, "%.2f" });
			// しゃがむ人型（プレイヤー）だけ出す。
			if (m_clips.CrouchIdle || m_clips.CrouchWalk) {
				visitor.Float("crouchBareArms", "しゃがみの腕を素手にする度合い", m_tuning.CrouchBareArms, { 0.0f, 1.0f, "%.2f" });
			}
			visitor.Float("coverTurnSeconds", "カバーで体を回す秒数", m_tuning.CoverTurnSeconds, { 0.01f, 1.0f, "%.2f" });
			visitor.Float("speedSmoothingSeconds", "速さを均す秒数", m_tuning.SpeedSmoothingSeconds, { 0.01f, 0.5f, "%.2f" });
			// 匍匐できる人型（プレイヤー）だけ、素手の腕の運び方を出す。
			if ((m_clips.ProneIdle || m_clips.ProneForward) && visitor.BeginGroup("匍匐の腕")) {
				visitor.Float("proneHandSpread", "手を突く幅（肩から外へ）", m_tuning.ProneHandSpread, { -10.0f, 30.0f, "%.1f" });
				visitor.Float("proneHandReach", "手を伸ばす長さ（肩より前へ）", m_tuning.ProneHandReach, { 0.0f, 40.0f, "%.1f" });
				visitor.Float("proneHandLift", "手を浮かせる高さ", m_tuning.ProneHandLift, { 0.0f, 20.0f, "%.1f" });
				visitor.Float("pronePalmHeight", "手のひらの床からの高さ", m_tuning.PronePalmHeight, { -5.0f, 10.0f, "%.1f" });
				visitor.Float("proneStanceRatio", "手を床に付けている割合", m_tuning.ProneStanceRatio, { 0.1f, 0.9f, "%.2f" });
				visitor.Float("proneIdleReach", "止まっている時の手の位置（肩より前へ）", m_tuning.ProneIdleReach, { 0.0f, 40.0f, "%.1f" });
				visitor.EndGroup();
			}
			// 銃を持つ人型だけ、持ち方を出す（プレイヤーは麻酔銃、警備兵はライフル）。
			if (m_weapon && visitor.BeginGroup("銃の持ち方")) {
				visitor.Vec3("weaponOffset", "右手からの位置", m_tuning.WeaponOffset, { -40.0f, 40.0f, "%.1f" });
				// 角度は、ほかの調整値と同じく度で出す（中ではラジアンで持つ）。
				visitor.Angle("weaponPitch", "向き（縦）", m_tuning.WeaponEuler.x, -180.0f, 180.0f);
				visitor.Angle("weaponYaw", "向き（横）", m_tuning.WeaponEuler.y, -180.0f, 180.0f);
				visitor.Angle("weaponRoll", "向き（ひねり）", m_tuning.WeaponEuler.z, -180.0f, 180.0f);
				if (m_hasWeaponSupport) {
					visitor.Vec3("supportGunPoint", "左手を当てる点（銃の上）", m_tuning.SupportGunPoint, { -5.0f, 5.0f, "%.2f" });
					visitor.Vec3("supportPalmOffset", "左手の手のひらの位置", m_tuning.SupportPalmOffset, { -20.0f, 20.0f, "%.1f" });
				}
				visitor.EndGroup();
			}
		}
	} // namespace Component
} // namespace Game
