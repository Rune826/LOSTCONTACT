//! @file PlayerController.h
//! @brief Playerの移動・走り・しゃがみ・匍匐・落下・カバー中の動きを受け持つPlayerControllerコンポーネント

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
		//! WASDをカメラ基準の水平移動へ変換し、空中では重力で落下させる、Playerの操作コンポーネント。
		//! @detail Shiftを押している間は走り、Ctrlの短押しでしゃがみを切り替え、長押しで伏せる（匍匐）。しゃがみ・匍匐中に走り出すと立ち上がる。
		//! Updateで位置と上下速度を更新し、衝突解決後のLateUpdateで接地・天井状態を確定する。
		class PlayerController final : public Engine::Component::Component {
		public:
			//  カメラとPlayerのColliderを受け取って作る。
			//! @param [in] camera         移動の向きを決めるカメラ。Sceneが所有し、このComponentより長く生存させる
			//! @param [in] playerCollider 接地・天井の接触を読むPlayerのCollider。Sceneが所有し、このComponentより長く生存させる
			explicit PlayerController(
				Engine::Component::CameraController* camera,
				Engine::Component::Collider* playerCollider) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			//  操作を受け付けるかを設定する。
			//! @param [in] enabled falseにすると移動・旋回・落下と姿勢の切り替えを止め、保持中の上下速度も破棄する
			void SetControlEnabled(bool enabled) noexcept;
			//! 操作を受け付けるかを返す。
			//! @retval true  操作を受け付ける
			//! @retval false 移動・旋回・落下と姿勢の切り替えを止めている
			bool IsControlEnabled() const noexcept {
				return m_isControlEnabled;
			}

			//  接触情報を読むPlayerのColliderを差し替える。
			//! @param [in] collider PlayerのCollider。nullptrなら接地・天井の状態を解く
			void SetPlayerCollider(
				Engine::Component::Collider* collider) noexcept;

			//  床または天井として扱う、接触法線のY成分のしきい値を設定する。
			//! @param [in] value 接触法線のY成分がこの値以上なら、床または天井として扱う。0以下・1より大きい・有限でなければ何もしない
			void SetSurfaceNormalThreshold(float value) noexcept;
			//! 床または天井として扱う、接触法線のY成分のしきい値を返す。
			//! @return 接触法線のY成分のしきい値
			float GetSurfaceNormalThreshold() const noexcept {
				return m_surfaceNormalThreshold;
			}

			//! 接地しているかを返す。
			//! @retval true  直前のLateUpdateで床に接していた
			//! @retval false 直前のLateUpdateで床に接していなかった
			bool IsGrounded() const noexcept { return m_isGrounded; }
			//! 天井に頭が当たっているかを返す。
			//! @retval true  直前のLateUpdateで天井に接していた
			//! @retval false 直前のLateUpdateで天井に接していなかった
			bool IsCeilingBlocked() const noexcept {
				return m_isCeilingBlocked;
			}

			//  落下の加速度を設定する。
			//! @param [in] value 重力の加速度（units/s^2）。負か有限でなければ何もしない
			void SetGravityAcceleration(float value) noexcept;
			//! 落下の加速度を返す。
			//! @return 重力の加速度（units/s^2）
			float GetGravityAcceleration() const noexcept {
				return m_gravityAcceleration;
			}

			//  落ちる速さの上限を設定する。
			//! @param [in] value 落ちる速さの上限（units/s）。負か有限でなければ何もしない
			void SetMaxFallSpeed(float value) noexcept;
			//! 落ちる速さの上限を返す。
			//! @return 落ちる速さの上限（units/s）
			float GetMaxFallSpeed() const noexcept {
				return m_maxFallSpeed;
			}

			//  上下運動だけに適用する、1フレームの最大経過秒数を設定する。
			//! @param [in] value 1フレームの最大経過秒数。フレーム停止時の大移動を抑え、薄い床を飛び越えにくくする。0以下か有限でなければ何もしない
			void SetMaxVerticalDeltaTime(float value) noexcept;
			//! 上下運動だけに適用する、1フレームの最大経過秒数を返す。
			//! @return 1フレームの最大経過秒数
			float GetMaxVerticalDeltaTime() const noexcept {
				return m_maxVerticalDeltaTime;
			}

			//! 上下の速度を返す。
			//! @return 上下の速度（units/s。上が正）
			float GetVerticalVelocity() const noexcept {
				return m_verticalVelocity;
			}
			//  立って歩く速さを設定する。
			//! @param [in] moveSpeed 1秒あたりの移動距離。負か有限でなければ何もしない
			void SetMoveSpeed(float moveSpeed) noexcept;
			//! 立って歩く速さを返す。
			//! @return 1秒あたりの移動距離
			float GetMoveSpeed() const noexcept { return m_moveSpeed; }
			//  走る速さを設定する。
			//! @param [in] runSpeed 1秒あたりの移動距離。負か有限でなければ何もしない
			void SetRunSpeed(float runSpeed) noexcept;
			//! 走る速さを返す。
			//! @return 1秒あたりの移動距離
			float GetRunSpeed() const noexcept { return m_runSpeed; }
			//  しゃがみ歩きの速さを設定する。
			//! @param [in] crouchSpeed 1秒あたりの移動距離。負か有限でなければ何もしない
			void SetCrouchSpeed(float crouchSpeed) noexcept;
			//! しゃがみ歩きの速さを返す。
			//! @return 1秒あたりの移動距離
			float GetCrouchSpeed() const noexcept { return m_crouchSpeed; }

			//  匍匐で這い進む速さを設定する。
			//! @param [in] proneSpeed 1秒あたりの移動距離。負か有限でなければ何もしない
			void SetProneSpeed(float proneSpeed) noexcept;
			//! 匍匐で這い進む速さを返す。
			//! @return 1秒あたりの移動距離
			float GetProneSpeed() const noexcept { return m_proneSpeed; }
			//  伏せたまま、Sで足から下がる速さを設定する。
			//! @param [in] speed 足から下がる速さ（units/s）。負か有限でなければ何もしない
			void SetProneBackSpeed(float speed) noexcept;
			//! 伏せたまま、Sで足から下がる速さを返す。
			//! @return 足から下がる速さ（units/s）
			float GetProneBackSpeed() const noexcept { return m_proneBackSpeed; }

			//! 姿勢の移り変わり（伏せる・起きる途中）。
			//! @detail 途中は動けず、向きも変えない。見た目（CharacterFigure）がモーションを選ぶのに使う。
			enum class PostureTransition {
				None,			//!< 移り変わりの途中ではない
				ToProne,		//!< しゃがみから伏せる（立ちからは、しゃがみ始めてから伏せる）
				ProneToCrouch,	//!< 伏せた所から、しゃがみへ起きる
				ProneToStand,	//!< 伏せた所から立ち上がる（Shiftで走り出す時）
			};

			//! しゃがんでいるかを返す。
			//! @detail Ctrlの短押しで切り替わり、走り出すと解除される。
			//! @retval true  しゃがんでいる
			//! @retval false 立っている・伏せている
			bool IsCrouching() const noexcept { return m_isCrouching; }
			//  しゃがみを直接切り替える。しゃがむと伏せた状態は解く。
			//! @param [in] crouching trueでしゃがむ、falseで立つ。どちらでも伏せた状態と移り変わりの途中は解く
			void SetCrouching(bool crouching) noexcept;
			//! 伏せている（匍匐）かを返す。
			//! @detail 立ち・しゃがみからCtrlを長押しすると伏せ、伏せた所でCtrlを短く押すとしゃがみに戻る。
			//! @retval true  伏せている。伏せる途中（ToProne）からtrue
			//! @retval false 伏せていない。起きる途中（ProneToCrouch・ProneToStand）からfalse
			bool IsProne() const noexcept { return m_isProne; }
			//  伏せた状態を、移り変わりなしで直接決める。伏せるとしゃがみは解く。
			//! @param [in] prone trueで伏せる
			void SetProne(bool prone) noexcept;
			//! 今の姿勢の移り変わりを返す。
			//! @return 今の姿勢の移り変わり。移り変わりが無ければNone
			PostureTransition GetPostureTransition() const noexcept { return m_postureTransition; }
			//  今の姿勢の移り変わりの進み具合を返す。
			//! @return 進み具合（0〜1）。移り変わりが無ければ0
			float GetPostureTransitionProgress() const noexcept;
			//  姿勢の移り変わりにかける秒数を返す。
			//! @param [in] transition 調べる移り変わり
			//! @return 移り変わりにかける秒数（見た目のモーションは、この秒数で再生し終える）。Noneなら0
			float GetPostureTransitionSeconds(PostureTransition transition) const noexcept;
			//! 伏せる・起きる途中か（動けない）を返す。
			//! @retval true  伏せる・起きる途中
			//! @retval false 移り変わりの途中ではない
			bool IsChangingPosture() const noexcept { return m_postureTransition != PostureTransition::None; }

			//  立ちからしゃがむ・しゃがみから立つのにかける秒数を設定する。
			//! @param [in] seconds 見た目のモーションが、この秒数で混ざる（操作の切り替えは押した瞬間）。
			//! カメラの高さが移る秒数は、PlayerCameraが別に持つ。負か有限でなければ何もしない
			void SetCrouchChangeSeconds(float seconds) noexcept;
			//! 立ちからしゃがむ・しゃがみから立つのにかける秒数を返す。
			//! @return 見た目のモーションを混ぜる秒数
			float GetCrouchChangeSeconds() const noexcept { return m_crouchChangeSeconds; }

			//  伏せた体の、腰から前（手・頭）と後ろ（つま先）までの長さを設定する。
			//! @param [in] front 腰から前（手・頭）までの長さ（ワールド単位）
			//! @param [in] back  腰から後ろ（つま先）までの長さ（ワールド単位）
			void SetProneBodyExtents(float front, float back) noexcept;
			//! 伏せた体の、腰から前（手・頭）までの長さを返す。
			//! @return 腰から前までの長さ（ワールド単位）
			float GetProneBodyFront() const noexcept { return m_proneBodyFront; }
			//! 伏せた体の、腰から後ろ（つま先）までの長さを返す。
			//! @return 腰から後ろまでの長さ（ワールド単位）
			float GetProneBodyBack() const noexcept { return m_proneBodyBack; }
			//! 伏せている間（伏せる・起きる途中も）、見た目の体を体の向きの前後へずらす量を返す。
			//! @detail 前後の空きに体が収まる所までずらす（壁際で伏せた時など）。ずらせる量には上限がある。
			//! @return ずらす量（ワールド単位。前が正、後ろが負）。伏せていなければ0
			float GetProneBodyShift() const noexcept { return m_proneBodyShift; }
			//! GetProneBodyShiftのずらし方をしても、見た目の体が前後の壁へはみ出す長さを返す。
			//! @return はみ出す長さ（前後の空きが体より短い所）。収まっていれば0
			float GetProneBodyOverlap() const noexcept { return m_proneBodyOverlap; }
			//! 直前のUpdateで、伏せたままSで足から下がっていたかを返す。
			//! @detail 見た目が、這う動きを逆に再生するのに使う。
			//! @retval true  足から下がっていた（壁に阻まれて下がれない間も、Sを押していればtrue）
			//! @retval false 下がっていなかった
			bool IsCrawlingBackward() const noexcept { return m_isCrawlingBackward; }

			//  キーボードの代わりに使う移動入力を設定する。
			//! @param [in] forward    前後の入力（-1～1）
			//! @param [in] right      左右の入力（-1～1）
			//! @param [in] run        走るキーを押しているか
			//! @param [in] worldSpace trueなら、カメラの向きではなく世界の+Zを前、+Xを右として動く（カメラが回っても結果が変わらない）
			void SetScriptedInput(float forward, float right, bool run, bool worldSpace = false) noexcept;
			//! キーボードのCtrlの代わりに、しゃがみのボタンを押している・離しているとする。
			//! @detail 自己検証から短押し・長押しを作る時に使う。キーボードのCtrlと、どちらかが押されていれば押している扱い。
			//! @param [in] held trueで押している、falseで離している
			void SetScriptedCrouchButton(bool held) noexcept { m_scriptedCrouchHeld = held; }
			//! キーボードの代わりに使う移動入力をやめ、WASDとShiftを読む状態へ戻す。
			void ClearScriptedInput() noexcept { m_hasScriptedInput = false; }
			//! 直前のUpdateで走っていたかを返す。
			//! @retval true  Shiftを押しながら移動入力があり、走っていた
			//! @retval false 走っていなかった
			bool IsRunning() const noexcept { return m_isRunning; }
			//! 直前のUpdateで移動入力があったかを返す。
			//! @retval true  移動入力があった（伏せる・起きる途中は無かった扱い）
			//! @retval false 移動入力が無かった
			bool IsMoving() const noexcept { return m_isMoving; }
			//! 直前のUpdateの入力どおりに進めた時の速さを返す。
			//! @detail 壁などに阻まれて実際には進めていない間も、入力があれば0にならない
			//! （見た目が、進めない間も歩く・走る・這う動きを続けるのに使う。企画書「見た目（初版の値）」の「進めない時」）。
			//! @return 速さ（units/s。走り・歩き・しゃがみ・匍匐の速さ）。入力が無い・操作が止まっている・伏せる／起きる途中・カバー中は0
			float GetIntendedSpeed() const noexcept { return m_intendedSpeed; }
			//! 麻酔銃を構えているかを設定する。
			//! @detail 構え中は走れず、止まっていてもカメラの向きへ向き直る（横歩きになる）。
			//! @param [in] aiming trueで構える
			void SetAiming(bool aiming) noexcept { m_isAiming = aiming; }
			//! 麻酔銃を構えているかを返す。
			//! @retval true  構えている
			//! @retval false 構えていない
			bool IsAiming() const noexcept { return m_isAiming; }
			//  カメラが見ている向きの上下の角度を返す。
			//! @return 上下の角度（ラジアン。水平が0、上を見ると正）。カメラが無ければ0
			float GetViewPitch() const noexcept;
			//  カバー（壁に肩を付けている状態）に入る。
			//! @param [in] wallNormal 壁の外向きの水平な向き
			//! @param [in] facing     壁に沿って向く向き（壁に沿った2方向のうち、これに近い方にそろえる）
			//! @param [in] sideSpeed  壁に沿って動く速さ
			void EnterCover(const Engine::Vector3& wallNormal, const Engine::Vector3& facing, float sideSpeed) noexcept;
			//! カバーを出る。動きを止める指定と、滑らかに回している速さも解く。
			void ExitCover() noexcept { m_isInCover = false; m_isCoverMovementLocked = false; m_coverTurnVelocity = 0.0f; }
			//! カバー中かを返す。
			//! @retval true  カバー中
			//! @retval false カバー中ではない
			bool IsInCover() const noexcept { return m_isInCover; }
			//! カバーしている壁の外向きの向きを返す。
			//! @return 壁の外向きの水平な向き（長さ1）
			const Engine::Vector3& GetCoverNormal() const noexcept { return m_coverNormal; }
			//! カバー中に、壁に沿って向いている向きを返す。
			//! @return 壁に沿って向いている向き（長さ1）
			const Engine::Vector3& GetCoverFacing() const noexcept { return m_coverFacing; }
			//  カバー中に向く側を、壁に沿った2方向のうちhintに近い方へ変える。
			//! @param [in] hint 向きたい向き。カバー中でない時と、hintが壁に沿った向きの成分を持たない時は何もしない
			void SetCoverFacing(const Engine::Vector3& hint) noexcept;
			//! カバー中でも動かないようにするかを設定する。
			//! @param [in] locked trueの間はカバー中でも動かない（端から体を出して構えている間など）
			void SetCoverMovementLocked(bool locked) noexcept { m_isCoverMovementLocked = locked; }
			//! カバー中に、壁に沿う速さだけを変える。
			//! @param [in] speed 壁に沿う速さ。0以上の有限値だけ受け付ける
			void SetCoverSideSpeed(float speed) noexcept
			{
				if (std::isfinite(speed) && speed >= 0.0f) {
					m_coverSideSpeed = speed;
				}
			}
			//! 直前のUpdateで入力された移動の向きを返す。
			//! @detail カバーの出入りの判定に使う。
			//! @return 移動の向き（世界の水平で長さ1）。入力が無ければ0
			const Engine::Vector3& GetMoveInputDirection() const noexcept { return m_moveInputDirection; }

			//  1秒あたりの最大旋回角をラジアンで設定する。
			//! @param [in] radiansPerSecond 1秒あたりの最大旋回角（ラジアン）。負か有限でなければ何もしない
			void SetTurnSpeed(float radiansPerSecond) noexcept;
			//! 1秒あたりの最大旋回角を返す。
			//! @return 1秒あたりの最大旋回角（ラジアン）
			float GetTurnSpeed() const noexcept { return m_turnSpeed; }
			//  カバー中（構えていない時）に向きを変える時の滑らかさを設定する。
			//! @param [in] seconds だいたい回り終えるまでの秒数。0なら、ふだんと同じ一定の速さで回る。負か有限でなければ何もしない
			void SetCoverTurnSmoothSeconds(float seconds) noexcept;
			//! カバー中（構えていない時）に向きを変える時の滑らかさを返す。
			//! @return だいたい回り終えるまでの秒数
			float GetCoverTurnSmoothSeconds() const noexcept { return m_coverTurnSmoothSeconds; }

			//! 型名「PlayerController」を返す。
			//! @return "PlayerController"
			const char* GetTypeName() const noexcept override { return "PlayerController"; }
			//  速さ・旋回・落下の値を、Playerの調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			//  同じGameObjectのTransformを探して覚える。
			void ResolveTransform() noexcept;
			//  Ctrlの押し方（短押し・長押し）と、伏せる・起きる途中の時間から、姿勢を1フレームぶん進める。
			//! @param [in] isCrouchButtonHeld 今Ctrl（またはSetScriptedCrouchButtonのボタン）を押しているか
			//! @param [in] deltaTime          進める秒数
			void UpdatePosture(bool isCrouchButtonHeld, float deltaTime) noexcept;
			//  姿勢の移り変わりを始める。
			//! @param [in] transition 始める移り変わり。かける秒数が0なら、移り変わりなしで終える
			void BeginPostureTransition(PostureTransition transition) noexcept;
			//! 伏せた体の前後の、壁までの空き（ワールド単位。見つからなければレイの長さ）。
			struct ProneSpace {
				float Front = 0.0f;	//!< 体の向きの前の空き
				float Back = 0.0f;	//!< 体の向きの後ろの空き
			};
			//  伏せた体の前後の、壁までの空きを測る。
			//! @param [in] position 足元の位置
			//! @param [in] yaw      体の向き（ラジアン。+Zを0、+Xへ回すと正）
			//! @return 前後の空き
			ProneSpace MeasureProneSpace(const Engine::Vector3& position, float yaw) const;
			//  前後の空きに、見た目の体が収まるずらし量を求める。
			//! @param [in]  space      前後の空き
			//! @param [out] outOverlap ずらしても前後へはみ出す長さ
			//! @param [out] outPush    渡すと、ずらせる上限を超える分を「当たり判定を体の向きに沿って動かす量（前が正）」として返し、
			//! 動かせば収まる時のoutOverlapは0にする（前後の空きが体より短い時は、動かしても収まらないので0のまま）。nullptrでもよい
			//! @return 見た目の体をずらす量（前が正。上限あり）
			float FitProneBody(const ProneSpace& space, float& outOverlap, float* outPush = nullptr) const noexcept;
			//  伏せた体をcurrentYawからnewYawへ回してよいかを調べる。
			//! @param [in] position   足元の位置
			//! @param [in] currentYaw 今の体の向き（ラジアン）
			//! @param [in] newYaw     回った後の体の向き（ラジアン）
			//! @retval true  回ってよい
			//! @retval false 回った後に、体を前後へ動かしても壁の間に収まらず、はみ出しが今より増えるので回らない
			bool CanTurnProne(const Engine::Vector3& position, float currentYaw, float newYaw) const;

			Engine::Component::Transform* m_transform = nullptr;	//!< Playerの位置と向き。同じGameObjectが所有する。所有権は持たない
			Engine::Component::CameraController* m_camera = nullptr;	//!< 移動の向きを決めるカメラ。所有権は持たない
			Engine::Component::Collider* m_playerCollider = nullptr;	//!< 接触を読むPlayerのCollider。所有権は持たない
			float m_moveSpeed = 90.0f;	//!< 立って歩く速さ（units/s）
			float m_runSpeed = 240.0f;	//!< 走る速さ（units/s）
			float m_crouchSpeed = 60.0f;	//!< しゃがみ歩きの速さ（units/s）
			float m_proneSpeed = 30.0f;	//!< 匍匐で這い進む速さ（units/s）
			float m_proneBackSpeed = 20.0f;	//!< 伏せたまま、Sで足から下がる速さ（units/s）
			float m_turnSpeed = Engine::PI * 3.0f; //!< 1秒あたりの最大旋回角（ラジアン。1秒あたり540度）。
			//! 伏せている間に向きを変える速さ（ラジアン/秒）。体が長く床に付いているので、ふだんより遅く回る。
			float m_proneTurnSpeed = Engine::PI;
			//! 構え中、前のフレームのカメラの水平の向き（ラジアン）。体をカメラが回った分だけ一緒に回すのに使う。
			float m_lastAimCameraYaw = 0.0f;
			bool m_hasLastAimCameraYaw = false;	//!< m_lastAimCameraYawが使えるか
			float m_proneHoldSeconds = 0.3f;	//!< Ctrlをこれ以上押し続けると長押し（伏せる）とみなす秒数。
			//! 伏せるのにかける秒数（その間は動けない）。
			//! @detail 伏せる・しゃがみへ起きる・立ち上がる秒数は、見た目のモーション（Mixamo の Crouch To Prone・Prone To Crouch Transition）が、
			//! どちらも1.8秒のうち約1.2〜1.4秒で動き終えるので、1.5倍で見せる。
			float m_proneDownSeconds = 1.2f;
			float m_proneToCrouchSeconds = 1.2f;	//!< 伏せた所から、しゃがみへ起きるのにかける秒数（その間は動けない）
			float m_proneToStandSeconds = 1.2f;	//!< 伏せた所から立ち上がるのにかける秒数（その間は動けない）
			float m_crouchChangeSeconds = 0.1f;	//!< しゃがむ・立つ秒数（見た目のモーションを混ぜる秒数）。
			float m_proneBodyFront = 60.0f;	//!< 伏せた体の、腰から前（手・頭）までの長さ
			float m_proneBodyBack = 50.0f;	//!< 伏せた体の、腰から後ろ（つま先）までの長さ
			float m_proneBodyShift = 0.0f;	//!< 見た目の体を前後へずらす量（前が正）
			float m_proneBodyOverlap = 0.0f;	//!< ずらしても、見た目の体が前後の壁へはみ出す長さ
			PostureTransition m_postureTransition = PostureTransition::None;	//!< 姿勢の移り変わり（伏せる・起きる途中）
			float m_postureTransitionElapsed = 0.0f;	//!< 姿勢の移り変わりを始めてからの秒数
			//! 前のフレームでCtrlを押していたか。
			//! @detail Ctrlの押し方は、押した時の姿勢から、短押し・長押しで行き先が変わる。
			bool m_wasCrouchButtonHeld = false;
			bool m_isCrouchHoldPending = false;		//!< 押している途中で、まだ短押しか長押しか決まっていない
			bool m_crouchPressFromCrouch = false;	//!< しゃがんでいる時に押した（短押しなら離した時に立つ）
			float m_crouchHoldElapsed = 0.0f;	//!< Ctrlを押してからの秒数（短押しか長押しかを決めるのに使う）
			bool m_scriptedCrouchHeld = false;	//!< キーボードのCtrlの代わりに、しゃがみのボタンを押しているか
			float m_surfaceNormalThreshold = 0.7f;	//!< 接触法線のY成分がこの値以上なら、床または天井として扱う
			float m_gravityAcceleration = 70.0f;	//!< 重力の加速度（units/s^2）
			float m_maxFallSpeed = 60.0f;	//!< 落ちる速さの上限（units/s）
			float m_maxVerticalDeltaTime = 1.0f / 30.0f;	//!< 上下運動だけに適用する1フレームの最大経過秒数
			float m_verticalVelocity = 0.0f;	//!< 上下の速度（units/s。上が正）
			//! 接地しているか。
			//! @detail 接触情報はLateUpdateで更新し、次フレームのUpdateで移動制御へ使う。
			bool m_isGrounded = false;
			bool m_isCeilingBlocked = false;	//!< 天井に頭が当たっているか（LateUpdateで更新する）
			bool m_isControlEnabled = true;	//!< 操作を受け付けるか
			bool m_isCrouching = false;	//!< しゃがんでいるか
			bool m_isProne = false;	//!< 伏せているか
			bool m_isRunning = false;	//!< 直前のUpdateで走っていたか
			bool m_isMoving = false;	//!< 直前のUpdateで移動入力があったか
			bool m_isCrawlingBackward = false;	//!< 直前のUpdateで、伏せたままSで足から下がっていたか
			float m_intendedSpeed = 0.0f;	//!< 直前のUpdateの入力どおりに進めた時の速さ（units/s）
			bool m_isAiming = false;	//!< 麻酔銃を構えているか
			bool m_isInCover = false;	//!< カバー中か
			Engine::Vector3 m_coverNormal = Engine::Vector3::Zero;	//!< カバーしている壁の外向きの水平な向き
			Engine::Vector3 m_coverFacing = Engine::Vector3::Zero;	//!< カバー中に、壁に沿って向いている向き
			bool m_isCoverMovementLocked = false;	//!< trueの間はカバー中でも動かない
			float m_coverSideSpeed = 60.0f;	//!< カバー中に壁に沿って動く速さ（units/s）
			float m_coverTurnSmoothSeconds = 0.15f;	//!< カバー中に向きを変える時の滑らかさ（秒）
			float m_coverTurnVelocity = 0.0f;	//!< 残りの角度が減っている速さ（ラジアン/秒。滑らかに回している間だけ使う）
			Engine::Vector3 m_moveInputDirection = Engine::Vector3::Zero;	//!< 直前のUpdateで入力された移動の向き（世界の水平で長さ1）
			bool m_hasScriptedInput = false;	//!< キーボードの代わりに使う移動入力を使っているか
			float m_scriptedForward = 0.0f;	//!< キーボードの代わりに使う前後の入力（-1～1）
			float m_scriptedRight = 0.0f;	//!< キーボードの代わりに使う左右の入力（-1～1）
			bool m_scriptedRun = false;	//!< キーボードの代わりに使う走るキー
			bool m_scriptedWorldSpace = false;	//!< キーボードの代わりに使う入力を、世界の+Zを前、+Xを右として読むか
		};
	} // namespace Component
} // namespace Game
