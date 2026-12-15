//! @file CharacterFigure.h
//! @brief PlayerとEnemyの見た目（骨で動かす人型のモデルと、状態に合ったモーション）を受け持つCharacterFigureコンポーネント

#pragma once

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Animator;
		class ModelRenderer;
		class SkinnedModelRenderer;
		class Transform;
	}
	namespace Resource {
		class AnimationClipResource;
	}
}

namespace Game {
	namespace Component {
		class EnemyController;
		class EnemyGun;
		class PlayerController;
		class PlayerHealth;

		//! PlayerとEnemyの見た目（企画書「見た目（初版の値）」）。骨で動かす人型のモデルに、状態に合ったモーションを再生させる。
		//! @detail どのモーションを再生するかは、Player・Enemyの状態と、実際に動いた速さから毎フレーム決める。
		//! 歩き・走りは、モーションが自然に進む速さと実際の速さの比で再生の速さを決めるので、足が床を滑らない。
		//! Enemyがその場で大きく向きを変える間は、足を踏み替えて回るモーションを、体が回った角度に合う位置で再生する（同じく足が滑らない）。
		//!
		//! モーションの切り替えは約0.1秒で混ぜる。Transform・Collider・カメラは変えない（見た目だけ）。
		//!
		//! 押し戻し後の位置で決めるためLateUpdateで動く。骨の位置（頭の高さ・右手）を読むので、Animatorより後に追加する
		//! （モーションの切り替えが1フレーム遅れるだけで、手に持つ物は手とずれない）。
		class CharacterFigure final : public Engine::Component::Component {
		public:
			//! モーション（アニメーションのクリップ）への共有参照。
			using Clip = std::shared_ptr<Engine::Resource::AnimationClipResource>;

			//! 状態ごとのモーション。Idleは必須。ほかは無ければ近いモーションで代用する。
			//! @detail 代用の順：走り→歩き→待機、しゃがみ歩き→しゃがみ待機→待機、構え→腕はそのまま、
			//! 眠り→待機のまま体を暗くする、カバーで止まった姿勢・横歩き→進む向きを向いて立つ・歩く。
			struct Clips {
				Clip Idle;			//!< 立った待機（必須）
				Clip Walk;			//!< 歩き
				Clip Run;			//!< 走り
				Clip CrouchIdle;	//!< しゃがみ待機
				Clip CrouchWalk;	//!< しゃがみ歩き
				Clip Aim;	//!< 上半身だけに重ねる構え（全身の構えのモーションが無い姿勢・Enemyで使う）
				//! 構えたまま立って止まっている時の、全身の構えのモーション。無ければ、待機の脚に上半身の構えを重ねる。
				Clip AimIdle;
				Clip AimCrouchIdle;	//!< 構えたまましゃがんで止まっている時の、全身の構えのモーション。無ければ同じく重ねる
				//! 構えたまま前へ歩く時の、全身のモーション（体は構えた向きのまま）。
				//! @detail 前・後ろ・左・右の4本のうち、動く向きの両側にある2本を、混ぜた姿勢の進む向きが動く向きに合う割合で混ぜる。
				//! 近い物が無ければ、歩きの脚に上半身の構えを重ねる。
				Clip AimWalkForward;
				Clip AimWalkBackward;	//!< 構えたまま後ろへ歩く時の、全身のモーション
				Clip AimStrafeLeft;		//!< 構えたまま左へ歩く時の、全身のモーション
				Clip AimStrafeRight;	//!< 構えたまま右へ歩く時の、全身のモーション
				Clip Sleep;				//!< 眠り（崩れて倒れる）
				//! カバーで止まっている時の、背中を壁に付けて立った姿勢（高い壁）。左へ顔を向ける（覗く）。
				//! @detail 壁が体の右にある時はRight、左にある時はLeftを使う（立ち・しゃがみとも）。
				Clip CoverStandLeft;
				Clip CoverStandRight;	//!< 背中を壁に付けて立った姿勢。右へ顔を向ける
				Clip CoverCrouchLeft;	//!< 背中を壁に付けてしゃがんだ姿勢（低い物陰）。左へ顔を向ける
				Clip CoverCrouchRight;	//!< 背中を壁に付けてしゃがんだ姿勢（低い物陰）。右へ顔を向ける
				//! 高い壁のカバーで、背中を壁に付けたまま体から見て左へ横歩きする。
				//! @detail 壁が体の右にある時はRight、左にある時はLeftを使う。
				Clip CoverSneakLeft;
				Clip CoverSneakRight;	//!< 高い壁のカバーで、背中を壁に付けたまま体から見て右へ横歩きする
				//! 匍匐の伏せた待機。
				//! @detail 伏せた待機・這い進むが無ければ、しゃがみ待機・しゃがみ歩きで代用する。
				//! 伏せる・起きる移り変わりが無ければ、行き先の姿勢へ混ぜるだけにする。
				Clip ProneIdle;
				Clip ProneForward;		//!< 匍匐で這い進む
				Clip CrouchToProne;		//!< 移り変わり：しゃがみ→伏せる
				Clip ProneToCrouch;		//!< 移り変わり：伏せた所→しゃがみ
				Clip ProneToStand;		//!< 移り変わり：伏せた所→立つ
				//! 止まったまま立つ・しゃがむ時のつなぎ（立ち→しゃがみ）。無ければ、行き先の姿勢へ混ぜるだけにする。
				Clip StandToCrouch;
				Clip CrouchToStand;		//!< 止まったまま立つ・しゃがむ時のつなぎ（しゃがみ→立ち）
				//! Enemyが、その場で左へ足を踏み替えて向きを変える（旋回）。
				//! @detail 腰の回りは取り込みで取り除いてある（GetRootTurn）。無ければ、待機のまま体を回す。
				Clip TurnLeft;
				Clip TurnRight;			//!< Enemyが、その場で右へ足を踏み替えて向きを変える（旋回）
				//! 体力が尽きて倒れる（Player）。1回だけ再生して、倒れた姿勢で止まる。無ければ、伏せた待機で代用する。
				Clip Death;
				//! Enemyが撃つ間（反動）に、構えの代わりに上半身へ重ねる。無ければ、構えのまま。
				Clip Fire;
				//! Enemyが弾倉を替える間に、構えの代わりに上半身へ重ねる。無ければ、構えのまま。
				Clip Reload;
			};

