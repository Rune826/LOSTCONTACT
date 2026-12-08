#pragma once

#include <cstdint>

#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/CameraController/CameraController.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class CharacterFigure;
		class PlayerController;

		// Playerの位置へ追従し、Playerの旋回から独立して世界空間を周回するカメラ。
		// Updateで入力を先に反映し、LateUpdateで衝突解決後のPlayer位置へ追従し直す。
		// 壁との間にレイを飛ばし、遮蔽があれば手前へ寄って壁の向こう側を映さない。
		// いつも肩越しに少し横へ寄せる（注視点を画面の横へずらし、主人公を画面の反対の側へ寄せる。距離は変えない）。
		// 寄せる側は右から始まり、Fキーで左右を替えられる。カバー中は、PlayerCoverの指示で向いている側へ寄る
		// （右のままだと、壁の左の端では視点が壁の側に残って壁しか見えない）。
		// 麻酔銃を構えている間は、同じ側の肩の後ろへさらに寄る（ずらす量を増やし、距離を縮め、見る高さを上げ、画角を狭めてズームする）。
		// 見る高さは姿勢でも変わる（企画書「走る・しゃがむ（初版の値）」）。立ち→しゃがみ→匍匐の順に低くなり、しゃがんで構えると低い所から狙う。
		// 動きは全部滑らかにつなぐ:
		//  - 視点の回転: マウスで決まる「目標の角度」へ、実際の角度を滑らかに近づける（マウスの報告がフレームごとに不ぞろいでも、回る速さがばらつかない）。
		//  - 追従: プレイヤーの位置を滑らかに追う（動き出し・止まり・壁の押し戻しが、そのまま画面の揺れにならない）。置き直しは一瞬で合わせる。
		//  - 切り替え: 構えの寄り・左右の切り替えは、決めた秒数で着くまま、始めと終わりを緩やかにする（イーズイン・アウト）。
		//  - 壁: 壁を避けて寄る時は素早く滑らかに、離れる時はゆっくり滑らかに。寄っている途中でも、壁の手前は越えない（壁の向こうは映さない）。
		class PlayerCamera final : public Engine::Component::CameraController {
		public:
			// targetは追従先の非所有Transform。シーン終了前にnullptrへ切り離す。
			explicit PlayerCamera(
				Engine::Component::Transform* target) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Draw() override;
			void Uninit() override;

			// 追従するターゲットを設定する。
			void SetTarget(Engine::Component::Transform* target) noexcept;
			Engine::Component::Transform* GetTarget() const noexcept {
				return m_target;
			}

			// Playerのローカル座標で、初期のカメラ位置を設定する。
			// 設定後の水平旋回角は世界空間で維持する。
			void SetFollowOffset(const Engine::Vector3& offset) noexcept;
			const Engine::Vector3& GetFollowOffset() const noexcept {
				return m_followOffset;
			}

			// Playerのローカル座標で、カメラが見る位置のずれを設定する。
			void SetLookAtOffset(const Engine::Vector3& offset) noexcept;
			const Engine::Vector3& GetLookAtOffset() const noexcept {
				return m_lookAtOffset;
			}

			// マウス移動量1カウントあたりの回転量をラジアンで設定する。
			void SetMouseSensitivity(float radiansPerCount) noexcept;
			float GetMouseSensitivity() const noexcept {
				return m_mouseSensitivity;
			}

			// 上下角の可動範囲をラジアンで設定する。
			// 「-90度 < 最小値 < 最大値 < 90度」でなければfalseを返す。
			bool SetPitchLimits(float minPitchRadians, float maxPitchRadians) noexcept;
			float GetMinPitch() const noexcept { return m_minPitch; }
			float GetMaxPitch() const noexcept { return m_maxPitch; }

			// falseにすると壁の遮蔽を無視し、希望距離のまま追従する。
			void SetOcclusionAvoidanceEnabled(bool enabled) noexcept;
			bool IsOcclusionAvoidanceEnabled() const noexcept {
				return m_isOcclusionAvoidanceEnabled;
			}

			// 視点の回転を均す秒数（目標の角度との差が約37%になるまで）。0なら均さない（マウスの動きがそのまま出る）。
			void SetLookSmoothSeconds(float seconds) noexcept;
			float GetLookSmoothSeconds() const noexcept { return m_lookSmoothSeconds; }
			// プレイヤーの位置を追うのを均す秒数（同上）。0なら均さない（位置をそのまま写す）。
			void SetFollowSmoothSeconds(float seconds) noexcept;
			float GetFollowSmoothSeconds() const noexcept { return m_followSmoothSeconds; }
			// 今、追っている位置（プレイヤーの位置を均した物。カメラの注視点はここから決まる）。
			const Engine::Vector3& GetFollowPosition() const noexcept { return m_followPosition; }
			// マウスの代わりに、視点を回す量（ラジアン。右・上が正）を目標の角度へ足す。実際の角度は滑らかに追う。自己検証が、均し方を確かめるのに使う。
			void AddLookInput(float yaw, float pitch) noexcept;
			// 視点の向き（+Zを0、+Xへ回すと正）。実際の角度と、目標の角度。
			float GetViewYaw() const noexcept { return DirectX::XMScalarModAngle(-m_orbitYaw); }
			float GetTargetViewYaw() const noexcept { return DirectX::XMScalarModAngle(-m_targetYaw); }

			// 実際にカメラを置いている距離。遮蔽がなければ希望距離と一致する。
			float GetCurrentDistance() const noexcept {
				return m_currentDistance;
			}
			// 構えの肩越し視点へ寄るか。切り替えは一定の秒数をかけて滑らかに行う。
			void SetAiming(bool aiming) noexcept { m_isAiming = aiming; }
			bool IsAiming() const noexcept { return m_isAiming; }
			// マウスで見回すか（結果のメニューを出している間は止める）。止めている間は、クリックでマウスを取り込み直さず、Fの肩の切り替えも受けない。
			void SetLookEnabled(bool enabled) noexcept { m_isLookEnabled = enabled; }
			bool IsLookEnabled() const noexcept { return m_isLookEnabled; }
			// 肩越し視点への寄り具合（0＝通常、1＝構え）。
			float GetAimBlend() const noexcept { return m_aimBlend; }
			// 肩越しに寄せる側（+1＝右、-1＝左）の、向かう先を変える。今の側からは、ゆっくり滑らかに移る
			// （ばねで引くように。移る途中で向かう先がまた変わっても、動きがつながる。秒数はSetAutoShoulderSwitchSeconds）。
			// プレイヤーが選んでいる側は変えない（カバー中に、向いている側へ自動で寄せる時に使う）。
			void SetShoulderSide(float side) noexcept;
			// 寄せる側を反対へ替え、それをプレイヤーが選んだ側として覚える（Fキー）。
			// こちらは自分で押した切り替えなので、きびきび移る（秒数はSetShoulderSwitchSeconds）。
			void ToggleShoulderSide() noexcept;
			// 今の側（-1〜+1。移っている途中は間の値）。
			float GetShoulderSide() const noexcept { return m_shoulderSide; }
			// プレイヤーが選んでいる側（+1＝右、-1＝左）。カバーを出た時は、この側へ戻す。
			float GetPreferredShoulderSide() const noexcept { return m_preferredShoulderSide; }
			// 構えていない時に、注視点を横へずらす量。0なら主人公が画面の中央に来る。
			void SetShoulderOffset(float offset) noexcept;
			float GetShoulderOffset() const noexcept { return m_shoulderOffset; }
			// 寄せる側を替えた時（Fキー）に、右から左までを移る秒数。0なら一瞬で替わる。
			void SetShoulderSwitchSeconds(float seconds) noexcept;
			float GetShoulderSwitchSeconds() const noexcept { return m_shoulderSwitchSeconds; }
			// カバーが寄せる側を替えた時（SetShoulderSide）に、だいたい移り終えるまでの秒数。0なら一瞬で替わる。
			void SetAutoShoulderSwitchSeconds(float seconds) noexcept;
			float GetAutoShoulderSwitchSeconds() const noexcept { return m_autoShoulderSwitchSeconds; }
			// 構えの時の、注視点からの距離・注視点を右へずらす量・切り替えの秒数。
			void SetAimView(float distance, float shoulderOffset, float blendSeconds) noexcept;
			// 構えの時の、見る高さ（プレイヤーの足元から。ふだんはSetLookAtOffsetの高さ）と、画角（ラジアン。ふだんの画角より狭めるとズームになる）。
			void SetAimFraming(float lookAtHeight, float fieldOfView) noexcept;
			float GetAimLookAtHeight() const noexcept { return m_aimLookAtHeight; }
			float GetAimFieldOfView() const noexcept { return m_aimFieldOfView; }
			// 見る高さを姿勢で変えるために、姿勢を読むPlayerController。Sceneが所有し、このComponentより長く生存させる。nullptrなら立ちのまま。
			void SetPostureSource(const PlayerController* posture) noexcept { m_posture = posture; }
			// 構え中の視点の上下を、構えた上半身が曲がる範囲（CharacterFigure::GetAimViewPitchLimit）までに止めるための見た目。
			// Sceneが所有し、このComponentより長く生存させる。nullptrなら、構え中もふだんの上下角の範囲のまま。
			void SetAimPitchSource(const CharacterFigure* figure) noexcept { m_aimPitchSource = figure; }
			// 姿勢ごとの見る高さ（プレイヤーの足元から）。ふだんの立ちはSetLookAtOffsetの高さ、立って構えた時はSetAimFramingの高さ。
			// 伏せている間は構えられないので、構えの高さはしゃがみの物を使う。
			void SetPostureLookAtHeights(float crouch, float prone, float crouchAim) noexcept;
			float GetCrouchLookAtHeight() const noexcept { return m_crouchLookAtHeight; }
			float GetProneLookAtHeight() const noexcept { return m_proneLookAtHeight; }
			float GetCrouchAimLookAtHeight() const noexcept { return m_crouchAimLookAtHeight; }
			// 立ちからしゃがむ・しゃがみから立つ時に、見る高さを移す秒数（見た目のモーションの秒数とは別に調整できる。0なら一瞬で変わる）。
			// 伏せる・起きる途中は、体の動き（PlayerControllerの秒数）に合わせて移る。
			void SetCrouchHeightSeconds(float seconds) noexcept;
			float GetCrouchHeightSeconds() const noexcept { return m_crouchHeightSeconds; }
			// しゃがんで構えたまま歩く間の見る高さ（企画書「走る・しゃがむ（初版の値）」の「視点」）。しゃがんで構えた時の高さから、歩く間だけこの高さへ上げる。
			// 構えていない時のしゃがみ歩きの高さは変えない（しゃがみの高さのまま）。照準は画面の真ん中のまま。
			// secondsは上げ下げにかける秒数（だいたい着くまで。ばねで移すので、動き始めと止まり際が緩やか）、
			// lowerDelaySecondsは止まってから下げ始めるまでの秒数（歩く・止まるを細かく繰り返しても、視点が上下に揺れないように）。
			void SetCrouchAimMoveLookAt(float height, float seconds, float lowerDelaySeconds) noexcept;
			float GetCrouchAimMoveLookAtHeight() const noexcept { return m_crouchAimMoveLookAtHeight; }
			// 世界空間の軌道角を直接決める。yawはカメラの向き（+Zを0、+Xへ回すと正）、pitchは見下ろす角度。
			// 自己検証で向きをそろえる時に使う。pitchは上下角の可動範囲に収める。
			void SetViewAngles(float yaw, float pitch) noexcept;
			// このカメラのLateUpdateより後に、同じフレームで追従対象を動かした時（カバーで位置を直した時など）に呼ぶ。
			// 動かした後の位置へ追従し直し、壁の遮蔽も解き直す（壁から離れる向きへは、このフレームでは進めない）。
			void RefollowTarget();
			// カメラの位置（直前の追従後）。
			Engine::Vector3 GetViewPosition() const noexcept;

			// 追従の位置・マウス感度・上下角・構えの視点を、カメラの調整値として出す（画角と描画距離は基底が出す）。
			const char* GetTypeName() const noexcept override { return "PlayerCamera"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			void ResolveCameraTransform();
			void RecalculateOrbitFromOffsets() noexcept;

			// 壁の手前へ収めた追従距離を求める。遮蔽がなければ希望距離を返す。
			// hitDistanceへ、壁に当たった距離を返す（当たらなければ無限大）。
			float CalculateUnoccludedDistance(
				const Engine::Vector3& worldLookAt,
				const Engine::Vector3& orbitDirection,
				float desiredDistance,
				float& hitDistance);
			// 構えの寄り具合を反映した希望距離。
			float GetDesiredDistance() const noexcept;
			// 構えの寄り具合（0〜1）に、イーズイン・アウトを掛けた値。距離・横のずれ・見る高さ・画角は、これで混ぜる。
			float GetAimEase() const noexcept;
			// 姿勢の段階（立ち0・しゃがみ1・匍匐2）を、今の姿勢から1フレームぶん進める。
			// 立ち⇔しゃがみは、しゃがむ・立つ時に視点が上下する秒数で、始めと終わりを緩やかに移す（見た目のモーションと同じ曲線）。
			// 伏せる・起きる途中は、移り始めた時の段階から行き先の段階へ、その進み具合で移す（体の動きに合わせる）。
			// deltaTimeが0以下（作った直後）なら、今の姿勢へすぐ合わせる。
			void AdvancePostureLevel(float deltaTime) noexcept;
			// しゃがんで歩く間に、構えの視点を上げる具合を、1フレームぶん進める（AdvancePostureLevelから呼ぶ）。deltaTimeが0なら進めない。
			void AdvanceCrouchMoveLevel(float deltaTime) noexcept;
			// 今の姿勢の段階と構えの寄り具合から、見る高さ（足元から）を求める。
			float CalculateLookAtHeight(float aimEase) const noexcept;
			// 肩越しに注視点を右へずらす量（左の時は負）。構えの寄り具合で、ふだんの量から構えの量へ増やす。
			// ずらす側に壁が近ければ壁の手前までにする（壁の判定と、滑らかに移すのは、1フレームに1回＝advanceがtrueの時だけ）。
			float CalculateShoulderOffset(
				const Engine::Vector3& baseLookAt,
				const Engine::Vector3& right,
				float deltaTime,
				bool advance,
				bool allowExtend);
			// 壁に制限される値（カメラの距離・横へずらす量）を1フレームぶん進める。
			//  - desired：壁が無い時の値。その変化（構えの寄り・左右の切り替え。もうイージング済み）は、そのまま写す。
			//  - allowed：壁を避けた値（desired以下）。そこへ、寄る向きは素早く、離れる向きはゆっくり、滑らかに移す。
			//  - hardLimit：寄っている途中でも越えない値（壁の手前）。
			//  - deltaTimeが0以下：作った直後（allowExtendがtrue）は一瞬で合わせ、同じフレームの2回目（false）は詰めるだけ。
			static void AdvanceWallLimited(
				float& current, float& velocity, float& previousDesired,
				float desired, float allowed, float hardLimit,
				float deltaTime, bool allowExtend) noexcept;
			// 実際の角度を、目標の角度へ滑らかに近づける。
			void AdvanceViewAngles(float deltaTime) noexcept;
			// 今の上下角の範囲（軌道の角度）。ふだんはm_minPitch〜m_maxPitch。構え中は、構えた上半身が曲がる範囲との重なり。
			void GetPitchRange(float& outMin, float& outMax) const noexcept;
			// カメラの距離を決め直す（滑らかに移している途中の状態も捨てる）。
			void ResetDistance(float distance) noexcept;
			// resolveOcclusionがfalseなら追従距離を変えず、角度の変更だけを反映する。
			// allowExtendがfalseなら、壁を避けた距離を詰めるだけで、離れる向きへは進めない（同じフレームの2回目の追従用）。
			bool ApplyFollowTransform(float deltaTime, bool resolveOcclusion, bool allowExtend = true);
			void ReportMissingTarget();

			Engine::Component::Transform* m_target = nullptr; // PlayerのTransform。所有権は持たない。
			Engine::Component::Transform* m_cameraTransform = nullptr; // 自身のGameObjectが所有する。
			Engine::Vector3 m_followOffset = Engine::Vector3(0.0f, 50.0f, -100.0f);
			Engine::Vector3 m_lookAtOffset = Engine::Vector3::Zero;
			float m_orbitYaw = 0.0f; // 世界空間でのカメラ左右角（実際の角度。目標の角度を滑らかに追う）。
			float m_orbitPitch = 0.0f; // 世界の水平面を基準にしたカメラ上下角（同上）。
			float m_targetYaw = 0.0f; // 目標の左右角（マウスで、すぐに変わる）。
			float m_targetPitch = 0.0f; // 目標の上下角。
			float m_lookSmoothSeconds = 0.04f; // 視点の回転を均す秒数。
			// 追っている位置（プレイヤーの位置を均した物）と、均す秒数。
			Engine::Vector3 m_followPosition = Engine::Vector3::Zero;
			bool m_hasFollowPosition = false;
			// このフレームで進める前の追っている位置と、進めた時間（同じフレームの2回目の追従で、進め直すのに使う）。
			Engine::Vector3 m_followPositionBefore = Engine::Vector3::Zero;
			float m_followDeltaTime = 0.0f;
			float m_followSmoothSeconds = 0.06f;
			float m_orbitDistance = 0.0f; // 注視点からカメラまでの希望距離。
			float m_currentDistance = 0.0f; // 壁を避けた結果、実際にカメラを置く距離。
			float m_distanceVelocity = 0.0f; // 距離を滑らかに移している速さ。
			float m_previousDesiredDistance = 0.0f; // 直前のフレームの希望距離。
			// 実際に横へずらしている量（0以上。壁を避けた結果）と、滑らかに移している速さ、直前のフレームの希望の量。
			float m_lateralOffset = 0.0f;
			float m_lateralVelocity = 0.0f;
			float m_previousLateralDesired = 0.0f;
			float m_mouseSensitivity = DirectX::XMConvertToRadians(0.1f);
			float m_minPitch = DirectX::XMConvertToRadians(-80.0f);
			float m_maxPitch = DirectX::XMConvertToRadians(80.0f);
			bool m_hasReportedMissingTarget = false;
			bool m_isOcclusionAvoidanceEnabled = true;
			// マウスで見回すか（SetLookEnabled）。
			bool m_isLookEnabled = true;
			// 構えの肩越し視点。
			bool m_isAiming = false;
			float m_aimBlend = 0.0f;
			float m_aimDistance = 40.0f;
			float m_aimShoulderOffset = 19.0f;
			float m_aimBlendSeconds = 0.25f;
			// 構えの時の、見る高さ（足元から）と画角（ラジアン）。
			float m_aimLookAtHeight = 83.0f;
			float m_aimFieldOfView = DirectX::XMConvertToRadians(50.0f);
			// 姿勢ごとの見る高さ（足元から）。しゃがんだ背丈55・伏せた体の高さ約22に合わせ、立ち（70／構え83）と同じ割合くらいにしてある。
			const PlayerController* m_posture = nullptr;	// 所有権は持たない。
			const CharacterFigure* m_aimPitchSource = nullptr;	// 所有権は持たない。
			float m_crouchLookAtHeight = 45.0f;
			float m_proneLookAtHeight = 25.0f;
			float m_crouchAimLookAtHeight = 52.0f;
			// 姿勢の段階（立ち0・しゃがみ1・匍匐2。間の値は、その間の高さ）。
			float m_postureLevel = 0.0f;
			bool m_hasPostureLevel = false;
			// 伏せる・起きる移り変わりの種類（PlayerController::PostureTransitionの値。0は無し）と、移り始めた時の段階。
			int m_postureTransitionKind = 0;
			float m_postureTransitionFromLevel = 0.0f;
			// しゃがむ・立つ時に視点が上下する秒数と、しゃがみ具合（0＝立ち、1＝しゃがみ。今の値、移り始めた値、向かう先、移り始めてからの秒数）。
			float m_crouchHeightSeconds = 0.15f;
			float m_crouchLevel = 0.0f;
			float m_crouchLevelFrom = 0.0f;
			float m_crouchLevelTarget = 0.0f;
			float m_crouchLevelElapsed = 0.0f;
			// しゃがんで構えたまま歩く間の見る高さと、上げ下げの秒数・止まってから下げ始めるまでの秒数。
			float m_crouchAimMoveLookAtHeight = 62.0f;
			float m_crouchMoveHeightSeconds = 0.4f;
			float m_crouchMoveLowerDelaySeconds = 0.3f;
			// しゃがんで歩く間の上げ具合（0〜1）と、その変わる速さ（ばねで移す）。止まってから下げ始めるまでの残りの秒数。
			// 構えていない間も進めておき、構えの高さにだけ効かせる（歩きながら構えた時、構えた瞬間から歩いている高さになる）。
			float m_crouchMoveLevel = 0.0f;
			float m_crouchMoveVelocity = 0.0f;
			float m_crouchMoveHold = 0.0f;
			// 構えていない時に、注視点を横へずらす量。
			float m_shoulderOffset = 15.0f;
			// 寄せる側を替えた時に、右から左までを移る秒数（短くして、きびきび替わるようにしてある）。
			float m_shoulderSwitchSeconds = 0.12f;
			// カバーが寄せる側を替えた時に、だいたい移り終えるまでの秒数（向きを変えるたびに視点が振れるので、ゆっくりにしてある）。
			float m_autoShoulderSwitchSeconds = 0.25f;
			// 寄せる側（+1＝右、-1＝左）。今の値、向かう先、プレイヤーが選んでいる側。
			float m_shoulderSide = 1.0f;
			float m_shoulderSideTarget = 1.0f;
			float m_preferredShoulderSide = 1.0f;
			// 今の切り替えが、カバーの自動の物（ゆっくり、ばねで引くように移る）か。Fキーの切り替えではfalse（一定の速さで移る）。
			bool m_isShoulderSwitchSoft = false;
			// ゆっくり移っている間の、寄せる側の変わる速さ（1秒あたり）。
			float m_shoulderSideVelocity = 0.0f;

			// 壁を避けて置ける距離（直前の遮蔽の判定の結果）。
			float m_allowedDistance = 0.0f;

			// InputとRendererへ接続するPlayerCameraを1つに限定する非所有参照。
			static PlayerCamera* s_activeCamera;
			// 前のカメラが破棄される時にマウスを捕まえていたか（Sceneの作り直しで捕まえたままにするため）。
			static bool s_shouldRelockMouse;
			bool m_isRegistered = false;	// 現在のシーンで有効なPlayerCameraとして登録済みかどうか。

		public:
			// 現在有効なPlayerCamera。
			static PlayerCamera* GetActive() noexcept {
				return s_activeCamera;
			}
			// 次に作られるカメラに、マウスを取り込ませる（タイトル画面から始める時。クリックせずに視点を回せるように）。
			static void RequestMouseLockOnNextInit() noexcept {
				s_shouldRelockMouse = true;
			}
		};
	} // namespace Component
} // namespace Game
