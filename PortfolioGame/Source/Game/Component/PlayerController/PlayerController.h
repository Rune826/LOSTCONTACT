#pragma once

#include <cstddef>
#include <cstdint>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class CameraController;
		class Collider;
		class Transform;
	}
}

namespace Game {
	namespace Component {
		// WASDをカメラ基準の水平移動へ変換し、空中では重力で落下させる操作コンポーネント。
		// Shiftを押している間は走り、Ctrlの短押しでしゃがみを切り替え、長押しで伏せる（匍匐）。しゃがみ・匍匐中に走り出すと立ち上がる。
		// Updateで位置と上下速度を更新し、衝突解決後のLateUpdateで接地・天井状態を確定する。
		class PlayerController final : public Engine::Component::Component {
		public:
			// cameraとplayerColliderはシーン側が所有し、このComponentより長く生存させる。
			explicit PlayerController(
				Engine::Component::CameraController* camera,
				Engine::Component::Collider* playerCollider) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// falseにすると移動・旋回・落下と姿勢の切り替えを止め、保持中の上下速度も破棄する。
			void SetControlEnabled(bool enabled) noexcept;
			bool IsControlEnabled() const noexcept {
				return m_isControlEnabled;
			}

			// 接触情報を読むプレイヤーColliderを差し替える。
			void SetPlayerCollider(
				Engine::Component::Collider* collider) noexcept;

			// 接触法線のY成分がこの値以上なら、床または天井として扱う。
			void SetSurfaceNormalThreshold(float value) noexcept;
			float GetSurfaceNormalThreshold() const noexcept {
				return m_surfaceNormalThreshold;
			}

			// 接地・天井状態は直前のLateUpdateで確認した結果を返す。
			bool IsGrounded() const noexcept { return m_isGrounded; }
			bool IsCeilingBlocked() const noexcept {
				return m_isCeilingBlocked;
			}

			// 上下運動の加速度はunits/s^2、速度はunits/sで指定する。
			void SetGravityAcceleration(float value) noexcept;
			float GetGravityAcceleration() const noexcept {
				return m_gravityAcceleration;
			}

			void SetMaxFallSpeed(float value) noexcept;
			float GetMaxFallSpeed() const noexcept {
				return m_maxFallSpeed;
			}

			// 上下運動だけに適用する1フレームの最大経過秒数。
			// フレーム停止時の大移動を抑え、薄い床を飛び越えにくくする。
			void SetMaxVerticalDeltaTime(float value) noexcept;
			float GetMaxVerticalDeltaTime() const noexcept {
				return m_maxVerticalDeltaTime;
			}

			float GetVerticalVelocity() const noexcept {
				return m_verticalVelocity;
			}
			// 1秒あたりの移動距離を設定・取得する。歩き・走り・しゃがみ歩きで別々に持つ。
			void SetMoveSpeed(float moveSpeed) noexcept;
			float GetMoveSpeed() const noexcept { return m_moveSpeed; }
			void SetRunSpeed(float runSpeed) noexcept;
			float GetRunSpeed() const noexcept { return m_runSpeed; }
			void SetCrouchSpeed(float crouchSpeed) noexcept;
			float GetCrouchSpeed() const noexcept { return m_crouchSpeed; }

			void SetProneSpeed(float proneSpeed) noexcept;
			float GetProneSpeed() const noexcept { return m_proneSpeed; }
			// 伏せたまま、Sで足から下がる速さ（units/s）。
			void SetProneBackSpeed(float speed) noexcept;
			float GetProneBackSpeed() const noexcept { return m_proneBackSpeed; }

			// 姿勢の移り変わり（伏せる・起きる途中）。途中は動けず、向きも変えない。見た目（CharacterFigure）がモーションを選ぶのに使う。
			enum class PostureTransition {
				None,
				ToProne,		// しゃがみから伏せる（立ちからは、しゃがみ始めてから伏せる）
				ProneToCrouch,	// 伏せた所から、しゃがみへ起きる
				ProneToStand,	// 伏せた所から立ち上がる（Shiftで走り出す時）
			};