			//! 調整値。ここの初期値の上から、保存データ（`Assets/Prefabs/Prefabs.json`）の値を読み込む。
			//! @detail シーンエディタのインスペクターから変えられる（Reflect）。
			struct Tuning {
				//! モーションを混ぜる秒数。企画書「見た目（初版の値）」：約0.1秒で滑らかに混ぜる。
				float BlendSeconds = 0.1f;
				//! カバー中（構えていない時）に、全身のモーションを混ぜる秒数。
				//! @detail 背中を付けた姿勢・壁に沿った歩き・反対向きの姿勢の間を移る時に使う。
				//! 向きを変えるたびに姿勢が替わるので、ふだんより長くして、ゆっくり移す。
				float CoverBlendSeconds = 0.25f;
				//! しゃがんで構えたまま、止まった構え（片膝を突く）と歩く（しゃがみ歩きに上半身の構え）の間を移る時に、
				//! 全身のモーションと上半身の構えを混ぜる秒数。
				//! @detail 片膝を突く姿勢と歩く姿勢は大きく違うので、ふだんの秒数では急に見える。
				float CrouchAimMoveBlendSeconds = 0.25f;
				//! 右手の骨から見た、手に持つ銃（グリップの中心）の位置（モデルの単位）。
				//! @detail 銃ごとの初期値は、組み立てる時にSetWeaponGripで渡す（Playerの麻酔銃と、Enemyのライフルで違う）。
				Engine::Vector3 WeaponOffset = Engine::Vector3(0.0f, 14.0f, 4.0f);
				Engine::Vector3 WeaponEuler = Engine::Vector3::Zero;	//!< 右手の骨から見た、手に持つ銃の向き（ラジアン）
				//! 左手を銃へ添える位置：左の手のひらを当てる銃の上の点（銃のモデルの座標）。
				Engine::Vector3 SupportGunPoint = Engine::Vector3::Zero;
				//! 左手を銃へ添える位置：左手の骨から見た手のひらの中心（モデルの単位）。
				Engine::Vector3 SupportPalmOffset = Engine::Vector3(0.0f, 8.0f, 0.0f);
				//! 背中を壁に付ける・壁から離して歩き出す時に、体の向きを90°回すのにかける秒数。
				//! @detail だいたい回り終えるまでの秒数。始めと終わりは緩やか。
				float CoverTurnSeconds = 0.2f;
				//! 再生の速さを決める速さの、1フレームごとの揺れを均す秒数（この秒数でほぼ追いつく）。
				float SpeedSmoothingSeconds = 0.08f;
				//! Enemyが、その場でこれ以上（ラジアン）向きを変える時だけ、足を踏み替えて回るモーションを再生する。
				//! @detail 小さな向き替えは、頭と上半身の先行だけで済ませる（待機のまま体を回す）。
				float TurnClipMinAngle = Engine::PI * 45.0f / 180.0f;
				//! 倒れるモーションの再生の速さ（1で元の速さ。元は、よろけてから約3秒で床に倒れる）。
				float DeathSpeed = 1.3f;
				//! Playerが構えている間、視点の上下に合わせて上半身（背骨）を前後へ曲げる割合（1で視点と同じ角度。0で曲げない）。
				float AimPitchScale = 1.0f;
				//! 構えで上半身を曲げる角度の上限（ラジアン）。
				//! @detail カメラは上下に大きく動くが、背骨をそこまで曲げると不自然なので、上限で止める。
				float AimPitchLimit = Engine::PI * 60.0f / 180.0f;
			};

