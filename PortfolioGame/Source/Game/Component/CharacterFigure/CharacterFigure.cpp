//! @file CharacterFigure.cpp
//! @brief CharacterFigureコンポーネントの実装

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
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Resource/Animation/AnimationClipResource.h"
#include "../../../Engine/Resource/Model/SkinnedModelResource/SkinnedModelResource.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../../Engine/Utility/Easing.h"

namespace Game {
	namespace Component {
		namespace {
			using Engine::Component::Animator;

			//! Mixamoの骨格の骨の名前：頭の上。
			constexpr const char* HeadTopBone = "mixamorig:HeadTop_End";
			constexpr const char* HeadBone = "mixamorig:Head";					//!< 骨の名前：頭（頭の上の骨が無い時に使う）
			constexpr const char* RightHandBone = "mixamorig:RightHand";		//!< 骨の名前：右手
			constexpr const char* LeftArmBone = "mixamorig:LeftArm";			//!< 骨の名前：左の上腕
			constexpr const char* LeftForeArmBone = "mixamorig:LeftForeArm";	//!< 骨の名前：左の前腕
			constexpr const char* LeftHandBone = "mixamorig:LeftHand";			//!< 骨の名前：左手
			//! 骨の名前：上半身の付け根（ここから先が上半身）。
			constexpr const char* UpperBodyBone = "mixamorig:Spine";
			constexpr const char* LeftFootBone = "mixamorig:LeftFoot";		//!< 足の運びを測る足（左）
			constexpr const char* RightFootBone = "mixamorig:RightFoot";	//!< 足の運びを測る足（右）
			//! 足が床に着いた瞬間を見つけるのに、足首と合わせて見るつま先（左）。
			constexpr const char* LeftToeBone = "mixamorig:LeftToeBase";
			constexpr const char* RightToeBone = "mixamorig:RightToeBase";	//!< 同じく、つま先（右）
			//! 足が床に着いたとみなす高さ（立って待機している時の足の高さから。ワールド単位）。
			constexpr float FootContactHeight = 1.0f;
			//! 足が床から離れたとみなす高さ（立って待機している時の足の高さから。ワールド単位）。
			//! @detail 歩きは足をあまり上げないので、離れたとみなす高さは低くする（歩きで足を振り出す間の一番低い所は、約2）。
			constexpr float FootLiftHeight = 1.5f;
			//! 足を前へ振り出している途中とみなす、体から見た足の速さ（モーションが進む速さに対する割合）。
			//! @detail 床に着いた足は、体から見て後ろへ進む速さで動く。振り出す足は、前へ、進む速さより速く動く。
			constexpr float FootSwingSpeedRate = 0.5f;
			//! 足の運びを測る時に、1周を何か所で見るか。
			constexpr int StridePhaseSamples = 64;
			//! Enemyの頭の向きを回す骨（根の側から順）。
			constexpr const char* LookBoneNames[] = {
				"mixamorig:Spine", "mixamorig:Spine1", "mixamorig:Spine2", "mixamorig:Neck", "mixamorig:Head" };
			//! LookBoneNamesのそれぞれが受け持つ割合（根の側から順。背骨で4割、首と頭で6割。合わせて1）。
			constexpr float LookBoneShares[] = { 0.10f, 0.15f, 0.15f, 0.25f, 0.35f };
			//! これより小さい頭の向きは回さない（ラジアン）。
			constexpr float LookYawEpsilon = 1.0e-4f;
			//! Playerの構えの上下で曲げる背骨の数（LookBoneNamesの先頭3本）。
			constexpr int AimPitchBoneCount = 3;
			//! Playerの構えの上下で、背骨3本がそれぞれ受け持つ割合（根の側から順。合わせて1）。
			//! @detail 胸に近いほど多く曲げ、腰の付け根は少しだけにする（腰から折れて見えないように）。
			constexpr float AimPitchBoneShares[AimPitchBoneCount] = { 0.2f, 0.3f, 0.5f };

			//! これより速く動いていれば歩いているとみなす（units/s）。押し合いでわずかに動いた時は歩かない。
			constexpr float MovingSpeedThreshold = 8.0f;
			//! 1フレームでこれより速く動いたら、置き直し（リトライや自己検証）とみなして速さを0として扱う。
			constexpr float TeleportSpeed = 400.0f;
			//! 再生の速さの下限。
			//! @detail 実際の速さがモーションの自然な速さと大きく違っても、止まって見えたり早回しになり過ぎたりしないようにする。
			constexpr float MinPlaybackSpeed = 0.25f;
			constexpr float MaxPlaybackSpeed = 3.0f;	//!< 再生の速さの上限
			//! モデルの座標（左手座標系へ直した後）での体の前（-Z）。
			const Engine::Vector3 ModelForward(0.0f, 0.0f, -1.0f);
			const Engine::Vector3 ModelRight(-1.0f, 0.0f, 0.0f);	//!< モデルの座標での体の右（-X）
			const Engine::Vector3 ModelLeft(1.0f, 0.0f, 0.0f);		//!< モデルの座標での体の左（+X）
			//! 倒れるモーションへ混ぜる秒数。撃たれた瞬間の姿勢から、少しだけなだらかに倒れ始める。
			constexpr float DeathBlendSeconds = 0.15f;
			//! 眠りのモーション（崩れて倒れる）へ混ぜる秒数。
			constexpr float SleepBlendSeconds = 0.2f;
			//! 起きた時に、倒れた姿勢から立った姿勢へ混ぜる秒数。
			constexpr float WakeBlendSeconds = 0.8f;
			//! 眠っている間の体の暗さ。
			constexpr float SleepingColorScale = 0.45f;
			//! カバーの体の広がりを骨の位置から測る時に足す、骨から体の表面までの厚み（ワールド単位）。
			//! @detail 前後に一番出るのは手足の先の骨（つま先・指先）で、そこは表面のすぐ内側にあるので、薄い厚みで足りる。
			//! 胴の厚みは、カバー側が当たり判定の半径を下限にするので、ここでは見なくてよい。
			constexpr float BodyThickness = 2.0f;
			//! 背中を壁に付けている度合いを移す、ばねの秒数（体を回す秒数に対する割合）。
			//! @detail ばねは秒数の約2倍で9割がた着くので、半分にする。
			constexpr float CoverPoseSmoothScale = 0.5f;
			//! 背中を付けている度合いが、向かう先に着いたとみなす差。これより近ければ、ぴったり合わせる。
			constexpr float CoverPoseEpsilon = 0.002f;
			//! 伏せた体を前後へずらす時に、ずらし量を追う速さ（ワールド単位/秒）。上限30を約0.25秒で動く。
			constexpr float ProneShiftSpeed = 120.0f;
			//! 伏せた体の前後の長さを、伏せた待機・這う動きの1周の何か所で測るか。
			constexpr int ProneExtentSamples = 32;
			//! 向きのベクトルを、長さ0とみなす長さの2乗。
			constexpr float DirectionEpsilon = 1.0e-8f;
			//! 構えたまま歩く時、動く向きの両側にあるモーション2本を混ぜるのは、2本の向きの間がこれ以内の時だけ（ラジアン）。
			//! @detail 前と横の間の90°を少し超える所まで。
			constexpr float AimWalkPairAngle = Engine::PI * 100.0f / 180.0f;
			//! 片側にしか近いモーションが無い時、そのモーション1本で歩くのは、動く向きとの差がこれ以内の時だけ（ラジアン）。
			//! @detail これより離れていれば、歩きの脚に上半身の構えを重ねる
			//! （横へ動くのに前へ歩く脚は、足が滑って見えるが、向きの違う全身の構えよりよい）。
			constexpr float AimWalkSingleAngle = Engine::PI * 30.0f / 180.0f;
			//! 構えたまま歩く向きを、入力の向きへ寄せずに、すぐ合わせる角度の差（ラジアン）。
			//! @detail 左⇔右・前⇔後ろのように大きく変えた時。
			constexpr float AimWalkSnapAngle = Engine::PI * 120.0f / 180.0f;
			//! 動く向きと同じとみなす角度の差（ラジアン）。
			constexpr float AimWalkAngleEpsilon = 1.0e-4f;