			// しゃがんでいるか。Ctrlの短押しで切り替わり、走り出すと解除される。伏せている間はfalse。
			bool IsCrouching() const noexcept { return m_isCrouching; }
			// しゃがみを直接切り替える。隠れ場所など、操作以外から姿勢を決める時や自己検証に使う。しゃがむと伏せた状態は解く。
			void SetCrouching(bool crouching) noexcept;
			// 伏せている（匍匐）か。立ち・しゃがみからCtrlを長押しすると伏せ、伏せた所でCtrlを短く押すとしゃがみに戻る。
			// 伏せる途中（ToProne）からtrue、起きる途中（ProneToCrouch・ProneToStand）からfalseになる。
			bool IsProne() const noexcept { return m_isProne; }
			// 伏せた状態を、移り変わりなしで直接決める（隠れ場所に入る時や自己検証に使う）。伏せるとしゃがみは解く。
			void SetProne(bool prone) noexcept;
			// 今の姿勢の移り変わりと、その進み具合（0〜1）。移り変わりが無ければNoneと0。
			PostureTransition GetPostureTransition() const noexcept { return m_postureTransition; }
			float GetPostureTransitionProgress() const noexcept;
			// 移り変わりにかける秒数（見た目のモーションは、この秒数で再生し終える）。
			float GetPostureTransitionSeconds(PostureTransition transition) const noexcept;
			// 伏せる・起きる途中か（動けない）。
			bool IsChangingPosture() const noexcept { return m_postureTransition != PostureTransition::None; }

			// 立ちからしゃがむ・しゃがみから立つのにかける秒数（見た目のモーションが、この秒数で混ざる。操作の切り替えは押した瞬間）。
			// カメラの高さが移る秒数は、PlayerCameraが別に持つ。
			void SetCrouchChangeSeconds(float seconds) noexcept;
			float GetCrouchChangeSeconds() const noexcept { return m_crouchChangeSeconds; }

			// 伏せた体の、腰から前（手・頭）と後ろ（つま先）までの長さ（ワールド単位）。見た目の体から測って、組み立てる時に渡す。
			// 当たり判定は縦のカプセルのままなので、伏せている間は、体の前後へ床すれすれのレイを飛ばして壁までの空きを測り、
			// 頭が壁の手前で止まるよう這う距離を抑え、回った後の向きで体が収まらないなら回らない（見た目を壁へめり込ませない）。
			void SetProneBodyExtents(float front, float back) noexcept;
			float GetProneBodyFront() const noexcept { return m_proneBodyFront; }
			float GetProneBodyBack() const noexcept { return m_proneBodyBack; }
			// 伏せている間（伏せる・起きる途中も）、見た目の体を体の向きの前（正）・後ろ（負）へずらす量（ワールド単位）。
			// 前後の空きに体が収まる所までずらす（壁際で伏せた時など）。ずらせる量には上限がある。伏せていなければ0。
			float GetProneBodyShift() const noexcept { return m_proneBodyShift; }
			// 上のずらし方をしても、見た目の体が前後の壁へはみ出す長さ（前後の空きが体より短い所）。収まっていれば0。
			float GetProneBodyOverlap() const noexcept { return m_proneBodyOverlap; }
			// 直前のUpdateで、伏せたままSで足から下がっていたか（壁に阻まれて下がれない間も、Sを押していればtrue）。
			// 見た目が、這う動きを逆に再生するのに使う。
			bool IsCrawlingBackward() const noexcept { return m_isCrawlingBackward; }