			//  同じGameObjectの描画・Animatorと、手に持つ銃・モーション・背丈を受け取って作る。
			//! @param [in] model    人型のモデルの描画。同じGameObjectが所有する
			//! @param [in] animator 骨を動かすAnimator。同じGameObjectが所有する（modelの後に追加済みであること）
			//! @param [in] weapon   右手に持つ銃（Playerは構えた時だけ出す麻酔銃、Enemyはいつも持つライフル）。なければnullptr
			//! @param [in] clips    状態ごとのモーション
			//! @param [in] height   立って待機している時の見た目の背丈（ワールド単位）。0以下なら初期値を使う
			CharacterFigure(
				Engine::Component::SkinnedModelRenderer* model,
				Engine::Component::Animator* animator,
				Engine::Component::ModelRenderer* weapon,
				Clips clips,
				float height) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			//! 動きを決める元として、Playerの操作を渡す。
			//! @detail SetEnemySourceとどちらか片方を渡す。Sceneが所有し、このComponentより長く生存させる。
			//! @param [in] player Playerの操作
			void SetPlayerSource(const PlayerController* player) noexcept { m_player = player; }
			//! 動きを決める元として、Enemyの頭脳を渡す。
			//! @detail SetPlayerSourceとどちらか片方を渡す。Sceneが所有し、このComponentより長く生存させる。
			//! @param [in] enemy Enemyの頭脳
			void SetEnemySource(const EnemyController* enemy) noexcept { m_enemy = enemy; }
			//! Playerの体力を渡す。
			//! @detail 倒れた後（PlayerHealth::IsDown）は、倒れるモーションを再生する。渡さなければ、倒れる見た目は出さない。
			//! @param [in] health Playerの体力
			void SetHealthSource(const PlayerHealth* health) noexcept { m_health = health; }
			//! Enemyの銃を渡す。
			//! @detail 撃っている間・弾倉を替えている間の上半身のモーションを決めるのに読む。渡さなければ、構えだけ。
			//! @param [in] gun Enemyの銃
			void SetEnemyGun(const EnemyGun* gun) noexcept { m_gun = gun; }

			//  体（と麻酔銃）を出す・消す（隠れ場所に入った時など）。
			//! @param [in] visible trueで出す
			void SetVisible(bool visible) noexcept;
			//! 体を出しているかを返す。
			//! @retval true  出している
			//! @retval false 消している
			bool IsVisible() const noexcept { return m_isVisible; }

			//  手に持つ銃が、今見えているかを返す。
			//! @retval true  見えている（Playerは構えている間だけ、Enemyは起きている間）
			//! @retval false 見えていない・銃が無い
			bool IsWeaponShown() const noexcept;
			//  直前のLateUpdateでの、銃口が向いている向きを返す。
			//! @return 銃口が向いている向き（ワールド。長さ1）。銃を持たない・まだ決まっていない時はゼロ
			Engine::Vector3 GetWeaponDirection() const noexcept;
			//! 銃口の位置を渡す。組み立てる時に渡す。
			//! @param [in] point 銃口の位置（銃のモデルの座標。銃口が+X）
			void SetWeaponMuzzle(const Engine::Vector3& point) noexcept {
				m_weaponMuzzle = point;
				m_hasWeaponMuzzle = true;
			}
			//  直前のLateUpdateでの、銃口の位置を返す。
			//! @param [out] outPosition 銃口の位置（ワールド）
			//! @retval true  銃口の位置を返した
			//! @retval false 銃を手に持っていない・銃口の位置を渡されていない
			bool GetWeaponMuzzlePosition(Engine::Vector3& outPosition) const noexcept;
			//! 直前のLateUpdateで、左の手のひらが、銃の上の添える点からどれだけ離れていたかを返す。
			//! @detail 自己検証が、左手が銃へ届いている事を確かめる（銃・モーション・持ち方の値を変えた時に、手が銃から離れていないか）。
			//! @return 離れていた距離（ワールドの長さ）。左手を添えていない間は負
			float GetWeaponSupportGap() const noexcept { return m_weaponSupportGap; }
			//! 人型のモデルの描画を返す。
			//! @detail Playerだけを照らす補助光（PlayerFillLight）を、体と銃の両方へ当てるのに使う。
			//! @return 人型のモデルの描画（同じGameObjectが所有する）
			Engine::Component::SkinnedModelRenderer* GetModelRenderer() const noexcept { return m_model; }
			//! 手に持つ銃の描画を返す。
			//! @return 手に持つ銃の描画（同じGameObjectが所有する）。銃を読めなかった時はnullptr
			Engine::Component::ModelRenderer* GetWeaponRenderer() const noexcept { return m_weapon; }

			//  構えた上半身が視点の上下に付いて行ける、視点の上下の角度の上限を返す。
			//! @return 角度の上限（ラジアン、0以上。曲げる上限÷合わせる割合）。上半身を曲げない（Playerでない・合わせる割合が0）なら負（止めない）
			float GetAimViewPitchLimit() const noexcept;