			//----------------------------------------------------------------------------
			//! currentを、targetへstepだけ近づける（行き過ぎない）。
			//! @param [in] current 今の値
			//! @param [in] target  近づける先
			//! @param [in] step    1回で近づける量
			//! @return 近づけた値
			//----------------------------------------------------------------------------
			float Approach(float current, float target, float step) noexcept
			{
				return current < target
					? (std::min)(target, current + step)
					: (std::max)(target, current - step);
			}
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectの描画・Animatorと、手に持つ銃・モーション・背丈を受け取って作る。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 骨を探し、背丈に合わせて縮尺を決め、重ねるレイヤーを足し、姿勢の広がり・足の運びを測って、立った待機の姿勢で始める。
		//! @detail Transform・読み込めたスキンモデル・Animator・待機のモーションのどれかが無ければ、
		//! エラーを出してこのコンポーネントを止める。
		//----------------------------------------------------------------------------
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
			m_feet[0].Bone = m_animator->FindBone(LeftFootBone);
			m_feet[0].ToeBone = m_animator->FindBone(LeftToeBone);
			m_feet[1].Bone = m_animator->FindBone(RightFootBone);
			m_feet[1].ToeBone = m_animator->FindBone(RightToeBone);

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
			// 立って待機している時の足の高さを、足が床に着いたかを見る時の基準にする。
			for (FootState& foot : m_feet) {
				if (foot.Bone >= 0) {
					foot.RestHeight = m_animator->GetBoneModelMatrix(foot.Bone).Translation().y;
				}
				if (foot.ToeBone >= 0) {
					foot.ToeRestHeight = m_animator->GetBoneModelMatrix(foot.ToeBone).Translation().y;
				}
			}
			m_model->SetModelOffset(MakeModelOffset());

			// 構えたまま歩くモーションが2本以上あれば、動く向きに合わせて2本を混ぜる全身のレイヤーを足す（上半身の構えより下）。
			int aimWalkCount = 0;
			for (const Clip* clip : { &m_clips.AimWalkForward, &m_clips.AimWalkBackward, &m_clips.AimStrafeLeft, &m_clips.AimStrafeRight }) {
				aimWalkCount += *clip ? 1 : 0;
			}
			if (aimWalkCount >= 2) {
				m_aimBlendLayer = m_animator->AddLayer(m_model->GetModel()->GetBones().front().Name);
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
			for (const Clip* clip : { &m_clips.Walk, &m_clips.Run, &m_clips.CrouchWalk, &m_clips.CoverSneakLeft, &m_clips.CoverSneakRight,
				&m_clips.AimWalkForward, &m_clips.AimWalkBackward, &m_clips.AimStrafeLeft, &m_clips.AimStrafeRight }) {
				MeasureStridePhase(*clip);
			}

			// 生成直後の1フレーム目から、立って待機している姿勢で描く。
			m_animator->Play(m_clips.Idle, immediate);
			m_animator->Evaluate();
			ApplyVisibility();
			UpdateAttachments();
		}

		//----------------------------------------------------------------------------
		//! ほかのComponentへの参照と、モーションを手放す。
		//----------------------------------------------------------------------------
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
			m_postureChangeClip = nullptr;
		}

		//----------------------------------------------------------------------------
		//! 見た目だけに掛ける、モデルの追加行列を作る。
		//! @detail TransformのScaleや向きは変えず、この行列で縮尺・向き・寄せを合わせる（当たり判定などへ影響させない）。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 実際に動いた速さと、Player・Enemyの状態から、再生するモーション・再生の速さ・重ねる度合いを決め、
		//! 体の向き・手に持つ物・足が床に着いた回数を更新する。
		//! @detail 押し戻し後の位置で決めるため、LateUpdateで行う。
		//----------------------------------------------------------------------------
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
			// 左手を銃へ添える度合い。銃を手に持っている間（Playerは構えている間、Enemyは起きている間）だけ添える。
			const bool holdsWeapon = m_weapon && ((m_isWeaponAlwaysHeld && !targets.IsSleeping) || targets.Aim > 0.5f);
			// 弾倉を替えている間は、左手を銃へ添えない（左手は、弾倉を替えるモーションのとおりに動かす）。
			const bool isReloading = m_gun && m_gun->IsReloading() && !targets.IsSleeping;
			m_support = Approach(m_support, holdsWeapon && !isReloading ? 1.0f : 0.0f, step);
			// Enemyの上半身：弾倉を替えている間は替えるモーション（替える秒数に合わせて1回）、撃っている間は撃つモーション、ほかは構え。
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

