//! @file PlayerCamera.h
//! @brief Playerへ追従し、世界空間を周回する肩越しのカメラ（PlayerCameraコンポーネント）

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

		//! Playerの位置へ追従し、Playerの旋回から独立して世界空間を周回するカメラ。
		//! @detail Updateで入力を先に反映し、LateUpdateで衝突解決後のPlayer位置へ追従し直す。
		//! 壁との間にレイを飛ばし、遮蔽があれば手前へ寄って壁の向こう側を映さない。
		//!
		//! いつも肩越しに少し横へ寄せる（注視点を画面の横へずらし、Playerを画面の反対の側へ寄せる。距離は変えない）。
		//! 寄せる側は右から始まり、Fキーで左右を替えられる。カバー中は、PlayerCoverの指示で向いている側へ寄る
		//! （右のままだと、壁の左の端では視点が壁の側に残って壁しか見えない）。
		//! 麻酔銃を構えている間は、同じ側の肩の後ろへさらに寄る（ずらす量を増やし、距離を縮め、見る高さを上げ、画角を狭めてズームする）。
		//! 見る高さは姿勢でも変わる（企画書「走る・しゃがむ（初版の値）」）。立ち→しゃがみ→匍匐の順に低くなり、しゃがんで構えると低い所から狙う。
		//!
		//! 動きは全部滑らかにつなぐ。
		//! - 視点の回転: マウスで決まる「目標の角度」へ、実際の角度を滑らかに近づける（マウスの報告がフレームごとに不ぞろいでも、回る速さがばらつかない）。
		//! - 追従: Playerの位置を滑らかに追う（動き出し・止まり・壁の押し戻しが、そのまま画面の揺れにならない）。置き直しは一瞬で合わせる。
		//! - 切り替え: 構えの寄り・左右の切り替えは、決めた秒数で着くまま、始めと終わりを緩やかにする（イーズイン・アウト）。
		//! - 壁: 壁を避けて寄る時は素早く滑らかに、離れる時はゆっくり滑らかに。寄っている途中でも、壁の手前は越えない（壁の向こうは映さない）。
		class PlayerCamera final : public Engine::Component::CameraController {
		public:
			//  追従先のTransformを受け取って作る。
			//! @param [in] target 追従先のTransform（Player）。所有権は持たない。Sceneの終了前にnullptrへ切り離す
			explicit PlayerCamera(
				Engine::Component::Transform* target) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Draw() override;
			void Uninit() override;

			//  追従するターゲットを設定する。
			//! @param [in] target 追従先のTransform。所有権は持たない
			void SetTarget(Engine::Component::Transform* target) noexcept;
			//! 追従するターゲットを返す。
			//! @return 追従先のTransform。設定されていなければnullptr
			Engine::Component::Transform* GetTarget() const noexcept {
				return m_target;
			}

			//  Playerのローカル座標で、初期のカメラ位置を設定する。
			//! @param [in] offset Playerのローカル座標でのカメラ位置。設定後の水平旋回角は世界空間で維持する
			void SetFollowOffset(const Engine::Vector3& offset) noexcept;
			//! Playerのローカル座標での、初期のカメラ位置を返す。
			//! @return Playerのローカル座標でのカメラ位置
			const Engine::Vector3& GetFollowOffset() const noexcept {
				return m_followOffset;
			}

			//  Playerのローカル座標で、カメラが見る位置のずれを設定する。
			//! @param [in] offset Playerのローカル座標での、見る位置のずれ
			void SetLookAtOffset(const Engine::Vector3& offset) noexcept;
			//! Playerのローカル座標での、カメラが見る位置のずれを返す。
			//! @return Playerのローカル座標での、見る位置のずれ
			const Engine::Vector3& GetLookAtOffset() const noexcept {
				return m_lookAtOffset;
			}

			//  マウス移動量1カウントあたりの回転量をラジアンで設定する。
			//! @param [in] radiansPerCount 1カウントあたりの回転量（ラジアン）。負か有限でなければ何もしない
			void SetMouseSensitivity(float radiansPerCount) noexcept;
			//! マウス移動量1カウントあたりの回転量を返す。
			//! @return 1カウントあたりの回転量（ラジアン）
			float GetMouseSensitivity() const noexcept {
				return m_mouseSensitivity;
			}

			//  上下角の可動範囲をラジアンで設定する。
			//! @param [in] minPitchRadians 上下角の下限（ラジアン）
			//! @param [in] maxPitchRadians 上下角の上限（ラジアン）
			//! @retval true  設定した。今の角度と目標の角度も範囲へ収めた
			//! @retval false 「-90度 < 最小値 < 最大値 < 90度」でない・有限でないため、何もしなかった
			bool SetPitchLimits(float minPitchRadians, float maxPitchRadians) noexcept;
			//! 上下角の下限を返す。
			//! @return 上下角の下限（ラジアン）
			float GetMinPitch() const noexcept { return m_minPitch; }
			//! 上下角の上限を返す。
			//! @return 上下角の上限（ラジアン）
			float GetMaxPitch() const noexcept { return m_maxPitch; }

			//  壁の遮蔽を避けるかを設定する。
			//! @param [in] enabled falseにすると壁の遮蔽を無視し、希望距離のまま追従する
			void SetOcclusionAvoidanceEnabled(bool enabled) noexcept;
			//! 壁の遮蔽を避けるかを返す。
			//! @retval true  壁の手前へ寄って、壁の向こうを映さない
			//! @retval false 壁の遮蔽を無視し、希望距離のまま追従する
			bool IsOcclusionAvoidanceEnabled() const noexcept {
				return m_isOcclusionAvoidanceEnabled;
			}

			//  視点の回転を均す秒数を設定する。
			//! @param [in] seconds 目標の角度との差が約37%になるまでの秒数。0なら均さない（マウスの動きがそのまま出る）。負か有限でなければ何もしない
			void SetLookSmoothSeconds(float seconds) noexcept;
			//! 視点の回転を均す秒数を返す。
			//! @return 目標の角度との差が約37%になるまでの秒数
			float GetLookSmoothSeconds() const noexcept { return m_lookSmoothSeconds; }
			//  Playerの位置を追うのを均す秒数を設定する。
			//! @param [in] seconds 追う位置との差が約37%になるまでの秒数。0なら均さない（位置をそのまま写す）。負か有限でなければ何もしない
			void SetFollowSmoothSeconds(float seconds) noexcept;
			//! Playerの位置を追うのを均す秒数を返す。
			//! @return 追う位置との差が約37%になるまでの秒数
			float GetFollowSmoothSeconds() const noexcept { return m_followSmoothSeconds; }
			//! 今、追っている位置を返す。
			//! @return Playerの位置を均した物。カメラの注視点はここから決まる
			const Engine::Vector3& GetFollowPosition() const noexcept { return m_followPosition; }
			//  マウスの代わりに、視点を回す量を目標の角度へ足す。実際の角度は滑らかに追う。
			//! @detail 自己検証が、均し方を確かめるのに使う。
			//! @param [in] yaw   左右に回す量（ラジアン。右が正）
			//! @param [in] pitch 上下に回す量（ラジアン。上が正）
			void AddLookInput(float yaw, float pitch) noexcept;
			//! 視点の向き（実際の角度）を返す。
			//! @return 視点の向き（ラジアン。+Zを0、+Xへ回すと正）
			float GetViewYaw() const noexcept { return DirectX::XMScalarModAngle(-m_orbitYaw); }
			//! 視点の向き（目標の角度）を返す。
			//! @return 目標の視点の向き（ラジアン。+Zを0、+Xへ回すと正）
			float GetTargetViewYaw() const noexcept { return DirectX::XMScalarModAngle(-m_targetYaw); }

			//! 実際にカメラを置いている距離を返す。
			//! @return 注視点からカメラまでの距離。遮蔽がなければ希望距離と一致する
			float GetCurrentDistance() const noexcept {
				return m_currentDistance;
			}
			//! 構えの肩越し視点へ寄るかを設定する。
			//! @detail 切り替えは一定の秒数をかけて滑らかに行う。
			//! @param [in] aiming trueで構えの肩越し視点へ寄る
			void SetAiming(bool aiming) noexcept { m_isAiming = aiming; }
			//! 構えの肩越し視点へ寄っているかを返す。
			//! @retval true  構えの視点へ寄る（寄っている途中も含む）
			//! @retval false ふだんの視点へ戻る
			bool IsAiming() const noexcept { return m_isAiming; }
			//! マウスで見回すかを設定する。
			//! @detail 結果のメニューを出している間は止める。止めている間は、クリックでマウスを取り込み直さず、Fの肩の切り替えも受けない。
			//! @param [in] enabled falseで見回しを止める
			void SetLookEnabled(bool enabled) noexcept { m_isLookEnabled = enabled; }
			//! マウスで見回すかを返す。
			//! @retval true  見回す
			//! @retval false 見回しを止めている
			bool IsLookEnabled() const noexcept { return m_isLookEnabled; }
			//! 肩越し視点への寄り具合を返す。
			//! @return 寄り具合（0＝通常、1＝構え）
			float GetAimBlend() const noexcept { return m_aimBlend; }
			//  肩越しに寄せる側の、向かう先を変える。今の側からは、ゆっくり滑らかに移る。
			//! @detail ばねで引くように移る。移る途中で向かう先がまた変わっても、動きがつながる。秒数はSetAutoShoulderSwitchSeconds。
			//! Playerが選んでいる側は変えない（カバー中に、向いている側へ自動で寄せる時に使う）。
			//! @param [in] side 寄せる側（負なら左、それ以外は右）
			void SetShoulderSide(float side) noexcept;
			//  寄せる側を反対へ替え、それをPlayerが選んだ側として覚える（Fキー）。
			void ToggleShoulderSide() noexcept;
			//! 今の寄せる側を返す。
			//! @return 寄せる側（-1〜+1。+1＝右、-1＝左。移っている途中は間の値）
			float GetShoulderSide() const noexcept { return m_shoulderSide; }
			//! Playerが選んでいる寄せる側を返す。
			//! @detail カバーを出た時は、この側へ戻す。
			//! @return Playerが選んでいる側（+1＝右、-1＝左）
			float GetPreferredShoulderSide() const noexcept { return m_preferredShoulderSide; }
			//  構えていない時に、注視点を横へずらす量を設定する。
			//! @param [in] offset 横へずらす量。0ならPlayerが画面の中央に来る。負か有限でなければ何もしない
			void SetShoulderOffset(float offset) noexcept;
			//! 構えていない時に、注視点を横へずらす量を返す。
			//! @return 横へずらす量
			float GetShoulderOffset() const noexcept { return m_shoulderOffset; }
			//  寄せる側を替えた時（Fキー）に、右から左までを移る秒数を設定する。
			//! @param [in] seconds 右から左までを移る秒数。0なら一瞬で替わる。負か有限でなければ何もしない
			void SetShoulderSwitchSeconds(float seconds) noexcept;
			//! 寄せる側を替えた時（Fキー）に、右から左までを移る秒数を返す。
			//! @return 右から左までを移る秒数
			float GetShoulderSwitchSeconds() const noexcept { return m_shoulderSwitchSeconds; }
			//  カバーが寄せる側を替えた時（SetShoulderSide）に、だいたい移り終えるまでの秒数を設定する。
			//! @param [in] seconds だいたい移り終えるまでの秒数。0なら一瞬で替わる。負か有限でなければ何もしない
			void SetAutoShoulderSwitchSeconds(float seconds) noexcept;
			//! カバーが寄せる側を替えた時に、だいたい移り終えるまでの秒数を返す。
			//! @return だいたい移り終えるまでの秒数
			float GetAutoShoulderSwitchSeconds() const noexcept { return m_autoShoulderSwitchSeconds; }
			//  構えの時の、注視点からの距離・注視点を横へずらす量・切り替えの秒数を設定する。
			//! @param [in] distance       構えの時の、注視点からカメラまでの距離
			//! @param [in] shoulderOffset 構えの時に、注視点を横へずらす量
			//! @param [in] blendSeconds   ふだんの視点と構えの視点を切り替える秒数
			void SetAimView(float distance, float shoulderOffset, float blendSeconds) noexcept;
			//  構えの時の、見る高さと画角を設定する。
			//! @param [in] lookAtHeight 構えの時の見る高さ（Playerの足元から。ふだんはSetLookAtOffsetの高さ）
			//! @param [in] fieldOfView  構えの時の画角（ラジアン。ふだんの画角より狭めるとズームになる）
			void SetAimFraming(float lookAtHeight, float fieldOfView) noexcept;
			//! 構えの時の見る高さを返す。
			//! @return 構えの時の見る高さ（Playerの足元から）
			float GetAimLookAtHeight() const noexcept { return m_aimLookAtHeight; }
			//! 構えの時の画角を返す。
			//! @return 構えの時の画角（ラジアン）
			float GetAimFieldOfView() const noexcept { return m_aimFieldOfView; }
			//! 見る高さを姿勢で変えるために、姿勢を読むPlayerControllerを設定する。
			//! @param [in] posture 姿勢を読むPlayerController。Sceneが所有し、このComponentより長く生存させる。nullptrなら立ちのまま
			void SetPostureSource(const PlayerController* posture) noexcept { m_posture = posture; }
			//! 構え中の視点の上下を、構えた上半身が曲がる範囲（CharacterFigure::GetAimViewPitchLimit）までに止めるための見た目を設定する。
			//! @param [in] figure Playerの見た目。Sceneが所有し、このComponentより長く生存させる。nullptrなら、構え中もふだんの上下角の範囲のまま
			void SetAimPitchSource(const CharacterFigure* figure) noexcept { m_aimPitchSource = figure; }
			//  姿勢ごとの見る高さ（Playerの足元から）を設定する。
			//! @detail ふだんの立ちはSetLookAtOffsetの高さ、立って構えた時はSetAimFramingの高さ。
			//! @param [in] crouch    しゃがみの見る高さ
			//! @param [in] prone     匍匐の見る高さ
			//! @param [in] crouchAim しゃがんで構えた時の見る高さ（伏せている間は構えられないので、構えの高さはしゃがみの物を使う）
			void SetPostureLookAtHeights(float crouch, float prone, float crouchAim) noexcept;
			//! しゃがみの見る高さを返す。
			//! @return しゃがみの見る高さ（Playerの足元から）
			float GetCrouchLookAtHeight() const noexcept { return m_crouchLookAtHeight; }
			//! 匍匐の見る高さを返す。
			//! @return 匍匐の見る高さ（Playerの足元から）
			float GetProneLookAtHeight() const noexcept { return m_proneLookAtHeight; }
			//! しゃがんで構えた時の見る高さを返す。
			//! @return しゃがんで構えた時の見る高さ（Playerの足元から）
			float GetCrouchAimLookAtHeight() const noexcept { return m_crouchAimLookAtHeight; }
			//  立ちからしゃがむ・しゃがみから立つ時に、見る高さを移す秒数を設定する。
			//! @param [in] seconds 見る高さを移す秒数（見た目のモーションの秒数とは別に調整できる。0なら一瞬で変わる）。
			//! 伏せる・起きる途中は、体の動き（PlayerControllerの秒数）に合わせて移る
			void SetCrouchHeightSeconds(float seconds) noexcept;
			//! 立ちからしゃがむ・しゃがみから立つ時に、見る高さを移す秒数を返す。
			//! @return 見る高さを移す秒数
			float GetCrouchHeightSeconds() const noexcept { return m_crouchHeightSeconds; }
			//  しゃがんで構えたまま歩く間の見る高さと、その上げ下げの秒数を設定する。
			//! @param [in] height            しゃがんで構えたまま歩く間の見る高さ（企画書「走る・しゃがむ（初版の値）」の「視点」）。
			//! しゃがんで構えた時の高さから、歩く間だけこの高さへ上げる
			//! @param [in] seconds           上げ下げにかける秒数（だいたい着くまで。ばねで移すので、動き始めと止まり際が緩やか）
			//! @param [in] lowerDelaySeconds 止まってから下げ始めるまでの秒数（歩く・止まるを細かく繰り返しても、視点が上下に揺れないように）
			void SetCrouchAimMoveLookAt(float height, float seconds, float lowerDelaySeconds) noexcept;
			//! しゃがんで構えたまま歩く間の見る高さを返す。
			//! @return しゃがんで構えたまま歩く間の見る高さ（Playerの足元から）
			float GetCrouchAimMoveLookAtHeight() const noexcept { return m_crouchAimMoveLookAtHeight; }
			//  世界空間の軌道角を直接決める。
			//! @param [in] yaw   カメラの向き（+Zを0、+Xへ回すと正）
			//! @param [in] pitch 見下ろす角度。上下角の可動範囲に収める
			void SetViewAngles(float yaw, float pitch) noexcept;
			//  同じフレームで追従対象を動かした後の位置へ追従し直し、壁の遮蔽も解き直す。
			void RefollowTarget();
			//  カメラの位置（直前の追従後）を返す。
			//! @return カメラの位置。カメラのTransformが無ければ原点
			Engine::Vector3 GetViewPosition() const noexcept;

			//! 型名「PlayerCamera」を返す。
			//! @return "PlayerCamera"
			const char* GetTypeName() const noexcept override { return "PlayerCamera"; }
			//  追従の位置・マウス感度・上下角・構えの視点を、カメラの調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			//  自身のGameObjectのTransform（カメラの位置）を探して覚える。
			void ResolveCameraTransform();
			//  Playerローカルの初期オフセットから、世界空間の軌道角と希望距離を求め直す。
			void RecalculateOrbitFromOffsets() noexcept;

			//  壁の手前へ収めた追従距離を求める。
			//! @param [in]  worldLookAt     注視点（ワールド）
			//! @param [in]  orbitDirection  注視点からカメラへの単位方向
			//! @param [in]  desiredDistance 壁が無い時の距離（希望距離）
			//! @param [out] hitDistance     壁に当たった距離。当たらなければ無限大
			//! @return 壁の手前へ収めた距離。遮蔽がなければ希望距離
			float CalculateUnoccludedDistance(
				const Engine::Vector3& worldLookAt,
				const Engine::Vector3& orbitDirection,
				float desiredDistance,
				float& hitDistance);
			//  構えの寄り具合を反映した希望距離を返す。
			//! @return 注視点からカメラまでの希望距離
			float GetDesiredDistance() const noexcept;
			//  構えの寄り具合（0〜1）に、イーズイン・アウトを掛けた値を返す。
			//! @return イーズイン・アウトを掛けた寄り具合（0〜1）。距離・横のずれ・見る高さ・画角は、これで混ぜる
			float GetAimEase() const noexcept;
			//  姿勢の段階（立ち0・しゃがみ1・匍匐2）を、今の姿勢から1フレームぶん進める。
			//! @param [in] deltaTime 進める秒数。0以下（作った直後）なら、今の姿勢へすぐ合わせる
			void AdvancePostureLevel(float deltaTime) noexcept;
			//  しゃがんで歩く間に、構えの視点を上げる具合を、1フレームぶん進める（AdvancePostureLevelから呼ぶ）。
			//! @param [in] deltaTime 進める秒数。0なら進めない
			void AdvanceCrouchMoveLevel(float deltaTime) noexcept;
			//  今の姿勢の段階と構えの寄り具合から、見る高さ（足元から）を求める。
			//! @param [in] aimEase 構えの寄り具合（GetAimEaseの値）
			//! @return 見る高さ（Playerの足元から）
			float CalculateLookAtHeight(float aimEase) const noexcept;
			//  肩越しに注視点を横へずらす量を求める。
			//! @param [in] baseLookAt  ずらす前の注視点（ワールド）
			//! @param [in] right       カメラの右方向（水平の単位ベクトル）
			//! @param [in] deltaTime   進める秒数
			//! @param [in] advance     trueの時だけ、壁の判定と滑らかに移すのを行う（1フレームに1回）
			//! @param [in] allowExtend falseなら、壁から離れる向きへは進めない（同じフレームの2回目の追従用）
			//! @return 注視点を右へずらす量（左の時は負）
			float CalculateShoulderOffset(
				const Engine::Vector3& baseLookAt,
				const Engine::Vector3& right,
				float deltaTime,
				bool advance,
				bool allowExtend);
			//  壁に制限される値（カメラの距離・横へずらす量）を1フレームぶん進める。
			//! @param [in,out] current         今の値
			//! @param [in,out] velocity        今の値を滑らかに移している速さ
			//! @param [in,out] previousDesired 直前のフレームの希望の値
			//! @param [in]     desired         壁が無い時の値。その変化（構えの寄り・左右の切り替え。もうイージング済み）は、そのまま写す
			//! @param [in]     allowed         壁を避けた値（desired以下）。そこへ、寄る向きは素早く、離れる向きはゆっくり、滑らかに移す
			//! @param [in]     hardLimit       寄っている途中でも越えない値（壁の手前）
			//! @param [in]     deltaTime       進める秒数。0以下なら、作った直後（allowExtendがtrue）は一瞬で合わせ、同じフレームの2回目（false）は詰めるだけ
			//! @param [in]     allowExtend     falseなら、離れる向きへは進めない
			static void AdvanceWallLimited(
				float& current, float& velocity, float& previousDesired,
				float desired, float allowed, float hardLimit,
				float deltaTime, bool allowExtend) noexcept;
			//  実際の角度を、目標の角度へ滑らかに近づける。
			//! @param [in] deltaTime 進める秒数
			void AdvanceViewAngles(float deltaTime) noexcept;
			//  今の上下角の範囲（軌道の角度）を求める。
			//! @param [out] outMin 上下角の下限（ラジアン）
			//! @param [out] outMax 上下角の上限（ラジアン）
			void GetPitchRange(float& outMin, float& outMax) const noexcept;
			//  カメラの距離を決め直す（滑らかに移している途中の状態も捨てる）。
			//! @param [in] distance 決め直す距離
			void ResetDistance(float distance) noexcept;
			//  Playerの位置へカメラを追従させ、カメラの位置と注視点を決める。
			//! @param [in] deltaTime        進める秒数
			//! @param [in] resolveOcclusion falseなら追従距離を変えず、角度の変更だけを反映する
			//! @param [in] allowExtend      falseなら、壁を避けた距離を詰めるだけで、離れる向きへは進めない（同じフレームの2回目の追従用）
			//! @retval true  追従した
			//! @retval false 追従先かカメラのTransformが無いため、何もしなかった
			bool ApplyFollowTransform(float deltaTime, bool resolveOcclusion, bool allowExtend = true);
			//  追従先が無い事を、1度だけエラーとして出す。
			void ReportMissingTarget();

			Engine::Component::Transform* m_target = nullptr; //!< PlayerのTransform。所有権は持たない。
			Engine::Component::Transform* m_cameraTransform = nullptr; //!< カメラの位置。自身のGameObjectが所有する。
			Engine::Vector3 m_followOffset = Engine::Vector3(0.0f, 50.0f, -100.0f);	//!< Playerのローカル座標での、初期のカメラ位置
			Engine::Vector3 m_lookAtOffset = Engine::Vector3::Zero;	//!< Playerのローカル座標での、見る位置のずれ
			float m_orbitYaw = 0.0f; //!< 世界空間でのカメラ左右角（実際の角度。目標の角度を滑らかに追う）。
			float m_orbitPitch = 0.0f; //!< 世界の水平面を基準にしたカメラ上下角（実際の角度。目標の角度を滑らかに追う）。
			float m_targetYaw = 0.0f; //!< 目標の左右角（マウスで、すぐに変わる）。
			float m_targetPitch = 0.0f; //!< 目標の上下角。
			float m_lookSmoothSeconds = 0.04f; //!< 視点の回転を均す秒数。
			//! 追っている位置（Playerの位置を均した物）。
			Engine::Vector3 m_followPosition = Engine::Vector3::Zero;
			bool m_hasFollowPosition = false;	//!< m_followPositionが使えるか
			//! このフレームで進める前の追っている位置（同じフレームの2回目の追従で、進め直すのに使う）。
			Engine::Vector3 m_followPositionBefore = Engine::Vector3::Zero;
			float m_followDeltaTime = 0.0f;	//!< このフレームで追う位置を進めた時間（同じフレームの2回目の追従で、進め直すのに使う）
			float m_followSmoothSeconds = 0.06f;	//!< Playerの位置を追うのを均す秒数
			float m_orbitDistance = 0.0f; //!< 注視点からカメラまでの希望距離。
			float m_currentDistance = 0.0f; //!< 壁を避けた結果、実際にカメラを置く距離。
			float m_distanceVelocity = 0.0f; //!< 距離を滑らかに移している速さ。
			float m_previousDesiredDistance = 0.0f; //!< 直前のフレームの希望距離。
			float m_lateralOffset = 0.0f;	//!< 実際に横へずらしている量（0以上。壁を避けた結果）
			float m_lateralVelocity = 0.0f;	//!< 横へずらす量を滑らかに移している速さ
			float m_previousLateralDesired = 0.0f;	//!< 直前のフレームの、横へずらす希望の量
			float m_mouseSensitivity = DirectX::XMConvertToRadians(0.1f);	//!< マウス移動量1カウントあたりの回転量（ラジアン）
			float m_minPitch = DirectX::XMConvertToRadians(-80.0f);	//!< 上下角の下限（ラジアン）
			float m_maxPitch = DirectX::XMConvertToRadians(80.0f);	//!< 上下角の上限（ラジアン）
			bool m_hasReportedMissingTarget = false;	//!< 追従先が無い事を、もうエラーとして出したか
			bool m_isOcclusionAvoidanceEnabled = true;	//!< 壁の遮蔽を避けるか
			bool m_isLookEnabled = true;	//!< マウスで見回すか（SetLookEnabled）。
			bool m_isAiming = false;	//!< 構えの肩越し視点へ寄るか
			float m_aimBlend = 0.0f;	//!< 構えの肩越し視点への寄り具合（0＝通常、1＝構え）
			float m_aimDistance = 40.0f;	//!< 構えの時の、注視点からカメラまでの距離
			float m_aimShoulderOffset = 19.0f;	//!< 構えの時に、注視点を横へずらす量
			float m_aimBlendSeconds = 0.25f;	//!< ふだんの視点と構えの視点を切り替える秒数
			float m_aimLookAtHeight = 83.0f;	//!< 構えの時の、見る高さ（足元から）
			float m_aimFieldOfView = DirectX::XMConvertToRadians(50.0f);	//!< 構えの時の画角（ラジアン）
			const PlayerController* m_posture = nullptr;	//!< 姿勢を読むPlayerController。所有権は持たない。
			const CharacterFigure* m_aimPitchSource = nullptr;	//!< 構えた上半身が曲がる範囲を読む見た目。所有権は持たない。
			//! しゃがみの見る高さ（足元から）。
			//! @detail 姿勢ごとの見る高さは、しゃがんだ背丈55・伏せた体の高さ約22に合わせ、立ち（70／構え83）と同じ割合くらいにしてある。
			float m_crouchLookAtHeight = 45.0f;
			float m_proneLookAtHeight = 25.0f;	//!< 匍匐の見る高さ（足元から）
			float m_crouchAimLookAtHeight = 52.0f;	//!< しゃがんで構えた時の見る高さ（足元から）
			float m_postureLevel = 0.0f;	//!< 姿勢の段階（立ち0・しゃがみ1・匍匐2。間の値は、その間の高さ）。
			bool m_hasPostureLevel = false;	//!< m_postureLevelが使えるか
			int m_postureTransitionKind = 0;	//!< 伏せる・起きる移り変わりの種類（PlayerController::PostureTransitionの値。0は無し）
			float m_postureTransitionFromLevel = 0.0f;	//!< 伏せる・起きる移り変わりを始めた時の段階
			float m_crouchHeightSeconds = 0.15f;	//!< しゃがむ・立つ時に視点が上下する秒数
			float m_crouchLevel = 0.0f;	//!< しゃがみ具合（0＝立ち、1＝しゃがみ）の今の値
			float m_crouchLevelFrom = 0.0f;	//!< しゃがみ具合の、移り始めた値
			float m_crouchLevelTarget = 0.0f;	//!< しゃがみ具合の、向かう先
			float m_crouchLevelElapsed = 0.0f;	//!< しゃがみ具合が移り始めてからの秒数
			float m_crouchAimMoveLookAtHeight = 62.0f;	//!< しゃがんで構えたまま歩く間の見る高さ
			float m_crouchMoveHeightSeconds = 0.4f;	//!< しゃがんで歩く時に、視点を上げ下げする秒数
			float m_crouchMoveLowerDelaySeconds = 0.3f;	//!< 止まってから、視点を下げ始めるまでの秒数
			//! しゃがんで歩く間の上げ具合（0〜1）。
			//! @detail 構えていない間も進めておき、構えの高さにだけ効かせる（歩きながら構えた時、構えた瞬間から歩いている高さになる）。
			float m_crouchMoveLevel = 0.0f;
			float m_crouchMoveVelocity = 0.0f;	//!< 上げ具合の変わる速さ（ばねで移す）
			float m_crouchMoveHold = 0.0f;	//!< 止まってから下げ始めるまでの残りの秒数
			float m_shoulderOffset = 15.0f;	//!< 構えていない時に、注視点を横へずらす量。
			//! 寄せる側を替えた時に、右から左までを移る秒数（短くして、きびきび替わるようにしてある）。
			float m_shoulderSwitchSeconds = 0.12f;
			//! カバーが寄せる側を替えた時に、だいたい移り終えるまでの秒数（向きを変えるたびに視点が振れるので、ゆっくりにしてある）。
			float m_autoShoulderSwitchSeconds = 0.25f;
			float m_shoulderSide = 1.0f;	//!< 寄せる側（+1＝右、-1＝左）の今の値
			float m_shoulderSideTarget = 1.0f;	//!< 寄せる側の向かう先
			float m_preferredShoulderSide = 1.0f;	//!< Playerが選んでいる寄せる側
			//! 今の切り替えが、カバーの自動の物（ゆっくり、ばねで引くように移る）か。Fキーの切り替えではfalse（一定の速さで移る）。
			bool m_isShoulderSwitchSoft = false;
			float m_shoulderSideVelocity = 0.0f;	//!< ゆっくり移っている間の、寄せる側の変わる速さ（1秒あたり）。

			float m_allowedDistance = 0.0f;	//!< 壁を避けて置ける距離（直前の遮蔽の判定の結果）。

			//! InputとRendererへ接続するPlayerCameraを1つに限定する非所有参照。
			static PlayerCamera* s_activeCamera;
			//! 前のカメラが破棄される時にマウスを捕まえていたか（Sceneの作り直しで捕まえたままにするため）。
			static bool s_shouldRelockMouse;
			bool m_isRegistered = false;	//!< 現在のシーンで有効なPlayerCameraとして登録済みかどうか。

		public:
			//! 現在有効なPlayerCameraを返す。
			//! @return 現在有効なPlayerCamera。無ければnullptr
			static PlayerCamera* GetActive() noexcept {
				return s_activeCamera;
			}
			//! 次に作られるカメラに、マウスを取り込ませる（タイトル画面から始める時。クリックせずに視点を回せるように）。
			static void RequestMouseLockOnNextInit() noexcept {
				s_shouldRelockMouse = true;
			}
		};
	} // namespace Component
} // namespace Game