			//! 直前のLateUpdateでの、頭の上の高さを返す。
			//! @return 頭の上の高さ（Transformの位置から、ワールド単位）
			float GetHeadTopHeight() const noexcept { return m_headTopHeight; }
			//! 直前のLateUpdateで再生していた全身のモーションが、足を滑らせずに進む速さを返す。
			//! @detail 自己検証が、実際の速さと合っているかを確かめる。
			//! @return 進む速さ（ワールド単位/秒）。進まないモーション（待機など）は0
			float GetMotionGroundSpeed() const noexcept { return m_motionGroundSpeed; }
			//! 直前のLateUpdateで再生していた全身のモーション（構えて歩く間は混ぜた2本）が、足を滑らせずに進む向きを返す。
			//! @detail 自己検証が、実際に動いた向きと合っているかを確かめる（横・後ろへ歩く、壁に背を付けて横歩きする）。
			//! @return 進む向き（ワールド。長さ1）。進まないモーションはゼロ
			const Engine::Vector3& GetMotionGroundDirection() const noexcept { return m_motionGroundDirection; }
			//! 足が床に着いた回数を返す。
			//! @detail そのフレームに画面へ出す姿勢の、足の骨の高さから見つける。
			//! 足音を、見えている足の運びに合わせて鳴らすのに使う（PlayerFootsteps・EnemyFootsteps）。
			//! @return 足が床に着いた回数（両足の合計。生成してからの通算）。足の骨が無ければ増えない
			std::uint32_t GetFootContactCount() const noexcept { return m_footContactCount; }
			//! 足が床に着いた瞬間を見つけられるかを返す。
			//! @retval true  両足の骨がある
			//! @retval false どちらかの足の骨が無い
			bool TracksFootContacts() const noexcept { return m_feet[0].Bone >= 0 && m_feet[1].Bone >= 0; }
			//  全身のモーションの再生の速さを返す（自己検証用）。
			//! @return 再生の速さ（負なら逆再生。伏せたまま足から下がる間など）。Animatorが無ければ0
			float GetPlaybackSpeed() const noexcept;
			//! カバーで落ち着いた姿勢の見た目の体が、Transformの位置から前・後ろへどこまで出ているか（ワールド単位）。
			//! @detail 前・後ろは、Transformの向き（壁に沿って進む向き）で見る。
			struct CoverExtent {
				float Front = 0.0f;	//!< 前へ出ている長さ
				float Back = 0.0f;	//!< 後ろへ出ている長さ
			};
			//  カバーで落ち着いた姿勢（止まっていて構えていない）の見た目の体の、前後の広がりを返す。
			//! @param [in] wallOnRight 壁が体の右にあるか
			//! @param [in] crouching   低い物陰でしゃがんでいるか
			//! @return 前後の広がり
			CoverExtent GetCoverExtent(bool wallOnRight, bool crouching) const noexcept;
			//! 伏せた待機の姿勢の、体の向き（Transformの+Z）の前（手・頭）と後ろ（つま先）への長さを返す。
			//! @detail 組み立てる時にPlayerController::SetProneBodyExtentsへ渡す。
			//! @param [out] outExtent 前後への長さ（ワールド単位）
			//! @retval true  長さを返した
			//! @retval false 伏せた待機・這い進むモーションが無い
			bool GetProneExtent(CoverExtent& outExtent) const noexcept {
				outExtent = m_proneExtent;
				return m_hasProneExtent;
			}
			//! 直前のLateUpdateで、伏せた体を前後へずらしていた量を返す（自己検証用）。
			//! @return ずらしていた量（ワールド単位。前が正）
			float GetProneShift() const noexcept { return m_proneShift; }
			//! 直前のLateUpdateで、見た目の体をTransformの向きから回していた角度を返す。
			//! @detail 自己検証が、カバーで向きを変える間も体が壁の外を向いている事・向きが飛ばない事を確かめる。
			//! @return 回していた角度（ラジアン。+Xへ回すと正）。背中を壁に付けていない時は0
			float GetCoverYaw() const noexcept { return m_coverYaw; }

			//! 体の当たり判定の半径を渡す。組み立てる時に渡す。
			//! @detail カバーで背中を壁に付ける時、見た目の体をこの円の縁（壁に付く所）まで寄せる。渡さなければ寄せない。
			//! @param [in] radius 体の当たり判定の半径（ワールド単位）
			void SetBodyRadius(float radius) noexcept { m_bodyRadius = radius; }

			//! 銃のモデルを、モデルの単位での大きさにする行列を渡す。組み立てる時に渡す。
			//! @param [in] shape 銃のモデルを、モデルの単位での大きさにする行列（拡大率）
			void SetWeaponShape(const Engine::Matrix4x4& shape) noexcept { m_weaponShape = shape; }
			//! 銃の持ち方の初期値を渡す。組み立てる時に渡す。
			//! @param [in] offset 右手の骨から見たグリップの位置
			//! @param [in] euler  右手の骨から見た向き（ラジアンで、x：縦、y：横、z：ひねり）
			void SetWeaponGrip(const Engine::Vector3& offset, const Engine::Vector3& euler) noexcept {
				m_tuning.WeaponOffset = offset;
				m_tuning.WeaponEuler = euler;
			}
			//! 銃をいつも手に持つかを設定する。
			//! @param [in] alwaysHeld falseなら、構えている間だけ出す（Playerの麻酔銃）。trueなら、姿が見えている間ずっと持つ（Enemyのライフル）
			void SetWeaponAlwaysHeld(bool alwaysHeld) noexcept { m_isWeaponAlwaysHeld = alwaysHeld; }
			//! 左手を銃へ添える位置の初期値を渡す。組み立てる時に渡す。
			//! @detail 渡さなければ、左手は添えない（モーションのまま）。
			//! 銃は右手の骨に付いているので、左手はモーションのままだと銃に合わない。左腕を曲げて、手のひらをこの点へ届かせる（Animator::ReachWithLimb）。
			//! @param [in] gunPoint   左の手のひらを当てる銃の上の点（銃のモデルの座標。銃口が+X、上が+Y）
			//! @param [in] palmOffset 左手の骨から見た手のひらの中心（人型のモデルの単位）
			void SetWeaponSupport(const Engine::Vector3& gunPoint, const Engine::Vector3& palmOffset) noexcept {
				m_tuning.SupportGunPoint = gunPoint;
				m_tuning.SupportPalmOffset = palmOffset;
				m_hasWeaponSupport = true;
			}