			// 全身のモーション。歩き・走りは、モーションの自然な速さと実際の速さの比で再生の速さを決める（足を滑らせない）。
			bool isLocomotion = false;
			bool isCoverPose = false;
			// 伏せる・起きる途中は、その移り変わりのモーションを、操作側が決めた秒数で再生し終えるよう、速さを合わせて1回だけ再生する。
			const bool isTransition = targets.TransitionClip && *targets.TransitionClip && targets.TransitionSeconds > 0.0f;
			// Enemyがその場で大きく向きを変えている間は、足を踏み替えて回るモーションを、体が回った角度に合う位置で見せる。
			float turnClipTime = 0.0f;
			const Clip* turnClip = isTransition ? nullptr : SelectTurnClip(targets, turnClipTime);
			// 立ち⇔しゃがみを切り替えた時は、PlayerControllerのしゃがむ・立つ秒数で移す（カメラの高さは、PlayerCameraが別の秒数で移す）。
			// 伏せる・起きる移り変わりと、カバー中（腰を落とす・立ち上がるのはカバーの秒数）は除く。
			// Enemy（物陰で隠れる・身を出す）は、カバーの切り替えと同じ秒数で混ぜる（しゃがむ・立つのつなぎのモーションは持たない）。
			const float crouchSeconds = m_player ? m_player->GetCrouchChangeSeconds() : m_tuning.CoverBlendSeconds;
			const bool isStandCrouchChange = targets.IsCrouching != m_wasCrouching && !targets.IsProne && !m_wasProne &&
				!isTransition && !targets.IsInCover && !m_wasInCover;
			// 止まったまま立つ・しゃがむ時は、つなぎのモーション（膝を曲げて腰を落とす・腰を上げて立つ）を、その秒数で1回だけ再生する
			// （企画書「見た目（初版の値）」の「切り替え」）。つなぎの最初と最後の姿勢は、立った待機・しゃがみ待機と同じ。
			// 歩いている間・構えている間は使わず、行き先の姿勢へ混ぜる（脚を止めると足が滑り、構えた腕が素手へ戻るため）。
			// 途中で歩き出す・構える・しゃがむ向きを戻した時は、そこでやめて、残りの秒数で行き先の姿勢へ混ぜる。
			if (m_postureChangeClip) {
				m_postureChangeRemaining -= deltaTime;
				const bool wantsCrouch = m_postureChangeClip == &m_clips.StandToCrouch;
				if (m_postureChangeRemaining <= 0.0f || targets.IsMoving || targets.Aim > 0.0f || targets.IsProne || isTransition ||
					targets.IsInCover || targets.IsDown || targets.IsCrouching != wantsCrouch) {
					m_postureChangeClip = nullptr;
				}
			}
			bool isPostureChangeStart = false;
			const Clip& postureChangeClip = targets.IsCrouching ? m_clips.StandToCrouch : m_clips.CrouchToStand;
			if (isStandCrouchChange && postureChangeClip && crouchSeconds > 0.0f &&
				!targets.IsMoving && targets.Aim <= 0.0f && !targets.IsDown) {
				m_postureChangeClip = &postureChangeClip;
				m_postureChangeRemaining = crouchSeconds;
				isPostureChangeStart = true;
			}
			// 構えたまま立って歩く間は、動く向きに合うモーション（前・後ろ・横へ歩く）を選ぶ。向きは入力の向きへ、ふだんの混ぜる秒数で寄せる。
			AimWalk aimWalk;
			if (targets.Aim > 0.0f && targets.IsMoving && !targets.IsCrouching && !targets.IsProne &&
				targets.MoveDirection.LengthSquared() > DirectionEpsilon) {
				const float targetAngle = std::atan2(targets.MoveDirection.x, targets.MoveDirection.z);
				const float angleDifference = DirectX::XMScalarModAngle(targetAngle - m_aimMoveAngle);
				// 大きく向きを変えた時（左⇔右、前⇔後ろ）は、途中の向きを通らずに、行き先の向きへすぐ合わせる。
				// 寄せて回すと、途中で一瞬だけ別の向きのモーション（左右の間なら前・後ろへ構えて歩くモーション）を選び、腕が上下して見える。
				// 見た目の切り替えは、全身のモーションの切り替え（慣性補間）で滑らかになる。
				if (!m_hasAimMoveAngle || std::abs(angleDifference) > AimWalkSnapAngle) {
					m_aimMoveAngle = targetAngle;
					m_hasAimMoveAngle = true;
				}
				else {
					m_aimMoveAngle = DirectX::XMScalarModAngle(m_aimMoveAngle + angleDifference *
						(1.0f - std::exp(-deltaTime / (std::max)(m_tuning.BlendSeconds, 0.001f))));
				}
				aimWalk = SelectAimWalk(Engine::Vector3(std::sin(m_aimMoveAngle), 0.0f, std::cos(m_aimMoveAngle)));
			}
			else {
				m_hasAimMoveAngle = false;
			}
			bool isAimPose = false;
			const Clip& baseClip = isTransition ? *targets.TransitionClip
				: turnClip ? *turnClip
				: m_postureChangeClip ? *m_postureChangeClip
				: SelectBaseClip(targets, aimWalk, isLocomotion, isCoverPose, isAimPose);
			// 構えたまま歩く2本を混ぜるか（全身のモーションに、構えたまま歩くモーションの1本目を選んだ時だけ）。
			const bool usesAimWalk = isAimPose && isLocomotion && aimWalk.First && baseClip == *aimWalk.First;
			const bool blendsAimWalk = usesAimWalk && aimWalk.Second && m_aimBlendLayer >= 0;
			Animator::PlayOptions options;
			// カバー中（と、カバーを出たフレーム）の切り替えは、ふだんより長い秒数で混ぜる。背中を付けた姿勢・歩き・反対向きの姿勢は
			// 互いに大きく違うので、ふだんの秒数（約0.1秒）では、向きを変えるたびに姿勢がぱっと替わって見える。
			options.FadeSeconds = (targets.IsInCover || m_wasInCover) ? m_tuning.CoverBlendSeconds : m_tuning.BlendSeconds;
			// しゃがんで構えたまま止まる・歩き出す時（片膝を突いた構え⇔しゃがみ歩きに上半身の構え）は、その切り替えの秒数で混ぜる。
			// 上半身の構えの重みも同じ秒数で移す。構え始め・やめる時、立ち⇔しゃがみを切り替えた時は、それぞれの秒数のまま。
			const bool isCrouchAiming = m_player && targets.Aim > 0.0f && targets.IsCrouching && !targets.IsProne && !isTransition;
			const bool isCrouchAimMoveChange = isCrouchAiming && m_wasCrouchAiming;
			m_wasCrouchAiming = isCrouchAiming;
			if (isCrouchAimMoveChange) {
				options.FadeSeconds = m_tuning.CrouchAimMoveBlendSeconds;
			}
			// 立ち⇔しゃがみを切り替えた時は、その秒数の間に歩き出しても、同じ秒数で混ぜる（つなぎのモーションを再生している間を除く）。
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
			if (m_postureChangeClip) {
				// つなぎは今の姿勢（立った待機・しゃがみ待機）から始まるので、ふだんの秒数で入り、しゃがむ・立つ秒数で再生し終える。
				options.FadeSeconds = m_tuning.BlendSeconds;
				options.Loop = false;
				options.Speed = baseClip->GetDuration() / crouchSeconds;
				options.Restart = isPostureChangeStart;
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
			float naturalSpeed = isLocomotion ? GetNaturalSpeed(baseClip) : 0.0f;
			// モーションが1周で進む量（モデルの座標）。足を滑らせない向きを、自己検証が確かめるのに使う。
			Engine::Vector3 motionTravel = isLocomotion && baseClip ? baseClip->GetRootTravel() : Engine::Vector3::Zero;
			if (blendsAimWalk && baseClip->GetDuration() > 0.0f) {
				// 2本目は1本目と同じ周期で再生するので、1周で進む量は、2本の進む量を重みで混ぜた物になる
				// （前と横を半分ずつ混ぜると、斜めへ、それぞれより短く進む）。
				motionTravel = baseClip->GetRootTravel() * (1.0f - aimWalk.SecondWeight) +
					(*aimWalk.Second)->GetRootTravel() * aimWalk.SecondWeight;
				motionTravel.y = 0.0f;
				naturalSpeed = motionTravel.Length() * m_scale / baseClip->GetDuration();
			}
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
			// 進むモーションの間を切り替える時（歩き⇔走り、立ち⇔しゃがみで歩きながら、など）は、出ている足の左右がそろう位置から
			// 新しいモーションを始める（切り替えで足が入れ替わって見えないように）。どちらも、左足が一番前の時刻を測ってある時だけ。
			const Clip previousClip = m_animator->GetClip(0);
			float previousStridePhase = 0.0f;
			float nextStridePhase = 0.0f;
			const bool alignsStride = isLocomotion && previousClip && previousClip != baseClip &&
				FindStridePhase(previousClip, previousStridePhase) && FindStridePhase(baseClip, nextStridePhase);
			const float previousTime = alignsStride ? m_animator->GetNormalizedTime(0) : 0.0f;
			m_animator->Play(baseClip, options);
			if (alignsStride) {
				float phase = previousTime - previousStridePhase + nextStridePhase;
				phase -= std::floor(phase);
				m_animator->SetTime(phase * baseClip->GetDuration());
			}
			if (turnClip) {
				m_animator->SetTime(turnClipTime);
			}
			if (m_aimBlendLayer >= 0) {
				if (blendsAimWalk) {
					// 2本目は、1本目と足の運びがそろう位置で、同じ周期になる速さで再生する（左足が一番前の時刻を合わせる）。
					const Clip& secondClip = *aimWalk.Second;
					const float firstDuration = baseClip->GetDuration();
					const float secondDuration = secondClip->GetDuration();
					Animator::PlayOptions secondOptions;
					secondOptions.FadeSeconds = options.FadeSeconds;
					secondOptions.Speed = firstDuration > 0.0f ? options.Speed * secondDuration / firstDuration : options.Speed;
					m_animator->Play(secondClip, secondOptions, m_aimBlendLayer);
					float firstPhase = 0.0f;
					float secondPhase = 0.0f;
					float phase = m_animator->GetNormalizedTime(0);
					if (FindStridePhase(baseClip, firstPhase) && FindStridePhase(secondClip, secondPhase)) {
						phase += secondPhase - firstPhase;
					}
					phase -= std::floor(phase);
					m_animator->SetTime(phase * secondDuration, m_aimBlendLayer);
					m_aimBlendWeight = aimWalk.SecondWeight;
				}
				else {
					// 混ぜるのをやめた時は、2本目をそのまま再生しながら、ふだんの混ぜる秒数で消す（1本目の切り替えと同じ速さ）。
					m_aimBlendWeight = Approach(m_aimBlendWeight, 0.0f, step);
				}
			}
			// 上半身の構えは、全身の構えのモーションを使う間は重ねない。使わない姿勢（しゃがんで歩く・合う向きのモーションが無い）では重ねる。
			// ただし、全身の構えが上半身の構えと同じモーション（立って止まった Pistol Idle）なら、重ねたままにする（見た目は同じ）。
			// 全身のモーションは慣性補間で移り、始めのうちは前の姿勢（歩きの、腕を下ろした姿勢）が多く残るので、
			// その間に上半身の構えを抜くと、銃が一瞬下がって見える（構えて横へ歩く所から止まる・キーを替えると、手が約9下がっていた）。
			// 別の全身の構えへ移る時も、全身のモーションが移り終わってから抜く。重ねる時は、抜く時の倍の速さで重ねる。
			// Playerが立って構えている間は、全身の構え（前・後ろへ構えて歩く）でも上半身の構えを重ねたままにし、替わるのは脚だけにする。
			// 構えて歩くモーションは、止まった構えと腕の構え方が少しずつ違うので、歩き出す・止まる・向きを変えるたびに
			// 腕と銃がかくっとずれて見えた（後ろ歩きから止まると、銃が0.06秒で約10°上下した）。しゃがんだ構えは片膝を突いた別の姿勢なので、今までどおり抜く。
			const bool keepsUpperForAim = m_player && !targets.IsCrouching;
			const bool dropsUpper = isAimPose && baseClip != m_clips.Aim && !keepsUpperForAim;
			m_aimPoseElapsed = dropsUpper ? m_aimPoseElapsed + deltaTime : 0.0f;
			const float upperTarget = dropsUpper && m_aimPoseElapsed >= options.FadeSeconds ? 0.0f : targets.Aim;
			const float upperStep = (isCrouchAimMoveChange
				? deltaTime / (std::max)(m_tuning.CrouchAimMoveBlendSeconds, 0.001f)
				: step) * (upperTarget > m_upperWeight ? 2.0f : 1.0f);
			m_upperWeight = Approach(m_upperWeight, upperTarget, upperStep);

			// 背中を壁に付ける姿勢では、体を壁と反対へ向ける（壁が右なら左へ90°）。顔はモーションが進む向きへ向けている。
			const float turnSeconds = (std::max)(m_tuning.CoverTurnSeconds, 0.001f);
			UpdateCoverYaw(isCoverPose, turnSeconds, deltaTime);
			// モーションが足を滑らせずに進む向き（ワールド）。見た目の体の向き（モデルの追加行列の回転）とTransformの向きで回す。
			// 逆に再生している間（伏せたまま足から下がる）は、反対を向く。
			motionTravel.y = 0.0f;
			if (m_motionGroundSpeed > 0.0f && motionTravel.LengthSquared() > DirectionEpsilon) {
				motionTravel.Normalize();
				const float playDirection = options.Speed < 0.0f ? -1.0f : 1.0f;
				m_motionTravelModel = motionTravel * playDirection;
				const Engine::Vector3 local = Engine::Vector3::TransformNormal(
					motionTravel, Engine::Matrix4x4::CreateRotationY(Engine::PI + m_coverYaw));
				m_motionGroundDirection = Engine::Vector3::Transform(local, m_transform->GetRotation()) * playDirection;
			}
			else {
				m_motionGroundDirection = Engine::Vector3::Zero;
				m_motionTravelModel = Engine::Vector3::Zero;
			}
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
			ApplyAimPitch();
			UpdateAttachments();
			UpdateFootContacts(deltaTime);
		}