			// キーボードの代わりに使う移動入力（前後・左右は-1～1、runは走るキー）。自己検証や演出から動かす時に使う。
			// 設定中はWASDとShiftを読まない。Ctrlのしゃがみ切り替えは読む。
			// worldSpaceがtrueなら、カメラの向きではなく世界の+Zを前、+Xを右として動く（カメラが回っても結果が変わらない）。
			void SetScriptedInput(float forward, float right, bool run, bool worldSpace = false) noexcept;
			// キーボードのCtrlの代わりに、しゃがみのボタンを押している（true）・離している（false）とする。自己検証から短押し・長押しを作る時に使う。
			// キーボードのCtrlと、どちらかが押されていれば押している扱い。
			void SetScriptedCrouchButton(bool held) noexcept { m_scriptedCrouchHeld = held; }
			void ClearScriptedInput() noexcept { m_hasScriptedInput = false; }
			// 直前のUpdateで、Shiftを押しながら移動入力があり走っていたか。
			bool IsRunning() const noexcept { return m_isRunning; }
			// 直前のUpdateで移動入力があったか。
			bool IsMoving() const noexcept { return m_isMoving; }
			// 直前のUpdateの入力どおりに進めた時の速さ（units/s。走り・歩き・しゃがみ・匍匐の速さ）。入力が無い・操作が止まっている・
			// 伏せる／起きる途中・カバー中は0。壁などに阻まれて実際には進めていない間も、入力があれば0にならない
			// （見た目が、進めない間も歩く・走る・這う動きを続けるのに使う。企画書「見た目（初版の値）」の「進めない時」）。
			float GetIntendedSpeed() const noexcept { return m_intendedSpeed; }
			// 麻酔銃を構えているか。構え中は走れず、止まっていてもカメラの向きへ向き直る（横歩きになる）。
			void SetAiming(bool aiming) noexcept { m_isAiming = aiming; }
			bool IsAiming() const noexcept { return m_isAiming; }
			// カメラが見ている向きの上下の角度（ラジアン。水平が0、上を見ると正）。カメラが無ければ0。
			// 構えた上半身を、狙う上下に合わせて曲げるのに使う（CharacterFigure）。
			float GetViewPitch() const noexcept;
			// カバー（壁に肩を付けている）。wallNormalは壁の外向きの水平な向き、facingは壁に沿って向く向き。
			// カバー中は走れず、移動入力のうち壁に沿った成分だけでsideSpeedの速さで動き、動いた向きを向く（構え中はカメラの向き）。
			// 入る・出るの判定、壁の端で止める処理、端や低い物陰からの構えはPlayerCoverが行う。
			void EnterCover(const Engine::Vector3& wallNormal, const Engine::Vector3& facing, float sideSpeed) noexcept;
			void ExitCover() noexcept { m_isInCover = false; m_isCoverMovementLocked = false; m_coverTurnVelocity = 0.0f; }
			bool IsInCover() const noexcept { return m_isInCover; }
			const Engine::Vector3& GetCoverNormal() const noexcept { return m_coverNormal; }
			const Engine::Vector3& GetCoverFacing() const noexcept { return m_coverFacing; }
			// カバー中に向く側を、壁に沿った2方向のうちhintに近い方へ変える（構えを離した時に、銃を向けていた側を向く時に使う）。
			// カバー中でない時と、hintが壁に沿った向きの成分を持たない時は何もしない。
			void SetCoverFacing(const Engine::Vector3& hint) noexcept;
			// trueの間はカバー中でも動かない（端から体を出して構えている間など）。
			void SetCoverMovementLocked(bool locked) noexcept { m_isCoverMovementLocked = locked; }
			// カバー中に、壁に沿う速さだけを変える（0以上の有限値だけ受け付ける）。
			void SetCoverSideSpeed(float speed) noexcept
			{
				if (std::isfinite(speed) && speed >= 0.0f) {
					m_coverSideSpeed = speed;
				}
			}
			// 直前のUpdateで入力された移動の向き（世界の水平で長さ1）。入力が無ければ0。カバーの出入りの判定に使う。
			const Engine::Vector3& GetMoveInputDirection() const noexcept { return m_moveInputDirection; }

			// 1秒あたりの最大旋回角をラジアンで設定・取得する。
			void SetTurnSpeed(float radiansPerSecond) noexcept;
			float GetTurnSpeed() const noexcept { return m_turnSpeed; }
			// カバー中（構えていない時）に向きを変える時の滑らかさ（だいたい回り終えるまでの秒数）。
			// 回り始めと回り終わりを緩やかにする（速さの上限はSetTurnSpeedのまま）。0なら、ふだんと同じ一定の速さで回る。
			// 変えるのは体の向きだけで、壁に沿って動く速さ・動き出す時は変えない。
			void SetCoverTurnSmoothSeconds(float seconds) noexcept;
			float GetCoverTurnSmoothSeconds() const noexcept { return m_coverTurnSmoothSeconds; }