			//! 型名「CharacterFigure」を返す。
			//! @return "CharacterFigure"
			const char* GetTypeName() const noexcept override { return "CharacterFigure"; }
			//  混ぜる秒数・カバーで体を回す秒数・銃の持ち方などを、Player・Enemyそれぞれの調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;
			//  エディタが値を変えた・モーションを確かめている時に、時間を進めずに姿勢と手に持つ物を作り直す。
			void OnEditorValuesChanged() override;

		private:
			//! そのフレームに、どのモーションを再生するかを決めるための、Player・Enemyの状態。
			struct MotionTargets {
				bool IsMoving = false;		//!< 歩いている（動こうとしている）
				bool IsRunning = false;		//!< 走っている
				bool IsCrouching = false;	//!< しゃがんでいる
				bool IsProne = false;		//!< 伏せている
				bool IsSleeping = false;	//!< 眠っている（Enemy）
				bool IsDown = false;	//!< 体力が尽きて倒れた
				//! 伏せる・起きる途中なら、その移り変わりのモーション（無ければnullptr）。
				const Clip* TransitionClip = nullptr;
				float TransitionSeconds = 0.0f;	//!< 伏せる・起きる移り変わりにかける秒数
				int TransitionKind = 0;			//!< 伏せる・起きる移り変わりの種類（0は無し）
				bool IsInCover = false;	//!< カバー中で、構えていない
				float Aim = 0.0f;			//!< 構えの度合いの目標（0か1）
				float IntendedSpeed = 0.0f;	//!< 入力どおりに進めた時の速さ（Player）
				bool IsCrawlingBackward = false;	//!< 伏せたまま足から下がっている（這う動きを逆に再生する）
				//! 体から見た、動こうとしている向き（モデルの座標。長さ1。入力が無ければゼロ）。構えたまま歩くモーションを選ぶのに使う。
				Engine::Vector3 MoveDirection = Engine::Vector3::Zero;
				float WallSide = 0.0f;	//!< 壁が体の右（+1）か左（-1）か。向きを変える途中は間の値
			};