		//----------------------------------------------------------------------------
		//! そのフレームの姿勢の足の高さから、足が床に着いた瞬間を見つけて数える。
		//! @detail LateUpdateの最後に呼ぶ。足が床から離れたとみなす高さを超えてから、着いたとみなす高さ以下へ下りた時に1回数える。
		//----------------------------------------------------------------------------
		void CharacterFigure::UpdateFootContacts(float deltaTime)
		{
			// そのフレームに画面へ出す姿勢（モーションを混ぜた後・再生の速さを変えた後）の足の高さで見るので、
			// どのモーションでも、見えている足が床に着いた時と、数が増える時が合う。
			const float groundSpeed = m_scale > 0.0f ? m_motionGroundSpeed / m_scale : 0.0f;	// モデルの単位/秒
			for (FootState& foot : m_feet) {
				if (foot.Bone < 0) {
					continue;
				}
				const Engine::Vector3 position = m_animator->GetBoneModelMatrix(foot.Bone).Translation();
				float height = position.y - foot.RestHeight;
				if (foot.ToeBone >= 0) {
					// かかとから着く時は足首が、つま先から着く時（後ろ歩きなど）はつま先が先に下がるので、低い方で見る。
					// 床を蹴る間（かかとは上がり、つま先は床に残る）も、つま先が低いので、着いたままとみなせる。
					height = (std::min)(height, m_animator->GetBoneModelMatrix(foot.ToeBone).Translation().y - foot.ToeRestHeight);
				}
				height *= m_scale;
				// 足を前へ振り出している途中は、床の近くを通っても、着いたとみなさない。
				bool isSwinging = false;
				if (foot.HasPrevious && groundSpeed > 0.0f) {
					const float along = (position - foot.PreviousPosition).Dot(m_motionTravelModel) / deltaTime;
					isSwinging = along > groundSpeed * FootSwingSpeedRate;
				}
				foot.PreviousPosition = position;
				foot.HasPrevious = true;
				if (foot.IsDown) {
					if (height >= FootLiftHeight) {
						foot.IsDown = false;
					}
				}
				else if (height <= FootContactHeight && !isSwinging) {
					foot.IsDown = true;
					++m_footContactCount;
				}
			}
		}

