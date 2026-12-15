//! @file PlayerController.cpp
//! @brief PlayerControllerコンポーネントの実装

#include "PlayerController.h"

#include <algorithm>
#include <cmath>

#include "../../../Engine/Component/CameraController/CameraController.h"
#include "../../../Engine/Component/Collider/Collider.h"
#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../../Engine/Utility/Easing.h"

namespace Game {
		namespace Component {
			namespace {
				//! 方向ベクトルを安全に正規化できるか判断するためのしきい値。
				constexpr float MovementEpsilon = 1.0e-8f;
				//! カバー中、移動入力のうち壁に沿った成分がこれ以上あれば横へ動く（壁へ押すだけの入力では動かない）。
				constexpr float CoverSideInputThreshold = 0.3f;
				//! カバー中に、これより大きく向きを変える時は、壁の側ではなく壁の外向きを通って回る（ほぼ反対を向く時）。
				//! @detail 構えを離して進む向きへ戻る時（90°前後）は、近い方へ回る。
				constexpr float CoverOutsideTurnAngle = Engine::PI * 2.0f / 3.0f;
				//! 伏せた体の前後の壁を探すレイの対象。壁・柱・箱・ロッカー（Wallレイヤー）を探す。
				constexpr Engine::LayerMask ProneBodyMask = Engine::LayerMask::FromLayer(Engine::CollisionLayer::Wall);
				//! 伏せた体の前後の壁を探すレイの、足元からの高さ（床すれすれ。伏せた体の胴の高さ）。
				constexpr float ProneRayHeight = 12.0f;
				//! 見た目の体と壁の間に残す隙間。
				constexpr float ProneClearance = 3.0f;
				//! 見た目の体を前後へずらせる量の上限（大きくずらすと、体が当たり判定から離れて見える）。
				constexpr float ProneMaxBodyShift = 30.0f;
				//! レイの長さの余裕（体の長さ＋ずらせる量より先の壁は、見なくてよい）。
				constexpr float ProneRayMargin = 10.0f;
				//! 回った後の向きで、見た目の体のはみ出しが今より増えるかを比べる時の誤差。
				constexpr float ProneOverlapEpsilon = 0.01f;
				//! 見た目の体をずらしても壁に収まらない時に、当たり判定ごと体の向きに沿って動かす速さ（units/s）。
				//! @detail 壁際で向きを変える時、頭や足の先が壁をなぞる速さ（体の長さ約63 × 毎秒180°＝約200）に追いつける値。
				constexpr float ProneSettleSpeed = 240.0f;
		}