			//  Player・Enemyの状態を読んで、そのフレームのモーションの目標を作る。
			//! @param [in] horizontalSpeed 押し戻し後に実際に動いた水平の速さ（ワールド単位/秒）
			//! @return モーションの目標
			MotionTargets ReadTargets(float horizontalSpeed) const noexcept;
			//! 構えたまま歩く時に混ぜる2本のモーション。
			//! @detail Firstを全身に、Secondをその上にSecondWeightで重ねる（Secondは無い事もある）。合うモーションが無ければ、Firstがnullptr。
			struct AimWalk {
				const Clip* First = nullptr;	//!< 全身に再生する1本目
				const Clip* Second = nullptr;	//!< 1本目の上に重ねる2本目（無い事もある）
				float SecondWeight = 0.0f;		//!< 2本目を重ねる重み（0〜1）
			};
			//  体から見た動く向きに合う、構えたまま歩くモーションを選ぶ。
			//! @param [in] direction 体から見た動く向き（モデルの座標。長さ1）
			//! @return 混ぜる2本のモーション。合う物が無ければFirstがnullptr
			AimWalk SelectAimWalk(const Engine::Vector3& direction) const noexcept;
			//  状態に合った全身のモーションを選ぶ（無い物は代用する）。
			//! @param [in]  targets         モーションの目標
			//! @param [in]  aimWalk         構えたまま歩く時に使うモーション（SelectAimWalk）
			//! @param [out] outIsLocomotion 歩き・走りのように進むモーションを選んだか
			//! @param [out] outIsCoverPose  背中を壁に付けた姿勢のモーションを選んだか（体を壁と反対へ向ける）
			//! @param [out] outIsAimPose    全身の構えのモーションを選んだか（その間は上半身の構えを重ねない）
			//! @return 選んだモーション（m_clipsの中を指す）
			const Clip& SelectBaseClip(
				const MotionTargets& targets, const AimWalk& aimWalk,
				bool& outIsLocomotion, bool& outIsCoverPose, bool& outIsAimPose) const noexcept;
			//  カバーで止まっている時の、背中を壁に付けた姿勢のモーションを返す。
			//! @param [in] crouching   低い物陰でしゃがんでいるか
			//! @param [in] wallOnRight 壁が体の右にあるか
			//! @return 背中を壁に付けた姿勢のモーション。無ければ空
			const Clip& SelectCoverClip(bool crouching, bool wallOnRight) const noexcept;
			//  Enemyがその場で大きく向きを変えている間の、足を踏み替えて回るモーションと、その再生位置を返す。
			//! @param [in]  targets モーションの目標
			//! @param [out] outTime 再生位置（秒）
			//! @return 足を踏み替えて回るモーション。使わない時はnullptr
			const Clip* SelectTurnClip(const MotionTargets& targets, float& outTime) noexcept;
			//  クリップが足を滑らせずに進む速さを返す。
			//! @param [in] clip 調べるクリップ
			//! @return 進む速さ（ワールド単位/秒、等倍で再生した時）。進まないクリップは0
			float GetNaturalSpeed(const Clip& clip) const noexcept;
			//  体と手に持つ銃を、出すか消すかを決める。
			void ApplyVisibility();
			//  頭の上の高さを残し、銃を右手の骨に付けて、左手を銃へ添える。
			void UpdateAttachments();
			//  Enemyの頭の向きを、上半身・首・頭へ配分して、上向きの軸まわりに回す。
			void ApplyLookYaw();
			//  Playerが構えている間、視点の上下に合わせて、背骨3本を体の横の軸まわりに曲げる。
			void ApplyAimPitch();
			//  見た目の体をTransformの向きから回す角度と、壁へ寄せる向きを、1フレームぶん進める。
			//! @param [in] isCoverPose 背中を壁に付けた姿勢のモーションを再生しているか
			//! @param [in] turnSeconds 体を回す秒数（0より大きい値）
			//! @param [in] deltaTime   前のフレームからの秒数
			void UpdateCoverYaw(bool isCoverPose, float turnSeconds, float deltaTime);
			//  今の重ねる度合い・体の向きから、モデルの追加行列とレイヤーの重みを決める。
			void ApplyBlendState();
			//  エディタが、構えのモーションを確かめているかを返す。
			//! @retval true  確かめている（その間は麻酔銃を手に出す）
			//! @retval false 確かめていない
			bool IsPreviewingAim() const noexcept;
			//  止まっている姿勢・伏せた姿勢の、体の前後の広がりを測る。
			void MeasureCoverExtents();
			//  進むクリップで、左足が右足より進む向きへ一番出る時刻を測って覚える。
			//! @param [in] clip 測るクリップ。進まないクリップ・足の骨が無い時は覚えない
			void MeasureStridePhase(const Clip& clip);
			//  そのフレームの姿勢の足の高さから、足が床に着いた瞬間を見つけて数える。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateFootContacts(float deltaTime);
			//  覚えた、左足が一番前へ出る時刻を返す。
			//! @param [in]  clip     調べるクリップ
			//! @param [out] outPhase 左足が一番前へ出る時刻（再生位置の割合 0〜1）
			//! @retval true  覚えていた
			//! @retval false 覚えていない
			bool FindStridePhase(const Clip& clip, float& outPhase) const noexcept;
			//  見た目だけに掛ける、モデルの追加行列を作る。
			//! @return 縮尺・向き・壁や前後への寄せを合わせた行列
			Engine::Matrix4x4 MakeModelOffset() const noexcept;

			Engine::Component::SkinnedModelRenderer* m_model = nullptr;	//!< 人型のモデルの描画。同じGameObjectが所有する。
			Engine::Component::Animator* m_animator = nullptr;			//!< 骨を動かすAnimator。同じGameObjectが所有する。
			Engine::Component::ModelRenderer* m_weapon = nullptr;		//!< 手に持つ銃の描画。同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;		//!< 位置と向き。同じGameObjectが所有する。
			const PlayerController* m_player = nullptr;					//!< 動きを決める元（Player）。所有権は持たない。
			const EnemyController* m_enemy = nullptr;					//!< 動きを決める元（Enemy）。所有権は持たない。
			const PlayerHealth* m_health = nullptr;						//!< Playerの体力。所有権は持たない。
			const EnemyGun* m_gun = nullptr;							//!< Enemyの銃。同じGameObjectが所有する。
			Clips m_clips;				//!< 状態ごとのモーション
			Tuning m_tuning;			//!< 調整値
			float m_height = 90.0f;		//!< 立って待機している時の見た目の背丈（ワールド単位）
			float m_scale = 1.0f;			//!< モデルの単位 → ワールド単位
			int m_headTopBone = -1;			//!< 頭の上の骨（無ければ頭の骨）
			int m_rightHandBone = -1;		//!< 銃を付ける右手の骨
			//! 左手を銃へ添えるために曲げる、左腕の骨（上腕）。
			int m_leftArmBone = -1;
			int m_leftForeArmBone = -1;		//!< 左手を銃へ添えるために曲げる、左腕の骨（前腕）
			int m_leftHandBone = -1;		//!< 左手を銃へ添えるために曲げる、左腕の骨（手）
			//! Enemyの頭の向きを配分して回す骨の数（背骨3本・首・頭）。
			static constexpr int LookBoneCount = 5;
			//! Enemyの頭の向きを配分して回す骨（背骨3本・首・頭。根の側から順）。
			//! @detail Playerの構えの上下も、このうち背骨3本を曲げる。
			int m_lookBones[LookBoneCount] = { -1, -1, -1, -1, -1 };
			//! 足が床に着いた瞬間を見つけるための、片足ぶんの状態。
			struct FootState {
				int Bone = -1;				//!< 足首の骨
				int ToeBone = -1;			//!< つま先の骨（無ければ足首だけで見る）
				float RestHeight = 0.0f;	//!< 立って待機している時の、足首の高さ（モデルの単位）
				float ToeRestHeight = 0.0f;	//!< 同じく、つま先の高さ
				Engine::Vector3 PreviousPosition = Engine::Vector3::Zero;	//!< 1フレーム前の足首の位置（モデルの座標）
				bool HasPrevious = false;	//!< PreviousPositionが使えるか
				bool IsDown = true;			//!< 床に着いているとみなしているか
			};
			FootState m_feet[2];			//!< 左・右
			std::uint32_t m_footContactCount = 0;	//!< 足が床に着いた回数（両足の合計）
			//! 再生中の進むモーションが進む向き（モデルの座標。長さ1。逆再生の間は反対）。進まないモーションはゼロ。
			Engine::Vector3 m_motionTravelModel = Engine::Vector3::Zero;
			int m_aimBlendLayer = -1;		//!< 構えたまま歩く時、2本目のモーションを全身に重ねるレイヤー
			int m_upperLayer = -1;			//!< 上半身に構えを重ねるレイヤー
			//! 直前のフレームの、伏せる・起きる移り変わりの種類（0は無し）。変わった時に、移り変わりのモーションを頭から再生する。
			int m_lastTransitionKind = 0;