			// 速さ・旋回・落下の値を、主人公の調整値として出す。
			const char* GetTypeName() const noexcept override { return "PlayerController"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			// Transformと外部Componentはいずれも非所有参照。
			void ResolveTransform() noexcept;
			// Ctrlの押し方（短押し・長押し）と、伏せる・起きる途中の時間から、姿勢を1フレームぶん進める。
			// isCrouchButtonHeldは、今Ctrlを押しているか。
			void UpdatePosture(bool isCrouchButtonHeld, float deltaTime) noexcept;
			void BeginPostureTransition(PostureTransition transition) noexcept;
			// 伏せた体の前後の、壁までの空き（ワールド単位。見つからなければレイの長さ）。positionは足元、yawは体の向き。
			struct ProneSpace {
				float Front = 0.0f;
				float Back = 0.0f;
			};
			ProneSpace MeasureProneSpace(const Engine::Vector3& position, float yaw) const;
			// 前後の空きに、見た目の体が収まるずらし量を求める。outOverlapは、ずらしても前後へはみ出す長さ。
			// outPushを渡すと、ずらせる上限を超える分を「当たり判定を体の向きに沿って動かす量（前が正）」として返し、
			// 動かせば収まる時のoutOverlapは0にする（前後の空きが体より短い時は、動かしても収まらないので0のまま）。
			float FitProneBody(const ProneSpace& space, float& outOverlap, float* outPush = nullptr) const noexcept;
			// 伏せた体をcurrentYawからnewYawへ回してよいか。回った後に、体を前後へ動かしても壁の間に収まらず、
			// はみ出しが今より増えるなら回らない。
			bool CanTurnProne(const Engine::Vector3& position, float currentYaw, float newYaw) const;

			Engine::Component::Transform* m_transform = nullptr;
			Engine::Component::CameraController* m_camera = nullptr;
			Engine::Component::Collider* m_playerCollider = nullptr;
			float m_moveSpeed = 90.0f;
			float m_runSpeed = 240.0f;
			float m_crouchSpeed = 60.0f;
			float m_proneSpeed = 30.0f;
			float m_proneBackSpeed = 20.0f;
			float m_turnSpeed = Engine::PI * 3.0f; // 1秒あたり540度。
			// 伏せている間に向きを変える速さ（ラジアン/秒）。体が長く床に付いているので、ふだんより遅く回る。
			float m_proneTurnSpeed = Engine::PI;
			// 構え中、前のフレームのカメラの水平の向き（ラジアン）。体をカメラが回った分だけ一緒に回すのに使う。
			float m_lastAimCameraYaw = 0.0f;
			bool m_hasLastAimCameraYaw = false;
			// Ctrlをこれ以上押し続けると長押し（伏せる）とみなす秒数。
			float m_proneHoldSeconds = 0.3f;
			// 伏せる・しゃがみへ起きる・立ち上がるのにかける秒数（その間は動けない）。
			// 見た目のモーション（Mixamo の Crouch To Prone・Prone To Crouch Transition）は、どちらも1.8秒のうち約1.2〜1.4秒で動き終えるので、1.5倍で見せる。
			float m_proneDownSeconds = 1.2f;
			float m_proneToCrouchSeconds = 1.2f;
			float m_proneToStandSeconds = 1.2f;
			// しゃがむ・立つ秒数（見た目のモーションを混ぜる秒数）。
			float m_crouchChangeSeconds = 0.1f;
			// 伏せた体の前後の長さと、見た目の体のずらし量・はみ出す長さ。
			float m_proneBodyFront = 60.0f;
			float m_proneBodyBack = 50.0f;
			float m_proneBodyShift = 0.0f;
			float m_proneBodyOverlap = 0.0f;
			// 姿勢の移り変わり（伏せる・起きる途中）と、その経過秒数。
			PostureTransition m_postureTransition = PostureTransition::None;
			float m_postureTransitionElapsed = 0.0f;
			// Ctrlの押し方。押した時の姿勢から、短押し・長押しで行き先が変わる。
			bool m_wasCrouchButtonHeld = false;
			bool m_isCrouchHoldPending = false;		// 押している途中で、まだ短押しか長押しか決まっていない
			bool m_crouchPressFromCrouch = false;	// しゃがんでいる時に押した（短押しなら離した時に立つ）
			float m_crouchHoldElapsed = 0.0f;
			bool m_scriptedCrouchHeld = false;
			float m_surfaceNormalThreshold = 0.7f;
			float m_gravityAcceleration = 70.0f;
			float m_maxFallSpeed = 60.0f;
			float m_maxVerticalDeltaTime = 1.0f / 30.0f;
			float m_verticalVelocity = 0.0f;
			// 接触情報はLateUpdateで更新し、次フレームのUpdateで移動制御へ使う。
			bool m_isGrounded = false;
			bool m_isCeilingBlocked = false;
			bool m_isControlEnabled = true;
			bool m_isCrouching = false;
			bool m_isProne = false;
			bool m_isRunning = false;
			bool m_isMoving = false;
			bool m_isCrawlingBackward = false;
			float m_intendedSpeed = 0.0f;
			bool m_isAiming = false;
			bool m_isInCover = false;
			Engine::Vector3 m_coverNormal = Engine::Vector3::Zero;
			Engine::Vector3 m_coverFacing = Engine::Vector3::Zero;
			bool m_isCoverMovementLocked = false;
			float m_coverSideSpeed = 60.0f;
			// カバー中に向きを変える時の滑らかさ（秒）と、残りの角度が減っている速さ（ラジアン/秒。滑らかに回している間だけ使う）。
			float m_coverTurnSmoothSeconds = 0.15f;
			float m_coverTurnVelocity = 0.0f;
			Engine::Vector3 m_moveInputDirection = Engine::Vector3::Zero;
			// キーボードの代わりに使う移動入力。
			bool m_hasScriptedInput = false;
			float m_scriptedForward = 0.0f;
			float m_scriptedRight = 0.0f;
			bool m_scriptedRun = false;
			bool m_scriptedWorldSpace = false;
		};
	} // namespace Component
} // namespace Game