		//----------------------------------------------------------------------------
		//! Playerが構えている間、視点の上下に合わせて、背骨3本を体の横の軸まわりに曲げる。
		//! @detail 視点の上下はPlayerController::GetViewPitchで読む。
		//! 構えの度合い（m_aim）を掛けるので、構え始め・やめる時はなめらかに戻る。
		//! ApplyLookYawと同じく、UpdateAttachmentsの前に呼ぶ（銃と左手は上半身ごと付いて来る）。脚・腰は曲げない。
		//----------------------------------------------------------------------------
		void CharacterFigure::ApplyAimPitch()
		{
			if (!m_player || !m_animator || !(m_aim > 0.0f)) {
				return;
			}
			const float limit = (std::max)(m_tuning.AimPitchLimit, 0.0f);
			const float pitch = std::clamp(m_player->GetViewPitch() * m_tuning.AimPitchScale, -limit, limit) * (std::min)(m_aim, 1.0f);
			if (!std::isfinite(pitch) || std::abs(pitch) < LookYawEpsilon) {
				return;
			}
			// 体の横（モデルの座標で+X＝体の左）の軸まわりに正へ回すと、体の前（-Z）が上へ起きる（行ベクトルの流儀）。
			// 根の側から順に回すので、胸では割合の合計（1）だけ曲がる。首・頭・腕・銃は、背骨ごと付いて来る。
			for (int i = 0; i < AimPitchBoneCount; ++i) {
				if (m_lookBones[i] >= 0) {
					m_animator->RotateBoneAroundAxis(m_lookBones[i], ModelLeft, pitch * AimPitchBoneShares[i]);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 構えた上半身が視点の上下に付いて行ける、視点の上下の角度の上限を返す。
		//! @detail PlayerCameraが、構え中の視点の上下をここで止める（企画書「麻酔銃（初版の値）」の「上下」）。
		//----------------------------------------------------------------------------
		float CharacterFigure::GetAimViewPitchLimit() const noexcept
		{
			if (!m_player || !(m_tuning.AimPitchScale > 0.0f) || !std::isfinite(m_tuning.AimPitchScale)) {
				return -1.0f;
			}
			return (std::max)(m_tuning.AimPitchLimit, 0.0f) / m_tuning.AimPitchScale;
		}

		//----------------------------------------------------------------------------
		//! Enemyの頭の向きを、上半身・首・頭へ配分して、上向きの軸まわりに回す。
		//! @detail 頭の向きはEnemyController::GetLookYawで読む。眠っている間は回さない。
		//! 姿勢を作った後、手に持つ物を付ける前（UpdateAttachments）に呼ぶ。銃と左手は上半身ごと付いて来る。脚・腰は回さない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 見た目の体をTransformの向きから回す角度（m_coverYaw）と、壁へ寄せる向きを、1フレームぶん進める。
		//----------------------------------------------------------------------------
		void CharacterFigure::UpdateCoverYaw(bool isCoverPose, float turnSeconds, float deltaTime)
		{
			// 背中を付けている度合い。だいたいturnSecondsで着くよう、ばねの秒数はその半分にする（ばねは、秒数の約2倍で9割がた着く）。
			m_coverPose = Engine::Easing::SmoothDamp(
				m_coverPose, isCoverPose ? 1.0f : 0.0f, m_coverPoseVelocity, turnSeconds * CoverPoseSmoothScale, deltaTime);
			if (std::abs((isCoverPose ? 1.0f : 0.0f) - m_coverPose) <= CoverPoseEpsilon) {
				m_coverPose = isCoverPose ? 1.0f : 0.0f;
				m_coverPoseVelocity = 0.0f;
			}

			// 壁の外向きが分からない（Playerでない・まだカバーに入っていない）か、背中を付けていなければ、Transformの向きのまま。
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

		//----------------------------------------------------------------------------
		//! 今の重ねる度合い・体の向きから、モデルの追加行列とレイヤーの重みを決める。
		//----------------------------------------------------------------------------
		void CharacterFigure::ApplyBlendState()
		{
			m_model->SetModelOffset(MakeModelOffset());
			// 重ねるモーションの強さ。構えたまま歩く間は2本目のモーションを、全身の構えのモーションが無い姿勢では上半身の構えを重ねる。
			if (m_aimBlendLayer >= 0) {
				m_animator->SetLayerWeight(m_aimBlendLayer, m_aimBlendWeight);
			}
			if (m_upperLayer >= 0) {
				m_animator->SetLayerWeight(m_upperLayer, m_upperWeight);
			}
			// エディタでモーションを確かめる時も、同じ秒数で混ぜる。
			m_animator->SetPreviewFadeSeconds(m_tuning.BlendSeconds);
		}

		//----------------------------------------------------------------------------
		//! エディタが値を変えた・モーションを確かめている時に、時間を進めずに姿勢と手に持つ物を作り直す。
		//----------------------------------------------------------------------------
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
			ApplyAimPitch();
			UpdateAttachments();
		}

		//----------------------------------------------------------------------------
		//! 手に持つ銃が、今見えているかを返す。
		//----------------------------------------------------------------------------
		bool CharacterFigure::IsWeaponShown() const noexcept
		{
			return m_weapon && m_weapon->IsActive();
		}

		//----------------------------------------------------------------------------
		//! 直前のLateUpdateでの、銃口が向いている向きを返す。
		//! @detail 自己検証が、構えた銃が前を向いている事を確かめる（モーションや持ち方の値を変えた時に、向きが狂っていないか）。
		//----------------------------------------------------------------------------
		Engine::Vector3 CharacterFigure::GetWeaponDirection() const noexcept
		{
			if (!m_weapon || !m_transform) {
				return Engine::Vector3::Zero;
			}
			return Engine::Vector3::Transform(m_weaponLocalDirection, m_transform->GetRotation());
		}

		//----------------------------------------------------------------------------
		//! 直前のLateUpdateでの、銃口の位置を返す。
		//! @detail Enemyの銃が、弾を撃ち出す所に使う。
		//----------------------------------------------------------------------------
		bool CharacterFigure::GetWeaponMuzzlePosition(Engine::Vector3& outPosition) const noexcept
		{
			if (!m_hasWeaponMuzzle || !m_transform || !IsWeaponShown()) {
				return false;
			}
			outPosition = m_transform->GetPosition() + Engine::Vector3::Transform(m_weaponLocalMuzzle, m_transform->GetRotation());
			return true;
		}

		//----------------------------------------------------------------------------
		//! エディタが、構えのモーションを確かめているかを返す。
		//----------------------------------------------------------------------------
		bool CharacterFigure::IsPreviewingAim() const noexcept
		{
			return m_animator && m_clips.Aim && m_animator->IsPreviewing() && m_animator->GetPreviewClip() == m_clips.Aim;
		}

		//----------------------------------------------------------------------------
		//! 体（と麻酔銃）を出す・消す（隠れ場所に入った時など）。
		//----------------------------------------------------------------------------
		void CharacterFigure::SetVisible(bool visible) noexcept
		{
			m_isVisible = visible;
			ApplyVisibility();
		}

		//----------------------------------------------------------------------------
		//! Player・Enemyの状態を読んで、そのフレームのモーションの目標を作る。
		//! @detail 動きを決める元が無ければ、何もしていない（待機の）目標を返す。
		//----------------------------------------------------------------------------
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
				// 動こうとしている向き（ワールド）を、体（Transform）から見た向きにし、モデルの座標（前が-Z、右が-X）へ直す。
				Engine::Vector3 move = m_player->GetMoveInputDirection();
				move.y = 0.0f;
				if (move.LengthSquared() > DirectionEpsilon && m_transform) {
					const Engine::Vector3 forward =
						Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
					const Engine::Vector3 right(forward.z, 0.0f, -forward.x);
					targets.MoveDirection = Engine::Vector3(-move.Dot(right), 0.0f, -move.Dot(forward));
					if (targets.MoveDirection.LengthSquared() > DirectionEpsilon) {
						targets.MoveDirection.Normalize();
					}
				}
				// 構え中はカバーの姿勢をやめ、立って（または低い物陰から立ち上がって）狙う。
				targets.IsInCover = m_player->IsInCover() && !m_player->IsAiming();
				if (targets.IsInCover && m_transform) {
					// 壁が体の右（+1）か左（-1）か。体の右は、正面(+Z)を回した向きから求める（PlayerCoverと同じ）。
					const Engine::Vector3 forward =
						Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
					const Engine::Vector3 right(forward.z, 0.0f, -forward.x);
					targets.WallSide = std::clamp((-m_player->GetCoverNormal()).Dot(right), -1.0f, 1.0f);
				}
				// 倒れた後は、構え・カバー・伏せる途中の動きをやめて、倒れるモーションだけにする（無ければ、伏せた待機）。
				if (m_health && m_health->IsDown()) {
					targets.IsDown = true;
					targets.IsMoving = false;
					targets.IntendedSpeed = 0.0f;
					targets.Aim = 0.0f;
					targets.IsInCover = false;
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

		//----------------------------------------------------------------------------
		//! カバーで止まっている時の、背中を壁に付けた姿勢のモーションを返す。
		//----------------------------------------------------------------------------
		const CharacterFigure::Clip& CharacterFigure::SelectCoverClip(bool crouching, bool wallOnRight) const noexcept
		{
			// 壁が体の右にある時は、体を左へ向けて背中を付け、右（進む向き）へ顔を向ける。左にある時はその逆。
			if (crouching) {
				return wallOnRight ? m_clips.CoverCrouchRight : m_clips.CoverCrouchLeft;
			}
			return wallOnRight ? m_clips.CoverStandRight : m_clips.CoverStandLeft;
		}

		//----------------------------------------------------------------------------
		//! Enemyがその場で大きく向きを変えている間の、足を踏み替えて回るモーションと、その再生位置を返す。
		//! @detail 再生位置は時間で進めず、体（Transform）が回った角度から決める（モーションの腰の回り方を逆に引く）。
		//! 回り方が合計と違う時（90°の素材で180°回るなど）は、角度の比で合わせる。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 体から見た動く向きに合う、構えたまま歩くモーションを選ぶ。
		//! @detail 各モーションが進む向き（取り込みで取り除いた、1周で進む向き）と比べるので、名前と中身の向きが違っても、合う物だけを使う。
		//----------------------------------------------------------------------------
		CharacterFigure::AimWalk CharacterFigure::SelectAimWalk(const Engine::Vector3& direction) const noexcept
		{
			// 各モーションの進む向きと、動く向きの間の角度（符号付き。どちら側にあるか）を求め、一番近い物と、反対側で一番近い物を選ぶ。
			struct Candidate {
				const Clip* ClipRef = nullptr;
				float Angle = 0.0f;
			};
			Candidate nearest;
			bool hasNearest = false;
			Candidate candidates[4];
			int count = 0;
			for (const Clip* clip : { &m_clips.AimWalkForward, &m_clips.AimWalkBackward, &m_clips.AimStrafeLeft, &m_clips.AimStrafeRight }) {
				if (!*clip) {
					continue;
				}
				Engine::Vector3 travel = (*clip)->GetRootTravel();
				travel.y = 0.0f;
				if (travel.LengthSquared() <= DirectionEpsilon) {
					continue;
				}
				travel.Normalize();
				const float angle = std::atan2(direction.z * travel.x - direction.x * travel.z, direction.Dot(travel));
				candidates[count++] = { clip, angle };
				if (!hasNearest || std::abs(angle) < std::abs(nearest.Angle)) {
					nearest = { clip, angle };
					hasNearest = true;
				}
			}
			AimWalk result;
			if (!hasNearest) {
				return result;
			}
			if (std::abs(nearest.Angle) <= AimWalkAngleEpsilon) {
				result.First = nearest.ClipRef;
				return result;
			}
			Candidate other;
			bool hasOther = false;
			for (int i = 0; i < count; ++i) {
				const Candidate& candidate = candidates[i];
				if (candidate.Angle * nearest.Angle >= 0.0f ||
					std::abs(candidate.Angle) + std::abs(nearest.Angle) > AimWalkPairAngle) {
					continue;
				}
				if (!hasOther || std::abs(candidate.Angle) < std::abs(other.Angle)) {
					other = candidate;
					hasOther = true;
				}
			}
			if (!hasOther) {
				if (std::abs(nearest.Angle) <= AimWalkSingleAngle) {
					result.First = nearest.ClipRef;
				}
				return result;
			}
			// 2本を混ぜた姿勢が1周で進む量（それぞれの進む量を重みで混ぜた物）が、ちょうど動く向きを向く重みにする。
			// 角度の比で混ぜると、前へ歩く物と横へ歩く物で1周に進む量が違うので、進む量の多い方へ寄った向きに歩いて見え、足が横へ滑る。
			// 「(1 - w)・A + w・B が動く向きと平行」から、w = (A×d) / (A×d − B×d)（×は上向きの軸まわりの外積）。
			// 2本は動く向きの両側にあるので、A×dとB×dは符号が逆になり、wは0〜1に収まる。
			const auto crossWithDirection = [&direction](const Clip& clip) {
				const Engine::Vector3 travel = clip->GetRootTravel();
				return travel.x * direction.z - travel.z * direction.x;
			};
			const float nearestCross = crossWithDirection(*nearest.ClipRef);
			const float otherCross = crossWithDirection(*other.ClipRef);
			const float denominator = nearestCross - otherCross;
			const float otherWeight = std::abs(denominator) > DirectionEpsilon
				? std::clamp(nearestCross / denominator, 0.0f, 1.0f)
				: std::abs(nearest.Angle) / (std::abs(nearest.Angle) + std::abs(other.Angle));
			// 重みが半分を超える方を1本目（全身）にする（半分の所で入れ替わる時は、両方のレイヤーが慣性補間で入れ替わるので、
			// 見た目は混ぜた姿勢のまま続く）。
			const bool swaps = otherWeight > 0.5f;
			result.First = swaps ? other.ClipRef : nearest.ClipRef;
			result.Second = swaps ? nearest.ClipRef : other.ClipRef;
			result.SecondWeight = swaps ? 1.0f - otherWeight : otherWeight;
			return result;
		}

		//----------------------------------------------------------------------------
		//! 状態に合った全身のモーションを選ぶ（無い物は代用する）。
		//! @detail 眠り・倒れる・カバー・匍匐・構え・しゃがみ・歩き／走り・待機の順に見る。
		//----------------------------------------------------------------------------
		const CharacterFigure::Clip& CharacterFigure::SelectBaseClip(
			const MotionTargets& targets, const AimWalk& aimWalk,
			bool& outIsLocomotion, bool& outIsCoverPose, bool& outIsAimPose) const noexcept
		{
			outIsLocomotion = false;
			outIsCoverPose = false;
			outIsAimPose = false;
			if (targets.IsSleeping) {
				return m_clips.Sleep ? m_clips.Sleep : m_clips.Idle;
			}
			if (targets.IsDown && m_clips.Death) {
				return m_clips.Death;
			}
			// カバーで止まっている間は、背中を壁に付けた姿勢にする。
			// 高い壁に沿って動く間は、背中を壁に付けたまま横歩きする（企画書「カバー（初版の値）」の「向き」）。
			// 体は止まった時と同じく壁と反対を向き、Transformの前（進む向き）が体の横になる。壁が右なら体の右へ歩く。
			// 横歩きのモーションが無い時と、低い物陰でしゃがんで動く間は、進む向きを向いて歩く（下の通常の選び方）。
			if (targets.IsInCover && !targets.IsMoving) {
				const Clip& coverClip = SelectCoverClip(targets.IsCrouching, targets.WallSide >= 0.0f);
				if (coverClip) {
					outIsCoverPose = true;
					return coverClip;
				}
			}
			if (targets.IsInCover && targets.IsMoving && !targets.IsCrouching) {
				const Clip& sneakClip = targets.WallSide >= 0.0f ? m_clips.CoverSneakRight : m_clips.CoverSneakLeft;
				if (sneakClip) {
					outIsCoverPose = true;
					outIsLocomotion = true;
					return sneakClip;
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
			// 構えている間は、全身の構えのモーションがあれば、それを使う（企画書「見た目（初版の値）」の「麻酔銃」）。
			// 止まっていれば立った・しゃがんだ構え、立って歩いていれば動く向きに合う構えた歩き。無い姿勢は、下の選び方に上半身の構えを重ねる。
			if (targets.Aim > 0.0f && !targets.IsProne) {
				if (!targets.IsMoving) {
					const Clip& aimIdle = targets.IsCrouching ? m_clips.AimCrouchIdle : m_clips.AimIdle;
					if (aimIdle) {
						outIsAimPose = true;
						return aimIdle;
					}
				}
				else if (!targets.IsCrouching && aimWalk.First) {
					outIsAimPose = true;
					outIsLocomotion = true;
					return *aimWalk.First;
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

		//----------------------------------------------------------------------------
		//! 全身のモーションの再生の速さを返す（自己検証用）。
		//----------------------------------------------------------------------------
		float CharacterFigure::GetPlaybackSpeed() const noexcept
		{
			return m_animator ? m_animator->GetSpeed() : 0.0f;
		}

		//----------------------------------------------------------------------------
		//! クリップが足を滑らせずに進む速さを返す。
		//----------------------------------------------------------------------------
		float CharacterFigure::GetNaturalSpeed(const Clip& clip) const noexcept
		{
			if (!clip || clip->GetDuration() <= 0.0f) {
				return 0.0f;
			}
			// クリップが1周で進む距離（読み込み時に取り除いた前進ぶん）÷ 1周の秒数。
			return clip->GetRootTravel().Length() * m_scale / clip->GetDuration();
		}

		//----------------------------------------------------------------------------
		//! 体と手に持つ銃を、出すか消すかを決める。
		//! @detail 右手の骨が無ければ、銃は出さない。
		//----------------------------------------------------------------------------
		void CharacterFigure::ApplyVisibility()
		{
			if (m_model) {
				m_model->SetActive(m_isVisible);
			}
			if (m_weapon) {
				// Playerの麻酔銃は、構えている間だけ右手に持つ（エディタで構えのモーションを確かめている間も出して、持ち方を合わせられるようにする）。
				// Enemyのライフルは、姿が見えていて起きている間ずっと持つ。眠っている間は出さない
				// （座り込んでうなだれる姿勢では、手に付けたライフルが体や床にめり込む）。
				const bool isHeld = (m_isWeaponAlwaysHeld && !m_isSleeping) || m_aim >= 0.5f || IsPreviewingAim();
				m_weapon->SetActive(m_isVisible && isHeld && m_rightHandBone >= 0);
			}
		}

		//----------------------------------------------------------------------------
		//! 頭の上の高さを残し、銃を右手の骨に付けて、左手を銃へ添える。
		//! @detail 銃口の向きと位置、左の手のひらと添える点の距離も、ここで決めて残す。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 止まっている姿勢・伏せた姿勢の、体の前後の広がりを測る。
		//! @detail 待機・しゃがみ待機・背中を壁に付けた姿勢・伏せた待機と這う動きを測る。
		//! Initで1回だけ呼ぶ（モーションを即座に切り替えるので、再生中には呼ばない）。
		//----------------------------------------------------------------------------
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
			m_crouchExtent = m_clips.CrouchIdle ? measure(m_clips.CrouchIdle, ModelForward) : m_standExtent;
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

		//----------------------------------------------------------------------------
		//! 進むクリップで、左足が右足より進む向きへ一番出る時刻を測って覚える。
		//! @detail 進むクリップは、歩き・走り・横歩きなど。時刻は再生位置の割合（0〜1）。Initで1回だけ呼ぶ。
		//----------------------------------------------------------------------------
		void CharacterFigure::MeasureStridePhase(const Clip& clip)
		{
			const int leftFoot = m_animator->FindBone(LeftFootBone);
			const int rightFoot = m_animator->FindBone(RightFootBone);
			if (!clip || clip->GetDuration() <= 0.0f || leftFoot < 0 || rightFoot < 0) {
				return;
			}
			// 進む向き（取り込みで取り除いた、1周で進む向き。モデルの座標）。進まないクリップは測らない。
			Engine::Vector3 travel = clip->GetRootTravel();
			travel.y = 0.0f;
			if (travel.LengthSquared() <= DirectionEpsilon) {
				return;
			}
			travel.Normalize();
			// 確かめ用の再生で、クリップの姿勢だけを作り、左足が右足より進む向きへどれだけ出ているかを1周ぶん見る。
			// 横歩き・後ろ歩きも、進む向きで測るので、前へ歩くモーションと同じ「踏み出した足」の時刻がそろう。
			const float duration = clip->GetDuration();
			m_animator->BeginPreview(clip);
			float bestLead = -1.0e30f;
			float bestPhase = 0.0f;
			for (int sample = 0; sample < StridePhaseSamples; ++sample) {
				const float phase = static_cast<float>(sample) / static_cast<float>(StridePhaseSamples);
				m_animator->SetPreviewTime(phase * duration);
				const Engine::Vector3 left = m_animator->GetBoneModelMatrix(leftFoot).Translation();
				const Engine::Vector3 right = m_animator->GetBoneModelMatrix(rightFoot).Translation();
				const float lead = (left - right).Dot(travel);
				if (lead > bestLead) {
					bestLead = lead;
					bestPhase = phase;
				}
			}
			m_animator->EndPreview();
			m_stridePhases.emplace_back(clip.get(), bestPhase);
		}

		//----------------------------------------------------------------------------
		//! 覚えた、左足が一番前へ出る時刻を返す。
		//----------------------------------------------------------------------------
		bool CharacterFigure::FindStridePhase(const Clip& clip, float& outPhase) const noexcept
		{
			for (const auto& [measured, phase] : m_stridePhases) {
				if (measured == clip.get()) {
					outPhase = phase;
					return true;
				}
			}
			return false;
		}

		//----------------------------------------------------------------------------
		//! カバーで落ち着いた姿勢（止まっていて構えていない）の見た目の体の、前後の広がりを返す。
		//! @detail カバーで体が全部壁の陰に入る所を決める時に使う。
		//! 姿勢が移り変わる途中の広がりは使わない（止まる位置が揺れないように）。
		//----------------------------------------------------------------------------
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
			// 背中を付けるモーションが無ければ、進む向きを向いて立つ・しゃがむ姿勢のまま。
			return crouching ? m_crouchExtent : m_standExtent;
		}

		//----------------------------------------------------------------------------
		//! 混ぜる秒数・カバーで体を回す秒数・銃の持ち方などを、Player・Enemyそれぞれの調整値としてvisitorへ渡す。
		//! @detail 値はPropertyScope::Kind（種類ごとの値）で渡す。その人型が持つモーション・銃に関わる値だけを出す。
		//----------------------------------------------------------------------------
		void CharacterFigure::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			visitor.Float("blendSeconds", "モーションを混ぜる秒数", m_tuning.BlendSeconds, { 0.01f, 0.5f, "%.2f" });
			visitor.Float("coverBlendSeconds", "カバーでモーションを混ぜる秒数", m_tuning.CoverBlendSeconds, { 0.01f, 1.0f, "%.2f" });
			// しゃがんで構えるモーションを持つ人型（Player）だけ出す。
			if (m_clips.AimCrouchIdle) {
				visitor.Float("crouchAimMoveBlendSeconds", "しゃがんで構えたまま歩き出す・止まる時に混ぜる秒数",
					m_tuning.CrouchAimMoveBlendSeconds, { 0.01f, 1.0f, "%.2f" });
			}
			visitor.Float("coverTurnSeconds", "カバーで体を回す秒数", m_tuning.CoverTurnSeconds, { 0.01f, 1.0f, "%.2f" });
			visitor.Float("speedSmoothingSeconds", "速さを均す秒数", m_tuning.SpeedSmoothingSeconds, { 0.01f, 0.5f, "%.2f" });
			// 倒れるモーションを持つ人型（Player）だけ出す。
			if (m_clips.Death) {
				visitor.Float("deathSpeed", "倒れるモーションの速さ", m_tuning.DeathSpeed, { 0.25f, 3.0f, "%.2f" });
			}
			// その場で向きを変えるモーションを持つ人型（Enemy）だけ出す。
			if (m_clips.TurnLeft || m_clips.TurnRight) {
				visitor.Angle("turnClipMinAngle", "足を踏み替えて回る最小の角度", m_tuning.TurnClipMinAngle, 0.0f, 180.0f);
			}
			// 構えた上半身を視点の上下に合わせて曲げるのは、Playerだけ。
			if (m_player) {
				visitor.Float("aimPitchScale", "構えで上半身を視点の上下に合わせる割合", m_tuning.AimPitchScale, { 0.0f, 1.5f, "%.2f" });
				visitor.Angle("aimPitchLimit", "構えで上半身を上下へ曲げる上限", m_tuning.AimPitchLimit, 0.0f, 90.0f);
			}
			// 銃を持つ人型だけ、持ち方を出す（Playerは麻酔銃、Enemyはライフル）。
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