		//----------------------------------------------------------------------------
		//! カメラとPlayerのColliderを受け取って作る。
		//----------------------------------------------------------------------------
		PlayerController::PlayerController(
			Engine::Component::CameraController* camera,
			Engine::Component::Collider* playerCollider) noexcept
			: m_camera(camera),
			m_playerCollider(playerCollider)
		{
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのTransformを探す。
		//! @detail Transformが無ければ、エラーを出してこのコンポーネントを止める。
		//----------------------------------------------------------------------------
		void PlayerController::Init()
		{
			ResolveTransform();
			if (!m_transform) {
				Engine::LogError("PlayerControllerには、先に追加したTransformが必要です。");
				SetActive(false);
			}
		}

		//----------------------------------------------------------------------------
		//! 入力から姿勢・走り・移動・向きを1フレームぶん進め、落下を足して、位置をTransformへ書き込む。
		//! @detail 操作を止めている間は、上下速度を捨てるだけでTransformを動かさない。
		//! 構え中はカメラの向き、カバー中（構えていない時）は壁に沿った向き、それ以外は移動する向きへ向き直る。
		//! 伏せている間は、体の向きへだけ這い進み、前後の空きに見た目の体が収まるように、ずらし量と当たり判定の位置を決める。
		//! 接地・天井の状態は、直前のLateUpdateで確定した物を使う。
		//----------------------------------------------------------------------------
		void PlayerController::Update(float deltaTime)
		{
			// 走り・移動は毎フレームの入力から作り直し、早期リターン時に前フレームの値を残さない。
			m_isRunning = false;
			m_isMoving = false;
			m_isCrawlingBackward = false;
			m_intendedSpeed = 0.0f;
			m_moveInputDirection = Engine::Vector3::Zero;

			// 操作停止中は接触確認だけをLateUpdateへ残し、Transformを一切動かさない。
			if (!m_isControlEnabled) {
				m_verticalVelocity = 0.0f;
				return;
			}

			if (!m_transform) {
				ResolveTransform();
			}

			// 不正な経過時間で位置や速度へNaNが伝播するのを防ぐ。
			if (!m_transform ||
				!m_camera ||
				!std::isfinite(deltaTime) ||
				deltaTime <= 0.0f) {
				return;
			}

			auto& input = Engine::Manager::InputManager::Instance();
			const float forwardInput = m_hasScriptedInput
				? m_scriptedForward
				: (input.IsKeyPressed(DIK_W) ? 1.0f : 0.0f) -
					(input.IsKeyPressed(DIK_S) ? 1.0f : 0.0f);
			const float rightInput = m_hasScriptedInput
				? m_scriptedRight
				: (input.IsKeyPressed(DIK_D) ? 1.0f : 0.0f) -
					(input.IsKeyPressed(DIK_A) ? 1.0f : 0.0f);
			m_isMoving = forwardInput != 0.0f || rightInput != 0.0f;

			// Ctrlの短押しでしゃがみを切り替え、長押しで伏せる（企画書「匍匐（初版の値）」）。
			const bool isCrouchButtonHeld = m_scriptedCrouchHeld ||
				input.IsKeyPressed(DIK_LCONTROL) || input.IsKeyPressed(DIK_RCONTROL);
			UpdatePosture(isCrouchButtonHeld, deltaTime);

			// Shiftを押しながら動くと、しゃがみを解いて走る（構え中・カバー中は走れない）。
			// 伏せている時は、まず立ち上がる（立ち上がる間は動けず、立ち上がった後も押していれば走る）。
			const bool isRunHeld = m_hasScriptedInput
				? m_scriptedRun
				: input.IsKeyPressed(DIK_LSHIFT) || input.IsKeyPressed(DIK_RSHIFT);
			if (isRunHeld && m_isMoving && !m_isAiming && !m_isInCover && !IsChangingPosture()) {
				m_isCrouchHoldPending = false;
				if (m_isProne) {
					m_isProne = false;
					m_isCrouching = false;
					BeginPostureTransition(PostureTransition::ProneToStand);
				}
				else {
					m_isCrouching = false;
					m_isRunning = true;
				}
			}
			// 伏せる・起きる途中は動かず、向きも変えない（移動の入力も無かった扱いにする。足音も出ない）。
			const bool isPostureLocked = IsChangingPosture();
			if (isPostureLocked) {
				m_isMoving = false;
			}
			const float moveSpeed = m_isRunning
				? m_runSpeed
				: (m_isProne ? m_proneSpeed : (m_isCrouching ? m_crouchSpeed : m_moveSpeed));
			// 入力どおりに進めた時の速さ。壁などに阻まれて進めない間も、見た目が歩く・走る・這う動きを続けるのに使う。
			// カバー中は0（壁へ押している間・端で止まった時は、背中を付けた姿勢で止まる）。
			m_intendedSpeed = (m_isMoving && !m_isInCover) ? moveSpeed : 0.0f;

			// 水平移動と上下移動を一つの位置へまとめ、Transformへの書き込みを最後に一度だけ行う。
			Engine::Vector3 nextPosition = m_transform->GetPosition();
			// 向き直る先のYaw。構え中はカメラの向き、それ以外は移動する向き。
			bool hasTargetYaw = false;
			float targetYaw = 0.0f;
			// 構え中、このフレームにカメラが水平に回った角度（ラジアン）。体もこの分だけ一緒に回す。
			float aimCameraTurn = 0.0f;
			bool hasAimCameraYaw = false;
			// 構え中はカメラの向き、カバー中は壁に沿って進む向きを向く（肩を壁に付ける）。
			if (m_isInCover && !m_isAiming) {
				targetYaw = std::atan2(m_coverFacing.x, m_coverFacing.z);
				hasTargetYaw = true;
			}
			else if (m_isAiming) {
				Engine::Vector3 cameraForward = m_camera->GetForward();
				cameraForward.y = 0.0f;
				if (cameraForward.LengthSquared() > MovementEpsilon) {
					targetYaw = std::atan2(cameraForward.x, cameraForward.z);
					hasTargetYaw = true;
					hasAimCameraYaw = true;
					if (m_hasLastAimCameraYaw) {
						aimCameraTurn = DirectX::XMScalarModAngle(targetYaw - m_lastAimCameraYaw);
					}
				}
			}
			// 構えていない間・向きを変えられない間は、カメラの向きを覚え直す（構え始めたフレームは、一緒に回さない）。
			m_hasLastAimCameraYaw = hasAimCameraYaw && !isPostureLocked;
			m_lastAimCameraYaw = targetYaw;
			if (!isPostureLocked && (forwardInput != 0.0f || rightInput != 0.0f)) {
				// カメラの上下角を除外し、XZ平面に沿う前方向を作る。
				// 世界基準の差し替え入力なら+Zを前とし、それ以外はカメラの向きを前とする。
				Engine::Vector3 forward = (m_hasScriptedInput && m_scriptedWorldSpace)
					? Engine::Vector3::UnitZ
					: m_camera->GetForward();
				forward.y = 0.0f;
				if (forward.LengthSquared() > MovementEpsilon) {
					forward.Normalize();

					// 左手座標系では上方向×前方向が右方向になる。
					Engine::Vector3 right =
						Engine::Vector3::UnitY.Cross(forward);
					if (right.LengthSquared() > MovementEpsilon) {
						right.Normalize();
						Engine::Vector3 moveDirection =
							forward * forwardInput +
							right * rightInput;

						if (moveDirection.LengthSquared() > MovementEpsilon) {
							// 斜め入力でも単独キーと同じ速さになるよう、長さを1にそろえる。
							moveDirection.Normalize();
							m_moveInputDirection = moveDirection;
							if (!hasTargetYaw) {
								targetYaw = std::atan2(
									moveDirection.x,
									moveDirection.z);
								hasTargetYaw = true;
							}

							if (m_isInCover) {
								// 壁に沿った向きの成分だけを使い、一定の速さで動いて、その向きを向く。壁へ押す・離れる成分では動かない。
								const Engine::Vector3 tangent(m_coverNormal.z, 0.0f, -m_coverNormal.x);
								const float lateral = moveDirection.Dot(tangent);
								if (!m_isCoverMovementLocked && std::abs(lateral) >= CoverSideInputThreshold) {
									m_coverFacing = tangent * (lateral > 0.0f ? 1.0f : -1.0f);
									if (!m_isAiming) {
										targetYaw = std::atan2(m_coverFacing.x, m_coverFacing.z);
									}
									nextPosition += m_coverFacing *
										(m_isCrouching ? (std::min)(m_coverSideSpeed, m_crouchSpeed) : m_coverSideSpeed) * deltaTime;
								}
								else if (!m_isAiming) {
									targetYaw = std::atan2(m_coverFacing.x, m_coverFacing.z);
								}
							}
							else if (m_isProne && forwardInput < 0.0f) {
								// Sを押している間は、カメラの向きに関係なく、体の向きを保ったまま足から下がる（企画書「匍匐（初版の値）」）。
								// A/Dも押していれば、車が下がりながら曲がるように回る（Dなら足が体の右へ、頭は左へ振れる）。
								// 入力の向きへは向き直らない。
								hasTargetYaw = false;
								m_isCrawlingBackward = true;
								m_intendedSpeed = m_proneBackSpeed;
								Engine::Vector3 bodyForward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
								bodyForward.y = 0.0f;
								if (bodyForward.LengthSquared() > MovementEpsilon) {
									float bodyYaw = std::atan2(bodyForward.x, bodyForward.z);
									if (rightInput != 0.0f) {
										const float turnedYaw = DirectX::XMScalarModAngle(
											bodyYaw - std::clamp(rightInput, -1.0f, 1.0f) * m_proneTurnSpeed * deltaTime);
										if (CanTurnProne(nextPosition, bodyYaw, turnedYaw)) {
											bodyYaw = turnedYaw;
											m_transform->SetRotation(Engine::Quaternion::CreateFromYawPitchRoll(bodyYaw, 0.0f, 0.0f));
										}
									}
									// 足（体の後ろの端）が壁の手前で止まるよう、後ろの空きから体の長さと隙間を引いた分までしか下がらない。
									const Engine::Vector3 backward(-std::sin(bodyYaw), 0.0f, -std::cos(bodyYaw));
									const ProneSpace space = MeasureProneSpace(nextPosition, bodyYaw);
									const float room = (std::max)(0.0f, space.Back - ProneClearance - m_proneBodyBack);
									nextPosition += backward * (std::min)(m_proneBackSpeed * deltaTime, room);
								}
							}
							else if (m_isProne) {
								// 伏せている間は、体の向き（頭の向き）へだけ這い進む。横や後ろへの入力では、まず体をその向きへ回し、
								// 向きが合ってくるほど速く進む（伏せた体が横へ滑らないように）。
								Engine::Vector3 bodyForward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
								bodyForward.y = 0.0f;
								if (bodyForward.LengthSquared() > MovementEpsilon) {
									bodyForward.Normalize();
									const float alignment = (std::max)(0.0f, bodyForward.Dot(moveDirection));
									// 頭（体の前の端）が壁の手前で止まるよう、前の空きから体の長さと隙間を引いた分までしか進まない。
									// 当たり判定は縦のカプセルなので、これが無いと、カプセルが壁に着くまで這い進み、頭と手が壁にめり込む。
									const ProneSpace space = MeasureProneSpace(nextPosition, std::atan2(bodyForward.x, bodyForward.z));
									const float room = (std::max)(0.0f, space.Front - ProneClearance - m_proneBodyFront);
									nextPosition += bodyForward * (std::min)(moveSpeed * alignment * deltaTime, room);
								}
							}
							else {
								nextPosition +=
									moveDirection * moveSpeed * deltaTime;
							}
						}
					}
				}
			}

			// 現在の正面から目標方向まで、1フレームの上限内で旋回する。
			// カバー中（構えていない時）は、壁に沿った向きへ滑らかに回す。それ以外では、滑らかに回している速さを捨てる。
			const bool isCoverTurn = m_isInCover && !m_isAiming;
			if (!isCoverTurn || !hasTargetYaw) {
				m_coverTurnVelocity = 0.0f;
			}
			if (hasTargetYaw && !isPostureLocked) {
				Engine::Vector3 currentForward =
					Engine::Vector3::Transform(
						Engine::Vector3::UnitZ,
						m_transform->GetRotation());
				currentForward.y = 0.0f;

				float currentYaw = targetYaw;
				if (currentForward.LengthSquared() > MovementEpsilon) {
					currentForward.Normalize();
					currentYaw = std::atan2(
						currentForward.x,
						currentForward.z);
				}
				// 構え中は、まずカメラが回った分だけ体も一緒に回し、残りのずれ（構え始めの向き直り）だけを、下の速さの上限で詰める。
				// 一緒に回さないと、視点を速さの上限（毎秒540°）より速く回した時に体が遅れ、遅れが半周を越えると逆回りに回り、
				// 動く向きと体の向きがずれて、構えて歩くモーションが前・横へ切り替わり、かくついて見えた。
				currentYaw = DirectX::XMScalarModAngle(currentYaw + aimCameraTurn);

				float yawDelta = DirectX::XMScalarModAngle(
					targetYaw - currentYaw);
				// カバー中に大きく向きを変える時は、壁の側ではなく反対側（壁の外向き）を通って回る。
				// 外向きへ回る向きと逆回りになっていれば、反対回りに直す。
				if (m_isInCover && !m_isAiming && std::abs(yawDelta) > CoverOutsideTurnAngle) {
					const float towardOutside = DirectX::XMScalarModAngle(
						std::atan2(m_coverNormal.x, m_coverNormal.z) - currentYaw);
					if (yawDelta * towardOutside < 0.0f) {
						yawDelta += yawDelta < 0.0f ? 2.0f * Engine::PI : -2.0f * Engine::PI;
					}
				}
				const float maxTurnStep = (m_isProne ? m_proneTurnSpeed : m_turnSpeed) * deltaTime;
				float turnStep = yawDelta;
				if (isCoverTurn && m_coverTurnSmoothSeconds > 0.0f) {
					// カバー中は、残りの角度を、ばねで引くように0へ近づける（回り始めと回り終わりが緩やかになる）。
					// 一定の速さで回すと、回り始めと止まる瞬間が急で、向きを変えるたびに体がかくっと動いて見える。
					const float remaining = Engine::Easing::SmoothDamp(
						yawDelta, 0.0f, m_coverTurnVelocity, m_coverTurnSmoothSeconds, deltaTime);
					turnStep = yawDelta - remaining;
				}
				else {
					m_coverTurnVelocity = 0.0f;
				}
				if (std::abs(turnStep) > maxTurnStep) {
					// 速さの上限に掛かった間は、ばねの速さも上限の速さに合わせる（上限を外れた後に、急に速くならないように）。
					turnStep = turnStep < 0.0f ? -maxTurnStep : maxTurnStep;
					if (isCoverTurn) {
						m_coverTurnVelocity = -turnStep / deltaTime;
					}
				}
				const float newYaw = DirectX::XMScalarModAngle(
					currentYaw + turnStep);
				// 伏せている間は、回った後の向きで、体を前後へ動かしても壁の間に収まらないなら（今よりはみ出しが増えるなら）回らない。
				// 前後どちらかへ動かせば収まる向きへは回れる（動かすのは、この下の「体を壁の間へ収める」）。
				// 以前は、その場で収まる向きへしか回さなかったので、壁に沿って伏せている時に反対を向こうとすると、
				// どちら回りでも頭か足が壁に当たる手前で止まり、進む向きにもならないので、動けなくなっていた。
				if (!m_isProne || CanTurnProne(nextPosition, currentYaw, newYaw)) {
					m_transform->SetRotation(
						Engine::Quaternion::CreateFromYawPitchRoll(
							newYaw,
							0.0f,
							0.0f));
				}
			}

			// 伏せている間（伏せる・起きる途中も）は、前後の空きに見た目の体が収まるずらし量を決める（見た目はCharacterFigureがずらす）。
			if (m_isProne || IsChangingPosture()) {
				Engine::Vector3 bodyForward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
				bodyForward.y = 0.0f;
				// 体を壁の間へ収める：見た目の体をずらせる量（上限あり）で足りない分は、当たり判定ごと体の向きに沿って動かす
				// （壁際で向きを変えると、頭や足が壁をなぞりながら体が壁から離れる。壁の方を向いて伏せた時も、頭が壁に入らない所まで下がる）。
				// 動かすのは伏せている間だけ（起きる途中は動かさない）。前後の空きが体より短い所では動かさず、はみ出しを前後で分ける。
				float push = 0.0f;
				m_proneBodyShift = FitProneBody(
					MeasureProneSpace(nextPosition, std::atan2(bodyForward.x, bodyForward.z)), m_proneBodyOverlap, m_isProne ? &push : nullptr);
				if (push != 0.0f && bodyForward.LengthSquared() > MovementEpsilon) {
					bodyForward.Normalize();
					const float step = std::clamp(push, -ProneSettleSpeed * deltaTime, ProneSettleSpeed * deltaTime);
					nextPosition += bodyForward * step;
					// 動かし切れなかった分は、まだはみ出している。
					m_proneBodyOverlap = std::abs(push - step);
				}
			}
			else {
				m_proneBodyShift = 0.0f;
				m_proneBodyOverlap = 0.0f;
			}

			// 上下だけdeltaTimeを制限し、低FPS時の大きな落下移動を防ぐ。
			const float verticalDeltaTime =
				(std::min)(deltaTime, m_maxVerticalDeltaTime);
			if (m_isGrounded && m_verticalVelocity <= 0.0f) {
				m_verticalVelocity = 0.0f;
			}
			else {
				// 空中では重力だけで落下させ、落下速度の上限で止める。
				m_verticalVelocity -=
					m_gravityAcceleration * verticalDeltaTime;
				m_verticalVelocity = (std::max)(
					m_verticalVelocity,
					-m_maxFallSpeed);
			}

			nextPosition.y += m_verticalVelocity * verticalDeltaTime;
			m_transform->SetPosition(nextPosition);
		}

		//----------------------------------------------------------------------------
		//! 立ちからしゃがむ・しゃがみから立つのにかける秒数を設定する。
		//----------------------------------------------------------------------------
		void PlayerController::SetCrouchChangeSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds >= 0.0f) {
				m_crouchChangeSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 参照を手放し、姿勢・カバー・入力の状態を初めの状態へ戻す。
		//! @detail 操作を受け付ける状態へ戻し、キーボードの代わりの入力もやめる。
		//----------------------------------------------------------------------------
		void PlayerController::Uninit()
		{

			m_transform = nullptr;
			m_camera = nullptr;
			m_playerCollider = nullptr;
			m_verticalVelocity = 0.0f;
			m_isGrounded = false;
			m_isCeilingBlocked = false;
			m_isControlEnabled = true;
			m_isCrouching = false;
			m_isProne = false;
			m_proneBodyShift = 0.0f;
			m_proneBodyOverlap = 0.0f;
			m_postureTransition = PostureTransition::None;
			m_postureTransitionElapsed = 0.0f;
			m_wasCrouchButtonHeld = false;
			m_isCrouchHoldPending = false;
			m_scriptedCrouchHeld = false;
			m_isRunning = false;
			m_isMoving = false;
			m_isCrawlingBackward = false;
			m_intendedSpeed = 0.0f;
			m_isAiming = false;
			m_isInCover = false;
			m_coverNormal = Engine::Vector3::Zero;
			m_coverFacing = Engine::Vector3::Zero;
			m_isCoverMovementLocked = false;
			m_coverTurnVelocity = 0.0f;
			m_moveInputDirection = Engine::Vector3::Zero;
			m_hasScriptedInput = false;
		}

		//----------------------------------------------------------------------------
		//! Ctrlの押し方（短押し・長押し）と、伏せる・起きる途中の時間から、姿勢を1フレームぶん進める。
		//! @detail 立っている時は押した瞬間にしゃがみ始め、長押しならそのまま伏せる。しゃがんでいる時は離すまで待ち、短押しなら立ち、長押しなら伏せる。
		//! 伏せた所では、押した瞬間にしゃがみへ起きる。構え中・カバー中は伏せられず、押した瞬間にしゃがみを切り替える。
		//! 伏せる・起きる途中は、Ctrlを読まない（企画書「匍匐（初版の値）」）。
		//----------------------------------------------------------------------------
		void PlayerController::UpdatePosture(bool isCrouchButtonHeld, float deltaTime) noexcept
		{
			const bool isPressed = isCrouchButtonHeld && !m_wasCrouchButtonHeld;
			const bool isReleased = !isCrouchButtonHeld && m_wasCrouchButtonHeld;
			m_wasCrouchButtonHeld = isCrouchButtonHeld;

			// 伏せる・起きる途中は、Ctrlを読まない。終わったら移り変わりを解く。
			if (m_postureTransition != PostureTransition::None) {
				m_isCrouchHoldPending = false;
				m_postureTransitionElapsed += deltaTime;
				if (m_postureTransitionElapsed >= GetPostureTransitionSeconds(m_postureTransition)) {
					m_postureTransition = PostureTransition::None;
					m_postureTransitionElapsed = 0.0f;
				}
				return;
			}

			if (isPressed) {
				// 伏せた所では、押した瞬間にしゃがみへ起きる。
				if (m_isProne) {
					m_isProne = false;
					m_isCrouching = true;
					BeginPostureTransition(PostureTransition::ProneToCrouch);
					return;
				}
				// 構え中・カバー中は伏せられない。今までどおり、押した瞬間にしゃがみを切り替える。
				if (m_isAiming || m_isInCover) {
					m_isCrouching = !m_isCrouching;
					return;
				}
				// 立っている時は、押した瞬間にしゃがみ始める（長押しなら、そのまま伏せる）。
				// しゃがんでいる時は、離すまで待つ（短押しなら立ち、長押しなら伏せる）。
				m_isCrouchHoldPending = true;
				m_crouchHoldElapsed = 0.0f;
				m_crouchPressFromCrouch = m_isCrouching;
				m_isCrouching = true;
				return;
			}

			if (!m_isCrouchHoldPending) {
				return;
			}
			if (isReleased || !isCrouchButtonHeld) {
				m_isCrouchHoldPending = false;
				if (m_crouchPressFromCrouch) {
					m_isCrouching = false;
				}
				return;
			}
			m_crouchHoldElapsed += deltaTime;
			if (m_crouchHoldElapsed >= m_proneHoldSeconds && !m_isAiming && !m_isInCover) {
				m_isCrouchHoldPending = false;
				m_isCrouching = false;
				m_isProne = true;
				BeginPostureTransition(PostureTransition::ToProne);
			}
		}

		//----------------------------------------------------------------------------
		//! 姿勢の移り変わりを始める。
		//! @detail 経過秒数を0から数え直す。
		//----------------------------------------------------------------------------
		void PlayerController::BeginPostureTransition(PostureTransition transition) noexcept
		{
			m_postureTransition = transition;
			m_postureTransitionElapsed = 0.0f;
			// 秒数が0なら、移り変わりなしで終える。
			if (GetPostureTransitionSeconds(transition) <= 0.0f) {
				m_postureTransition = PostureTransition::None;
			}
		}

		//----------------------------------------------------------------------------
		//! 姿勢の移り変わりにかける秒数を返す。
		//! @detail 伏せる・しゃがみへ起きる・立ち上がるの、それぞれの調整値を返す。
		//----------------------------------------------------------------------------
		float PlayerController::GetPostureTransitionSeconds(PostureTransition transition) const noexcept
		{
			switch (transition) {
			case PostureTransition::ToProne:
				return m_proneDownSeconds;
			case PostureTransition::ProneToCrouch:
				return m_proneToCrouchSeconds;
			case PostureTransition::ProneToStand:
				return m_proneToStandSeconds;
			default:
				return 0.0f;
			}
		}

		//----------------------------------------------------------------------------
		//! 今の姿勢の移り変わりの進み具合を返す。
		//! @detail 始めてからの秒数を、かける秒数で割って0〜1に収める。
		//----------------------------------------------------------------------------
		float PlayerController::GetPostureTransitionProgress() const noexcept
		{
			const float seconds = GetPostureTransitionSeconds(m_postureTransition);
			return seconds > 0.0f ? std::clamp(m_postureTransitionElapsed / seconds, 0.0f, 1.0f) : 0.0f;
		}

		//----------------------------------------------------------------------------
		//! しゃがみを直接切り替える。しゃがむと伏せた状態は解く。
		//! @detail 隠れ場所など、操作以外から姿勢を決める時や自己検証に使う。
		//! 伏せる・起きる途中と、Ctrlの短押し・長押しの判定の途中も解く。
		//----------------------------------------------------------------------------
		void PlayerController::SetCrouching(bool crouching) noexcept
		{
			m_isCrouching = crouching;
			m_isProne = false;
			m_postureTransition = PostureTransition::None;
			m_postureTransitionElapsed = 0.0f;
			m_isCrouchHoldPending = false;
		}

		//----------------------------------------------------------------------------
		//! 伏せた状態を、移り変わりなしで直接決める。伏せるとしゃがみは解く。
		//! @detail 隠れ場所に入る時や自己検証に使う。伏せる・起きる途中と、Ctrlの短押し・長押しの判定の途中も解く。
		//----------------------------------------------------------------------------
		void PlayerController::SetProne(bool prone) noexcept
		{
			m_isProne = prone;
			if (prone) {
				m_isCrouching = false;
			}
			m_postureTransition = PostureTransition::None;
			m_postureTransitionElapsed = 0.0f;
			m_isCrouchHoldPending = false;
		}

		//----------------------------------------------------------------------------
		//! 伏せた体の、腰から前（手・頭）と後ろ（つま先）までの長さを設定する。
		//! @detail 見た目の体から測って、組み立てる時に渡す。負か有限でない値は受け付けない。
		//! 当たり判定は縦のカプセルのままなので、伏せている間は、体の前後へ床すれすれのレイを飛ばして壁までの空きを測り、
		//! 頭が壁の手前で止まるよう這う距離を抑え、回った後の向きで体が収まらないなら回らない（見た目を壁へめり込ませない）。
		//----------------------------------------------------------------------------
		void PlayerController::SetProneBodyExtents(float front, float back) noexcept
		{
			if (std::isfinite(front) && front >= 0.0f && std::isfinite(back) && back >= 0.0f) {
				m_proneBodyFront = front;
				m_proneBodyBack = back;
			}
		}

		//----------------------------------------------------------------------------
		//! 伏せた体の前後の、壁までの空きを測る。
		//! @detail 壁が見つからない向きは、レイの長さを空きとする。
		//----------------------------------------------------------------------------
		PlayerController::ProneSpace PlayerController::MeasureProneSpace(const Engine::Vector3& position, float yaw) const
		{
			// 体の向きの前と後ろへ、床すれすれのレイを1本ずつ飛ばす。体の長さとずらせる量より先の壁は見なくてよい。
			const Engine::Vector3 forward(std::sin(yaw), 0.0f, std::cos(yaw));
			const Engine::Vector3 origin = position + Engine::Vector3(0.0f, ProneRayHeight, 0.0f);
			const float length = (std::max)(m_proneBodyFront, m_proneBodyBack) + ProneClearance + ProneMaxBodyShift + ProneRayMargin;
			const auto measure = [&](const Engine::Vector3& direction) {
				Engine::Collision::RaycastHit hit;
				return Engine::Manager::ColliderManager::Instance().Raycast(origin, direction, length, ProneBodyMask, hit)
					? hit.Distance
					: length;
			};
			return { measure(forward), measure(-forward) };
		}

		//----------------------------------------------------------------------------
		//! 前後の空きに、見た目の体が収まるずらし量を求める。
		//! @detail ずらす量は、0に一番近い収まる量を選び、上限（ProneMaxBodyShift）で抑える。
		//----------------------------------------------------------------------------
		float PlayerController::FitProneBody(const ProneSpace& space, float& outOverlap, float* outPush) const noexcept
		{
			// 体を前へshiftだけずらすと、体は「shift − 後ろの長さ」から「shift ＋ 前の長さ」まで（体の向きの軸の上で）を占める。
			// 前後とも隙間を残して収まるshiftの範囲を求め、0に一番近い所を選ぶ。
			// 範囲が無い（空きが体より短い）なら、真ん中にしてはみ出しを前後で分ける。
			const float lowest = m_proneBodyBack + ProneClearance - space.Back;
			const float highest = space.Front - ProneClearance - m_proneBodyFront;
			const bool fits = lowest <= highest;
			const float wanted = fits ? std::clamp(0.0f, lowest, highest) : (lowest + highest) * 0.5f;
			const float shift = std::clamp(wanted, -ProneMaxBodyShift, ProneMaxBodyShift);
			if (outPush) {
				*outPush = 0.0f;
			}
			if (fits && outPush) {
				// 見た目の体をずらせる上限を超える分は、当たり判定を動かせば収まる（動かした後は、はみ出さない）。
				*outPush = wanted - shift;
				outOverlap = 0.0f;
				return shift;
			}
			outOverlap = (std::max)(0.0f, shift - highest) + (std::max)(0.0f, lowest - shift);
			return shift;
		}

		//----------------------------------------------------------------------------
		//! 伏せた体をcurrentYawからnewYawへ回してよいかを調べる。
		//! @detail 回った後の向きは、当たり判定を前後へ動かせば収まる時のはみ出しを0として比べる（今の向きは、見た目のずらしだけで比べる）。
		//! 前後どちらかへ動かせば収まる向きへは回れる。
		//----------------------------------------------------------------------------
		bool PlayerController::CanTurnProne(const Engine::Vector3& position, float currentYaw, float newYaw) const
		{
			float currentOverlap = 0.0f;
			float newOverlap = 0.0f;
			float push = 0.0f;
			FitProneBody(MeasureProneSpace(position, currentYaw), currentOverlap);
			FitProneBody(MeasureProneSpace(position, newYaw), newOverlap, &push);
			return newOverlap <= currentOverlap + ProneOverlapEpsilon;
		}

		//----------------------------------------------------------------------------
		//! 匍匐で這い進む速さを設定する。
		//----------------------------------------------------------------------------
		void PlayerController::SetProneSpeed(float proneSpeed) noexcept
		{
			if (std::isfinite(proneSpeed) && proneSpeed >= 0.0f) {
				m_proneSpeed = proneSpeed;
			}
		}

		//----------------------------------------------------------------------------
		//! 伏せたまま、Sで足から下がる速さを設定する。
		//----------------------------------------------------------------------------
		void PlayerController::SetProneBackSpeed(float speed) noexcept
		{
			if (std::isfinite(speed) && speed >= 0.0f) {
				m_proneBackSpeed = speed;
			}
		}

		//----------------------------------------------------------------------------
		//! カバー中に向く側を、壁に沿った2方向のうちhintに近い方へ変える。
		//! @detail 構えを離した時に、銃を向けていた側を向く時に使う。
		//----------------------------------------------------------------------------
		void PlayerController::SetCoverFacing(const Engine::Vector3& hint) noexcept
		{
			if (!m_isInCover) {
				return;
			}
			const Engine::Vector3 tangent(m_coverNormal.z, 0.0f, -m_coverNormal.x);
			const float lateral = tangent.Dot(hint);
			if (std::isfinite(lateral) && std::abs(lateral) > MovementEpsilon) {
				m_coverFacing = lateral > 0.0f ? tangent : -tangent;
			}
		}

		//----------------------------------------------------------------------------
		//! カバー（壁に肩を付けている状態）に入る。
		//! @detail カバー中は走れず、移動入力のうち壁に沿った成分だけでsideSpeedの速さで動き、動いた向きを向く（構え中はカメラの向き）。
		//! 入る・出るの判定、壁の端で止める処理、端や低い物陰からの構えはPlayerCoverが行う。
		//! 壁の向きが水平の成分を持たない時・sideSpeedが負か有限でない時は何もしない。
		//----------------------------------------------------------------------------
		void PlayerController::EnterCover(
			const Engine::Vector3& wallNormal, const Engine::Vector3& facing, float sideSpeed) noexcept
		{
			Engine::Vector3 normal(wallNormal.x, 0.0f, wallNormal.z);
			if (normal.LengthSquared() <= MovementEpsilon || !std::isfinite(sideSpeed) || sideSpeed < 0.0f) {
				return;
			}
			normal.Normalize();
			// 向きは壁に沿った2方向のうち、facingに近い方にそろえる。
			const Engine::Vector3 tangent(normal.z, 0.0f, -normal.x);
			m_coverNormal = normal;
			m_coverFacing = tangent.Dot(facing) >= 0.0f ? tangent : -tangent;
			m_coverSideSpeed = sideSpeed;
			m_isCoverMovementLocked = false;
			m_isInCover = true;
		}

		//----------------------------------------------------------------------------
		//! 操作を受け付けるかを設定する。
		//! @detail 止める時は、上下速度と走り・移動中の扱いを解く。しゃがみはそのまま残す。
		//----------------------------------------------------------------------------
		void PlayerController::SetControlEnabled(bool enabled) noexcept
		{
			m_isControlEnabled = enabled;
			if (!m_isControlEnabled) {
				// 空中で停止しても慣性や重力が次フレームへ持ち越されないようにする。
				// しゃがみはそのまま残し、走り・移動中の扱いだけを解く。
				m_verticalVelocity = 0.0f;
				m_isRunning = false;
				m_isMoving = false;
				m_intendedSpeed = 0.0f;
			}
		}

		//----------------------------------------------------------------------------
		//! 衝突解決後のColliderの接触から、接地・天井の状態を確定し、面へ押し込み続ける上下速度を止める。
		//! @detail Colliderが無い・Triggerの時は、接地も天井も無い扱いにする。
		//----------------------------------------------------------------------------
		void PlayerController::LateUpdate(float /*deltaTime*/)
		{
			// 接触が消えたフレームに古い状態を残さないよう、毎回作り直す。
			m_isGrounded = false;
			m_isCeilingBlocked = false;

			if (!m_playerCollider || m_playerCollider->IsTrigger()) {
				return;
			}

			// 法線はPlayerから相手へ向くため、床は下向き、天井は上向きになる。
			for (const Engine::Component::ContactManifold& contact :
				m_playerCollider->GetContacts()) {
				if (!contact.Other || contact.Other->IsTrigger() ||
					!std::isfinite(contact.Normal.y)) {
					continue;
				}

				if (contact.Normal.y <= -m_surfaceNormalThreshold) {
					m_isGrounded = true;
				}
				else if (contact.Normal.y >= m_surfaceNormalThreshold) {
					m_isCeilingBlocked = true;
				}
			}

			// 衝突解決後に支持面を確定し、面へ押し込み続ける速度だけを止める。
			if (m_isGrounded && m_verticalVelocity < 0.0f) {
				m_verticalVelocity = 0.0f;
			}
			if (m_isCeilingBlocked && m_verticalVelocity > 0.0f) {
				m_verticalVelocity = 0.0f;
			}
		}

		//----------------------------------------------------------------------------
		//! 接触情報を読むPlayerのColliderを差し替える。
		//----------------------------------------------------------------------------
		void PlayerController::SetPlayerCollider(
			Engine::Component::Collider* collider) noexcept
		{
			m_playerCollider = collider;
			if (!m_playerCollider) {
				m_isGrounded = false;
				m_isCeilingBlocked = false;
			}
		}

		//----------------------------------------------------------------------------
		//! 床または天井として扱う、接触法線のY成分のしきい値を設定する。
		//----------------------------------------------------------------------------
		void PlayerController::SetSurfaceNormalThreshold(
			float value) noexcept
		{
			if (std::isfinite(value) && value > 0.0f && value <= 1.0f) {
				m_surfaceNormalThreshold = value;
			}
		}

		//----------------------------------------------------------------------------
		//! 落下の加速度を設定する。
		//----------------------------------------------------------------------------
		void PlayerController::SetGravityAcceleration(float value) noexcept
		{
			if (std::isfinite(value) && value >= 0.0f) {
				m_gravityAcceleration = value;
			}
		}

		//----------------------------------------------------------------------------
		//! 落ちる速さの上限を設定する。
		//! @detail 今の上下速度も、新しい上限へ収める。
		//----------------------------------------------------------------------------
		void PlayerController::SetMaxFallSpeed(float value) noexcept
		{
			if (std::isfinite(value) && value >= 0.0f) {
				m_maxFallSpeed = value;
				m_verticalVelocity = (std::max)(
					m_verticalVelocity,
					-m_maxFallSpeed);
			}
		}

		//----------------------------------------------------------------------------
		//! 上下運動だけに適用する、1フレームの最大経過秒数を設定する。
		//----------------------------------------------------------------------------
		void PlayerController::SetMaxVerticalDeltaTime(float value) noexcept
		{
			if (std::isfinite(value) && value > 0.0f) {
				m_maxVerticalDeltaTime = value;
			}
		}

		//----------------------------------------------------------------------------
		//! 立って歩く速さを設定する。
		//----------------------------------------------------------------------------
		void PlayerController::SetMoveSpeed(float moveSpeed) noexcept
		{
			if (std::isfinite(moveSpeed) && moveSpeed >= 0.0f) {
				m_moveSpeed = moveSpeed;
			}
		}

		//----------------------------------------------------------------------------
		//! キーボードの代わりに使う移動入力を設定する。
		//! @detail 自己検証や演出から動かす時に使う。設定中はWASDとShiftを読まない。Ctrlのしゃがみ切り替えは読む。
		//! 前後・左右は-1～1へ収める。どちらかが有限でなければ何もしない。ClearScriptedInputでやめる。
		//----------------------------------------------------------------------------
		void PlayerController::SetScriptedInput(float forward, float right, bool run, bool worldSpace) noexcept
		{
			if (!std::isfinite(forward) || !std::isfinite(right)) {
				return;
			}
			m_scriptedForward = std::clamp(forward, -1.0f, 1.0f);
			m_scriptedRight = std::clamp(right, -1.0f, 1.0f);
			m_scriptedRun = run;
			m_scriptedWorldSpace = worldSpace;
			m_hasScriptedInput = true;
		}

		//----------------------------------------------------------------------------
		//! 走る速さを設定する。
		//----------------------------------------------------------------------------
		void PlayerController::SetRunSpeed(float runSpeed) noexcept
		{
			if (std::isfinite(runSpeed) && runSpeed >= 0.0f) {
				m_runSpeed = runSpeed;
			}
		}

		//----------------------------------------------------------------------------
		//! しゃがみ歩きの速さを設定する。
		//----------------------------------------------------------------------------
		void PlayerController::SetCrouchSpeed(float crouchSpeed) noexcept
		{
			if (std::isfinite(crouchSpeed) && crouchSpeed >= 0.0f) {
				m_crouchSpeed = crouchSpeed;
			}
		}

		//----------------------------------------------------------------------------
		//! カメラが見ている向きの上下の角度を返す。
		//! @detail 構えた上半身を、狙う上下に合わせて曲げるのに使う（CharacterFigure）。
		//----------------------------------------------------------------------------
		float PlayerController::GetViewPitch() const noexcept
		{
			if (!m_camera) {
				return 0.0f;
			}
			Engine::Vector3 forward = m_camera->GetForward();
			if (!(forward.LengthSquared() > MovementEpsilon)) {
				return 0.0f;
			}
			forward.Normalize();
			return std::asin(std::clamp(forward.y, -1.0f, 1.0f));
		}

		//----------------------------------------------------------------------------
		//! 1秒あたりの最大旋回角をラジアンで設定する。
		//----------------------------------------------------------------------------
		void PlayerController::SetTurnSpeed(
			float radiansPerSecond) noexcept
		{
			if (std::isfinite(radiansPerSecond) &&
				radiansPerSecond >= 0.0f) {
				m_turnSpeed = radiansPerSecond;
			}
		}

		//----------------------------------------------------------------------------
		//! カバー中（構えていない時）に向きを変える時の滑らかさを設定する。
		//! @detail 回り始めと回り終わりを緩やかにする（速さの上限はSetTurnSpeedのまま）。
		//! 変えるのは体の向きだけで、壁に沿って動く速さ・動き出す時は変えない。
		//----------------------------------------------------------------------------
		void PlayerController::SetCoverTurnSmoothSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds >= 0.0f) {
				m_coverTurnSmoothSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのTransformを探して覚える。
		//----------------------------------------------------------------------------
		void PlayerController::ResolveTransform() noexcept
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner
				? owner->GetComponent<Engine::Component::Transform>()
				: nullptr;
		}

