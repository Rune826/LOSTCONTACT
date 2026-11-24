#include "CharacterFigure.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../EnemyController/EnemyController.h"
#include "../EnemyGun/EnemyGun.h"
#include "../PlayerController/PlayerController.h"
#include "../PlayerHealth/PlayerHealth.h"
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
			// 警備兵の頭の向きを回す骨と、それぞれが受け持つ割合（根の側から順。背骨で4割、首と頭で6割。合わせて1）。
			constexpr const char* LookBoneNames[] = {
				"mixamorig:Spine", "mixamorig:Spine1", "mixamorig:Spine2", "mixamorig:Neck", "mixamorig:Head" };
			constexpr float LookBoneShares[] = { 0.10f, 0.15f, 0.15f, 0.25f, 0.35f };
			// これより小さい頭の向きは回さない（ラジアン）。
			constexpr float LookYawEpsilon = 1.0e-4f;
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
			// 倒れるモーションへ混ぜる秒数。撃たれた瞬間の姿勢から、少しだけなだらかに倒れ始める。
			constexpr float DeathBlendSeconds = 0.15f;
			// 眠りのモーション（崩れて倒れる）へ混ぜる秒数と、起きた時に、倒れた姿勢から立った姿勢へ混ぜる秒数。
			constexpr float SleepBlendSeconds = 0.2f;
			constexpr float WakeBlendSeconds = 0.8f;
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
			static_assert(sizeof(LookBoneNames) / sizeof(LookBoneNames[0]) == LookBoneCount, "骨の名前と数を合わせる");
			static_assert(sizeof(LookBoneShares) / sizeof(LookBoneShares[0]) == LookBoneCount, "割合と骨の数を合わせる");
			for (int i = 0; i < LookBoneCount; ++i) {
				m_lookBones[i] = m_animator->FindBone(LookBoneNames[i]);
			}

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
			m_health = nullptr;
			m_gun = nullptr;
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
			// 弾倉を替えている間は、左手を銃へ添えない（左手は、弾倉を替えるモーションのとおりに動かす）。
			const bool isReloading = m_gun && m_gun->IsReloading() && !targets.IsSleeping;
			m_support = Approach(m_support, holdsWeapon && !isReloading ? 1.0f : 0.0f, step);
			// 警備兵の上半身：弾倉を替えている間は替えるモーション（替える秒数に合わせて1回）、撃っている間は撃つモーション、ほかは構え。
			if (m_enemy && m_upperLayer >= 0) {
				Animator::PlayOptions upperOptions;
				upperOptions.FadeSeconds = m_tuning.BlendSeconds;
				const Clip* upperClip = &m_clips.Aim;
				if (isReloading && m_clips.Reload) {
					upperClip = &m_clips.Reload;
					upperOptions.Loop = false;
					upperOptions.Speed = m_clips.Reload->GetDuration() / (std::max)(m_gun->GetReloadSeconds(), 0.1f);
					upperOptions.Restart = !m_wasReloading;
				}
				else if (m_gun && m_gun->IsFiring() && m_clips.Fire) {
					upperClip = &m_clips.Fire;
				}
				m_animator->Play(*upperClip, upperOptions, m_upperLayer);
			}
			m_wasReloading = isReloading;
			// 腰を落とす度合いは、カバーの秒数で移す（カバーに入る・出る、止まる・歩き出すのたびに変わる）。
			m_cover = Approach(m_cover, targets.Cover, deltaTime / (std::max)(m_tuning.CoverBlendSeconds, 0.001f));

			// 全身のモーション。歩き・走りは、モーションの自然な速さと実際の速さの比で再生の速さを決める（足を滑らせない）。
			bool isLocomotion = false;
			bool isCoverPose = false;
			// 伏せる・起きる途中は、その移り変わりのモーションを、操作側が決めた秒数で再生し終えるよう、速さを合わせて1回だけ再生する。
			const bool isTransition = targets.TransitionClip && *targets.TransitionClip && targets.TransitionSeconds > 0.0f;
			// 警備兵がその場で大きく向きを変えている間は、足を踏み替えて回るモーションを、体が回った角度に合う位置で見せる。
			float turnClipTime = 0.0f;
			const Clip* turnClip = isTransition ? nullptr : SelectTurnClip(targets, turnClipTime);
			const Clip& baseClip = isTransition ? *targets.TransitionClip
				: turnClip ? *turnClip
				: SelectBaseClip(targets, isLocomotion, isCoverPose);
			Animator::PlayOptions options;
			// カバー中（と、カバーを出たフレーム）の切り替えは、ふだんより長い秒数で混ぜる。背中を付けた姿勢・歩き・反対向きの姿勢は
			// 互いに大きく違うので、ふだんの秒数（約0.1秒）では、向きを変えるたびに姿勢がぱっと替わって見える。
			options.FadeSeconds = (targets.IsInCover || m_wasInCover) ? m_tuning.CoverBlendSeconds : m_tuning.BlendSeconds;
			// 立ち⇔しゃがみを切り替えた時は、PlayerControllerのしゃがむ・立つ秒数で混ぜる（カメラの高さは、PlayerCameraが別の秒数で移す）。
			// その秒数の間に歩き出しても同じ秒数で混ぜ、腕の上書きも同じ速さで移す。
			// 伏せる・起きる移り変わりと、カバー中（腰を落とす・立ち上がるのはカバーの秒数）は除く。
			// 警備兵（物陰で隠れる・身を出す）は、カバーの切り替えと同じ秒数で混ぜる（しゃがむ・立つのつなぎのモーションは使わない）。
			const float crouchSeconds = m_player ? m_player->GetCrouchChangeSeconds() : m_tuning.CoverBlendSeconds;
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
			if (turnClip) {
				// 再生位置は、下で体の回った角度から決める（時間では進めない）。
				options.Loop = false;
				options.Speed = 0.0f;
			}
			m_lastTransitionKind = targets.TransitionKind;
			// 倒れるモーションは、倒れたフレームに頭から1回だけ再生して、最後の姿勢（倒れた姿勢）で止める。
			if (targets.IsDown && m_clips.Death && baseClip == m_clips.Death) {
				options.Loop = false;
				options.Speed = (std::max)(m_tuning.DeathSpeed, 0.1f);
				options.Restart = !m_wasDown;
				options.FadeSeconds = DeathBlendSeconds;
			}
			m_wasDown = targets.IsDown;
			// 眠りのモーション（膝から崩れてうつ伏せに倒れる）は、眠ったフレームに頭から1回だけ再生して、倒れた姿勢で止める。
			// 起きた時は、倒れた姿勢から立った姿勢へ、ふだんより長い秒数で混ぜる（一瞬で立ち上がって見えないように）。
			if (targets.IsSleeping && m_clips.Sleep && baseClip == m_clips.Sleep) {
				options.Loop = false;
				options.Speed = 1.0f;
				options.Restart = !m_isSleeping;
				options.FadeSeconds = SleepBlendSeconds;
			}
			else if (m_isSleeping && !targets.IsSleeping) {
				m_wakeBlendRemaining = WakeBlendSeconds;
			}
			if (m_wakeBlendRemaining > 0.0f && !targets.IsSleeping) {
				options.FadeSeconds = WakeBlendSeconds;
				m_wakeBlendRemaining -= deltaTime;
			}
			const float naturalSpeed = isLocomotion ? GetNaturalSpeed(baseClip) : 0.0f;
			if (naturalSpeed > 0.0f) {
				// 再生の速さは、実際に動いた速さと、入力どおりに進めた時の速さの大きい方で決める
				// （進めている間は2つが同じなので足は滑らない。阻まれている間は、いつもの調子でその場で動く）。
				const float animationSpeed = (std::max)(m_smoothedSpeed, targets.IntendedSpeed);
				options.Speed = std::clamp(animationSpeed / naturalSpeed, MinPlaybackSpeed, MaxPlaybackSpeed);
				m_motionGroundSpeed = naturalSpeed * options.Speed;
				// 伏せたまま足から下がる間は、這う動きを逆に再生する（手足の運びが、下がる向きに合う）。
				if (targets.IsCrawlingBackward && baseClip == m_clips.ProneForward) {
					options.Speed = -options.Speed;
				}
			}
			else {
				m_motionGroundSpeed = 0.0f;
			}
			m_animator->Play(baseClip, options);
			if (turnClip) {
				m_animator->SetTime(turnClipTime);
			}

			// しゃがんでいる間（高い壁で腰を落としている間も）は、ライフルを持つ腕を素手の腕で上書きする。
			// 背中を壁に付けた姿勢・眠りは、そのモーションの腕のまま。構えは、この上に上半身ごと重なる。
			// 伏せた所から立ち上がる途中（Shiftで走り出す時）も、しゃがみへ起きるモーション（ライフルを持つ腕）を使うので、同じく上書きする
			// （しゃがんでいない扱いなので、これが無いと、走り出す前に銃を構えたしゃがみが見える）。
			const bool isStandingUpFromProne =
				targets.TransitionKind == static_cast<int>(PlayerController::PostureTransition::ProneToStand);
			const bool wantsBareArms =
				(targets.IsCrouching || targets.Cover > 0.0f || isStandingUpFromProne) &&
				!isCoverPose && !targets.IsSleeping && !targets.IsDown && baseClip != m_clips.Run;
			m_bareArms = Approach(m_bareArms, wantsBareArms ? 1.0f : 0.0f,
				deltaTime / (std::max)(options.FadeSeconds, 0.001f));
			UpdateBareArms(baseClip, isLocomotion, options.FadeSeconds, options.Speed);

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
			// 足を踏み替えて回る間は、このフレームの体の向きに合う姿勢を、すぐ作り直す（Animatorはこれより先に動いたので、
			// そのままでは1フレーム前の角度の姿勢が見え、その1フレームぶん足が床の上で回る）。
			if (turnClip) {
				m_animator->Evaluate();
			}

			// 眠っている間は体を暗くする（企画書「見た目（初版の値）」）。
			if (targets.IsSleeping != m_isSleeping) {
				m_isSleeping = targets.IsSleeping;
				const float tint = m_isSleeping ? SleepingColorScale : 1.0f;
				m_model->SetColorTint(Engine::Color(tint, tint, tint, 1.0f));
			}

			ApplyVisibility();
			ApplyLookYaw();
			UpdateAttachments();
		}

		void CharacterFigure::ApplyLookYaw()
		{
			if (!m_enemy || !m_animator || m_isSleeping) {
				return;
			}
			const float lookYaw = m_enemy->GetLookYaw();
			if (!std::isfinite(lookYaw) || std::abs(lookYaw) < LookYawEpsilon) {
				return;
			}
			// 根の側から順に回す。背骨を回すと先の骨（首・頭・腕・銃を持つ手）も一緒に回るので、頭では割合の合計だけ向く。
			for (int i = 0; i < LookBoneCount; ++i) {
				if (m_lookBones[i] >= 0) {
					m_animator->RotateBoneAroundUp(m_lookBones[i], lookYaw * LookBoneShares[i]);
				}
			}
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
			ApplyLookYaw();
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

		bool CharacterFigure::GetWeaponMuzzlePosition(Engine::Vector3& outPosition) const noexcept
		{
			if (!m_hasWeaponMuzzle || !m_transform || !IsWeaponShown()) {
				return false;
			}
			outPosition = m_transform->GetPosition() + Engine::Vector3::Transform(m_weaponLocalMuzzle, m_transform->GetRotation());
			return true;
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
				// 伏せた所から立つモーションが無ければ、しゃがみへ起きるモーションを使う（起きた後、立ち・走りへ混ぜる）。
				const Clip& proneToStand = m_clips.ProneToStand ? m_clips.ProneToStand : m_clips.ProneToCrouch;
				targets.TransitionClip =
					transition == Transition::ToProne ? &m_clips.CrouchToProne :
					transition == Transition::ProneToCrouch ? &m_clips.ProneToCrouch :
					transition == Transition::ProneToStand ? &proneToStand : nullptr;
				targets.IsRunning = m_player->IsRunning();
				// 壁などに阻まれて進めない間も、入力がある間は歩く・走る・這う動きを続ける（企画書「見た目（初版の値）」の「進めない時」）。
				// 実際に動いた速さだけで決めると、壁へ走り込んだ・這い寄った時に待機の姿勢で固まって見える。
				// カバー中は入力どおりの速さが0なので、今までどおり実際に動いた速さで決まる（壁へ押している間は、背中を付けた姿勢で止まる）。
				targets.IntendedSpeed = m_player->GetIntendedSpeed();
				targets.IsMoving = moving || targets.IntendedSpeed > 0.0f;
				targets.IsCrawlingBackward = m_player->IsCrawlingBackward();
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
				// 倒れた後は、構え・カバー・伏せる途中の動きをやめて、倒れるモーションだけにする（無ければ、伏せた待機）。
				if (m_health && m_health->IsDown()) {
					targets.IsDown = true;
					targets.IsMoving = false;
					targets.IntendedSpeed = 0.0f;
					targets.Aim = 0.0f;
					targets.IsInCover = false;
					targets.Cover = 0.0f;
					targets.TransitionClip = nullptr;
					targets.TransitionKind = 0;
					targets.TransitionSeconds = 0.0f;
				}
			}
			else if (m_enemy) {
				targets.IsSleeping = m_enemy->IsSleeping();
				targets.IsRunning = m_enemy->IsRunningPace();
				// 物陰でしゃがんでいる間（しゃがみのモーションが無ければ、立ちのまま見せる）。
				targets.IsCrouching = !targets.IsSleeping && m_enemy->IsCrouched();
				targets.IsMoving = moving && !targets.IsSleeping;
				// 止まって銃を構えている間と、弾倉を替えている間は、上半身へ構え（撃つ・替えるモーション）を重ねる。
				const bool isReloading = m_gun && m_gun->IsReloading();
				targets.Aim = !targets.IsSleeping && (m_enemy->IsAiming() || isReloading) ? 1.0f : 0.0f;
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

		const CharacterFigure::Clip* CharacterFigure::SelectTurnClip(const MotionTargets& targets, float& outTime) noexcept
		{
			outTime = 0.0f;
			const EnemyController::InPlaceTurn turn =
				m_enemy ? m_enemy->GetInPlaceTurn() : EnemyController::InPlaceTurn{};
			const float side = turn.TotalAngle < 0.0f ? -1.0f : 1.0f;
			const Clip& clip = side < 0.0f ? m_clips.TurnLeft : m_clips.TurnRight;
			// その場で回っていない（歩いている・眠っている・回り終えた）か、その向きのモーションが無い・回らないモーションなら使わない。
			if (!turn.IsTurning || targets.IsMoving || targets.IsSleeping || !clip || clip->GetRootTurn() * side <= 0.0f) {
				m_turnClipSide = 0.0f;
				return nullptr;
			}
			// 回り始めに、合計の角度が大きい時だけ始める。始めたら、その向き替えが終わるまで続ける。
			if (m_turnClipSide != side) {
				if (std::abs(turn.TotalAngle) < m_tuning.TurnClipMinAngle) {
					m_turnClipSide = 0.0f;
					return nullptr;
				}
				m_turnClipSide = side;
			}
			// 体が回った割合だけ、モーションの腰も回った所を再生する。
			const float ratio = std::abs(turn.TotalAngle) > 0.0f ? std::clamp(turn.TurnedAngle / turn.TotalAngle, 0.0f, 1.0f) : 1.0f;
			outTime = clip->FindTimeAtRootTurn(clip->GetRootTurn() * ratio);
			return &clip;
		}

		const CharacterFigure::Clip& CharacterFigure::SelectBaseClip(
			const MotionTargets& targets, bool& outIsLocomotion, bool& outIsCoverPose) const noexcept
		{
			outIsLocomotion = false;
			outIsCoverPose = false;
			if (targets.IsSleeping) {
				return m_clips.Sleep ? m_clips.Sleep : m_clips.Idle;
			}
			if (targets.IsDown && m_clips.Death) {
				return m_clips.Death;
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

		float CharacterFigure::GetPlaybackSpeed() const noexcept
		{
			return m_animator ? m_animator->GetSpeed() : 0.0f;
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
				if (m_hasWeaponMuzzle) {
					m_weaponLocalMuzzle = Engine::Vector3::Transform(m_weaponMuzzle, pose);
				}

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
			// 倒れるモーションを持つ人型（プレイヤー）だけ出す。
			if (m_clips.Death) {
				visitor.Float("deathSpeed", "倒れるモーションの速さ", m_tuning.DeathSpeed, { 0.25f, 3.0f, "%.2f" });
			}
			// その場で向きを変えるモーションを持つ人型（警備兵）だけ出す。
			if (m_clips.TurnLeft || m_clips.TurnRight) {
				visitor.Angle("turnClipMinAngle", "足を踏み替えて回る最小の角度", m_tuning.TurnClipMinAngle, 0.0f, 180.0f);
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