			//! 構えを重ねる度合い（0〜1）。目標へ一定の速さで近づけて、切り替えを滑らかにする。
			float m_aim = 0.0f;
			//! 上半身の構えのレイヤーの重み。全身の構えのモーションを使う間は0へ、使わない間は構えの度合いへ近づける。
			float m_upperWeight = 0.0f;
			//! 上半身の構えと違う全身の構えのモーションを使い始めてからの秒数。全身のモーションが移り終わってから、上半身の構えを抜く。
			float m_aimPoseElapsed = 0.0f;
			//! 構えたまま歩く時の、2本目のモーションの重み。使わなくなったら、ふだんの混ぜる秒数で0へ近づける。
			float m_aimBlendWeight = 0.0f;
			//! 構えたまま歩く向き（体から見た、モデルの座標での向きの角度。ラジアン）。
			//! @detail 入力の向きへ、ふだんの混ぜる秒数で寄せる（向きを急に変えても、混ぜる2本と重みが跳ばない）。
			//! 止まると持たず、次に歩き出した時は入力の向きから始める。
			float m_aimMoveAngle = 0.0f;
			bool m_hasAimMoveAngle = false;	//!< m_aimMoveAngleが使えるか
			//! 見た目の体をTransformの向きから回している角度（ラジアン）。背中を壁に付ける時に、壁と反対を向ける。
			//! @detail 「背中を付けている度合い × Transformの向きから壁の外向きまでの角度」で毎フレーム決める。
			float m_coverYaw = 0.0f;
			//! 背中を壁に付けている度合い（0＝Transformの向きのまま歩く、1＝背中を付けて壁の外を向く）。
			//! @detail ばねで引くように移すので、止まる・歩き出すを続けて行き来しても、体の回り方がつながる。
			float m_coverPose = 0.0f;
			float m_coverPoseVelocity = 0.0f;	//!< 背中を壁に付けている度合いの変わる速さ
			//! 壁の外向きのヨー（ワールド）。
			//! @detail 壁の向きが急に変わった時（角を回り込んだ瞬間）に体が飛ばないよう、実際の向きへ一定の速さで寄せる。
			//! 背中を付けていない間（度合いが0）は持たず、次に付ける時に実際の向きから始める。
			float m_coverOutYaw = 0.0f;
			bool m_hasCoverOutYaw = false;	//!< m_coverOutYawが使えるか
			//! Transformから見た、壁のある向き（長さ1）。見た目の体を壁へ寄せる向きに使う。
			Engine::Vector3 m_coverWallDirection = Engine::Vector3::Zero;
			//! 背中を壁に付けた時に、見た目の体を壁の方へ寄せている距離（ワールド単位）。
			float m_coverWallShift = 0.0f;
			//! 直前のフレームで、カバー中（構えていない）だったか。カバーを出たフレームのモーションの切り替えも、カバーの秒数で混ぜる。
			bool m_wasInCover = false;
			//! 直前のフレームで、しゃがんで構えていたか。続けてしゃがんで構えている間の、止まる・歩き出す切り替えを見分ける。
			bool m_wasCrouchAiming = false;
			//! 足を踏み替えて回るモーションを再生している向き（左-1・右+1。再生していなければ0）。
			//! @detail 回り始めに角度が大きければ始め、その向き替えが終わるまで続ける（途中で残りが減っても切り替えない）。
			float m_turnClipSide = 0.0f;
			bool m_wasCrouching = false;	//!< 直前のフレームでしゃがんでいたか
			bool m_wasProne = false;		//!< 直前のフレームで伏せていたか
			//! 直前のフレームで倒れていたか。倒れたフレームに、倒れるモーションを頭から再生する。
			bool m_wasDown = false;
			float m_crouchBlendRemaining = 0.0f;	//!< しゃがむ・立つ秒数で混ぜる残りの秒数
			//! 再生している、立つ・しゃがむつなぎのモーション（m_clipsの中を指す。再生していなければnullptr）。
			const Clip* m_postureChangeClip = nullptr;
			float m_postureChangeRemaining = 0.0f;	//!< 立つ・しゃがむつなぎのモーションを再生し終えるまでの秒数
			float m_bodyRadius = 0.0f;		//!< 体の当たり判定の半径（ワールド単位。0なら壁へ寄せない）
			float m_smoothedSpeed = 0.0f;	//!< 再生の速さを決める、均した速さ
			Engine::Matrix4x4 m_weaponShape = Engine::Matrix4x4::Identity;	//!< 銃のモデルを、モデルの単位での大きさにする行列
			bool m_isWeaponAlwaysHeld = false;	//!< 銃をいつも手に持つか（falseなら構えている間だけ）
			bool m_hasWeaponSupport = false;	//!< 左手を銃へ添える位置を渡されたか
			//! 左手を銃へ添える度合い（0〜1）。銃を持っている間は1へ、持っていない間は0へ、一定の速さで近づける。
			float m_support = 0.0f;
			//! 直前に測った、左の手のひらと、銃の上の添える点の間の距離（ワールドの長さ）。添えていない間は負。
			float m_weaponSupportGap = -1.0f;
			//! 直前に決めた、銃口の向き（Transformから見た向き。長さ1）。
			Engine::Vector3 m_weaponLocalDirection = Engine::Vector3::Zero;
			Engine::Vector3 m_weaponMuzzle = Engine::Vector3::Zero;		//!< 銃口の位置（銃のモデルの座標）
			Engine::Vector3 m_weaponLocalMuzzle = Engine::Vector3::Zero;	//!< 直前に決めた銃口の位置（Transformから見た位置）
			bool m_hasWeaponMuzzle = false;	//!< 銃口の位置を渡されたか
			//! 直前のフレームで弾倉を替えていたか（替え始めたフレームに、替えるモーションを頭から再生する）。
			bool m_wasReloading = false;
			float m_wakeBlendRemaining = 0.0f;	//!< 眠りから起きた後、ゆっくり混ぜる残りの秒数
			Engine::Vector3 m_previousPosition = Engine::Vector3::Zero;	//!< 前のLateUpdateでの位置
			bool m_hasPreviousPosition = false;	//!< m_previousPositionが使えるか
			bool m_isVisible = true;		//!< 体を出しているか
			bool m_isSleeping = false;		//!< 眠っている見た目にしているか（体を暗くしている）
			float m_headTopHeight = 0.0f;	//!< 直前のLateUpdateでの、頭の上の高さ（ワールド単位）
			float m_motionGroundSpeed = 0.0f;	//!< 直前のLateUpdateで、全身のモーションが足を滑らせずに進む速さ
			Engine::Vector3 m_motionGroundDirection = Engine::Vector3::Zero;	//!< 直前のLateUpdateで、全身のモーションが進む向き（ワールド）
			//! 待機の姿勢の広がり。背中を付けるモーションが無い時のカバーの広がりに使う。
			CoverExtent m_standExtent;
			CoverExtent m_crouchExtent;		//!< しゃがみ待機の姿勢の広がり。使い方はm_standExtentと同じ
			//! 背中を壁に付けて立った姿勢の、進む向きの前後の広がり。モーションが無ければ使わない。
			CoverExtent m_coverStandExtent;
			CoverExtent m_coverCrouchExtent;	//!< 背中を壁に付けてしゃがんだ姿勢の、進む向きの前後の広がり
			bool m_hasCoverStandExtent = false;		//!< m_coverStandExtentを測ったか
			bool m_hasCoverCrouchExtent = false;	//!< m_coverCrouchExtentを測ったか
			//! 背中を壁に付けて立った姿勢で、体の一番後ろ（壁の側）がTransformの位置からどこまで出ているか。
			float m_coverStandBackDepth = 0.0f;
			float m_coverCrouchBackDepth = 0.0f;	//!< 同じく、しゃがんだ姿勢で
			CoverExtent m_proneExtent;		//!< 伏せた待機・這う動きの体の前後の長さ（ワールド単位）
			bool m_hasProneExtent = false;	//!< m_proneExtentを測ったか
			//! 進むクリップごとの、左足が一番前へ出る時刻（再生位置の割合）。
			//! @detail 進むクリップの間を切り替える時に、出ている足の左右をそろえる。
			std::vector<std::pair<const Engine::Resource::AnimationClipResource*, float>> m_stridePhases;
			float m_proneShift = 0.0f;	//!< 見た目の体を前後へずらしている量（ワールド単位。前が正）
		};
	} // namespace Component
} // namespace Game