		//----------------------------------------------------------------------------
		//! 速さ・旋回・落下の値を、Playerの調整値としてvisitorへ渡す。
		//! @detail 値はPropertyScope::Kind（種類ごとの値）で渡す。Setterがある値は、Setterを通して正しくない値をはじく。
		//----------------------------------------------------------------------------
		void PlayerController::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			using Engine::Reflection::ReflectFloat;
			ReflectFloat(visitor, "moveSpeed", "歩く速さ", m_moveSpeed, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetMoveSpeed(value); });
			ReflectFloat(visitor, "runSpeed", "走る速さ", m_runSpeed, { 0.0f, 300.0f, "%.1f" }, [this](float value) { SetRunSpeed(value); });
			ReflectFloat(visitor, "crouchSpeed", "しゃがみ歩きの速さ", m_crouchSpeed, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetCrouchSpeed(value); });
			// しゃがむ・立つ時に、見た目のモーションを混ぜる秒数（操作の切り替えは押した瞬間。カメラの高さはPlayerCameraの秒数）。
			ReflectFloat(visitor, "crouchChangeSeconds", "しゃがむ・立つ秒数", m_crouchChangeSeconds, { 0.0f, 1.0f, "%.2f" }, [this](float value) { SetCrouchChangeSeconds(value); });
			ReflectFloat(visitor, "proneSpeed", "匍匐の速さ", m_proneSpeed, { 0.0f, 200.0f, "%.1f" }, [this](float value) { SetProneSpeed(value); });
			ReflectFloat(visitor, "proneBackSpeed", "匍匐で足から下がる速さ", m_proneBackSpeed, { 0.0f, 200.0f, "%.1f" },
				[this](float value) { SetProneBackSpeed(value); });
			Engine::Reflection::ReflectAngle(visitor, "proneTurnSpeed", "匍匐で向きを変える速さ（度/秒）", m_proneTurnSpeed, 0.0f, 1440.0f,
				[this](float value) { if (std::isfinite(value) && value >= 0.0f) { m_proneTurnSpeed = value; } });
			// Ctrlの長押しとみなす秒数と、伏せる・起きるのにかける秒数（その間は動けない）。
			visitor.Float("proneHoldSeconds", "伏せる長押しの秒数", m_proneHoldSeconds, { 0.05f, 1.5f, "%.2f" });
			visitor.Float("proneDownSeconds", "伏せるのにかける秒数", m_proneDownSeconds, { 0.0f, 3.0f, "%.2f" });
			visitor.Float("proneToCrouchSeconds", "匍匐からしゃがむ秒数", m_proneToCrouchSeconds, { 0.0f, 3.0f, "%.2f" });
			visitor.Float("proneToStandSeconds", "匍匐から立つ秒数", m_proneToStandSeconds, { 0.0f, 3.0f, "%.2f" });
			Engine::Reflection::ReflectAngle(visitor, "turnSpeed", "向きを変える速さ（度/秒）", m_turnSpeed, 0.0f, 1440.0f, [this](float value) { SetTurnSpeed(value); });
			// カバー中に向きを変える時、回り始めと回り終わりを緩やかにする秒数。0で、ふだんと同じ一定の速さ。
			ReflectFloat(visitor, "coverTurnSmoothSeconds", "カバーで向きを変える滑らかさ（秒）", m_coverTurnSmoothSeconds, { 0.0f, 0.5f, "%.2f" }, [this](float value) { SetCoverTurnSmoothSeconds(value); });
			ReflectFloat(visitor, "gravityAcceleration", "重力の加速度", m_gravityAcceleration, { 0.0f, 300.0f, "%.1f" }, [this](float value) { SetGravityAcceleration(value); });
			ReflectFloat(visitor, "maxFallSpeed", "落ちる速さの上限", m_maxFallSpeed, { 0.0f, 300.0f, "%.1f" }, [this](float value) { SetMaxFallSpeed(value); });
			ReflectFloat(visitor, "surfaceNormalThreshold", "床・天井とみなす法線のY", m_surfaceNormalThreshold, { 0.1f, 1.0f, "%.2f" }, [this](float value) { SetSurfaceNormalThreshold(value); });
			ReflectFloat(visitor, "maxVerticalDeltaTime", "上下運動の1フレームの上限秒", m_maxVerticalDeltaTime, { 0.005f, 0.1f, "%.3f" }, [this](float value) { SetMaxVerticalDeltaTime(value); });
		}
	} // namespace Component
} // namespace Game
