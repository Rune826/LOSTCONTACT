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

		// プレイヤーと警備兵の見た目（企画書「見た目（初版の値）」）。骨で動かす人型のモデルに、状態に合ったモーションを再生させる。
		// どのモーションを再生するかは、プレイヤー・警備兵の状態と、実際に動いた速さから毎フレーム決める。
		// 歩き・走りは、モーションが自然に進む速さと実際の速さの比で再生の速さを決めるので、足が床を滑らない。
		// 警備兵がその場で大きく向きを変える間は、足を踏み替えて回るモーションを、体が回った角度に合う位置で再生する（同じく足が滑らない）。
		// モーションの切り替えは約0.1秒で混ぜる。Transform・Collider・カメラは変えない（見た目だけ）。
		// 押し戻し後の位置で決めるためLateUpdateで動く。骨の位置（頭の高さ・右手）を読むので、Animatorより後に追加する
		// （モーションの切り替えが1フレーム遅れるだけで、手に持つ物は手とずれない）。
		class CharacterFigure final : public Engine::Component::Component {
		public:
			using Clip = std::shared_ptr<Engine::Resource::AnimationClipResource>;

			// 状態ごとのモーション。Idleは必須。ほかは無ければ近いモーションで代用する
			// （走り→歩き→待機、しゃがみ歩き→しゃがみ待機→待機、構え→腕はそのまま、眠り→待機のまま体を暗くする、
			//   カバーで止まった姿勢・横歩き→進む向きを向いて立つ・歩く）。
			struct Clips {
				Clip Idle;
				Clip Walk;
				Clip Run;
				Clip CrouchIdle;
				Clip CrouchWalk;
				Clip Aim;	// 上半身だけに重ねる（全身の構えのモーションが無い姿勢・警備兵で使う）
				// 構えたまま止まっている（立ち・しゃがみ）時の、全身の構えのモーション。無ければ、待機の脚に上半身の構えを重ねる。
				Clip AimIdle;
				Clip AimCrouchIdle;
				// 構えたまま歩く時の、全身のモーション（前・後ろ・左・右へ歩く。体は構えた向きのまま）。
				// 動く向きの両側にある2本を、混ぜた姿勢の進む向きが動く向きに合う割合で混ぜる。近い物が無ければ、歩きの脚に上半身の構えを重ねる。
				Clip AimWalkForward;
				Clip AimWalkBackward;
				Clip AimStrafeLeft;
				Clip AimStrafeRight;
				Clip Sleep;
				// カバーで止まっている時の、背中を壁に付けた姿勢（高い壁で立った姿勢と、低い物陰でしゃがんだ姿勢）。
				// Left・Rightは顔を向ける（覗く）向き。壁が体の右にある時はRight、左にある時はLeftを使う。
				Clip CoverStandLeft;
				Clip CoverStandRight;
				Clip CoverCrouchLeft;
				Clip CoverCrouchRight;
				// 高い壁のカバーで、背中を壁に付けたまま横歩きする（Left・Rightは体から見て進む向き）。壁が体の右にある時はRight。
				Clip CoverSneakLeft;
				Clip CoverSneakRight;
				// 匍匐（伏せた待機・這い進む）と、伏せる・起きる移り変わり（しゃがみ→伏せる、伏せた所→しゃがみ、伏せた所→立つ）。
				// 待機・這い進むが無ければしゃがみ待機・しゃがみ歩きで代用し、移り変わりが無ければ行き先の姿勢へ混ぜるだけにする。
				Clip ProneIdle;
				Clip ProneForward;
				Clip CrouchToProne;
				Clip ProneToCrouch;
				Clip ProneToStand;
				// 止まったまま立つ・しゃがむ時のつなぎ（立ち→しゃがみ、しゃがみ→立ち）。無ければ、行き先の姿勢へ混ぜるだけにする。
				Clip StandToCrouch;
				Clip CrouchToStand;
				// 警備兵が、その場で左・右へ足を踏み替えて向きを変える（旋回）。腰の回りは取り込みで取り除いてある（GetRootTurn）。
				// 無ければ、待機のまま体を回す。
				Clip TurnLeft;
				Clip TurnRight;
				// 体力が尽きて倒れる（プレイヤー）。1回だけ再生して、倒れた姿勢で止まる。無ければ、伏せた待機で代用する。
				Clip Death;
				// 警備兵が撃つ間（反動）と、弾倉を替える間に、構えの代わりに上半身へ重ねる。無ければ、構えのまま。
				Clip Fire;
				Clip Reload;
			};

			// 調整値。ここの初期値の上から、保存データ（Assets/Prefabs/Prefabs.json）の値を読み込む。
			// シーンエディタのインスペクターから変えられる（Reflect）。
			struct Tuning {
				// 企画書「見た目（初版の値）」：約0.1秒で滑らかに混ぜる。
				float BlendSeconds = 0.1f;
				// カバー中（構えていない時）に、全身のモーションを混ぜる秒数。背中を付けた姿勢・壁に沿った歩き・反対向きの姿勢の間を移る時に使う。
				// 向きを変えるたびに姿勢が替わるので、ふだんより長くして、ゆっくり移す。
				float CoverBlendSeconds = 0.25f;
				// しゃがんで構えたまま、止まった構え（片膝を突く）と歩く（しゃがみ歩きに上半身の構え）の間を移る時に、全身のモーションと上半身の構えを混ぜる秒数。
				// 片膝を突く姿勢と歩く姿勢は大きく違うので、ふだんの秒数では急に見える。
				float CrouchAimMoveBlendSeconds = 0.25f;
				// 右手の骨から見た、手に持つ銃（グリップの中心）の位置（モデルの単位）と向き（ラジアン）。
				// 銃ごとの初期値は、組み立てる時にSetWeaponGripで渡す（プレイヤーの麻酔銃と、警備兵のライフルで違う）。
				Engine::Vector3 WeaponOffset = Engine::Vector3(0.0f, 14.0f, 4.0f);
				Engine::Vector3 WeaponEuler = Engine::Vector3::Zero;
				// 左手を銃へ添える位置：左の手のひらを当てる銃の上の点（銃のモデルの座標）と、左手の骨から見た手のひらの中心（モデルの単位）。
				Engine::Vector3 SupportGunPoint = Engine::Vector3::Zero;
				Engine::Vector3 SupportPalmOffset = Engine::Vector3(0.0f, 8.0f, 0.0f);
				// 背中を壁に付ける・壁から離して歩き出す時に、体の向きを90°回すのにかける秒数（だいたい回り終えるまで。始めと終わりは緩やか）。
				float CoverTurnSeconds = 0.2f;
				// 再生の速さを決める速さは、1フレームごとの揺れを均す（この秒数でほぼ追いつく）。
				float SpeedSmoothingSeconds = 0.08f;
				// 警備兵が、その場でこれ以上（ラジアン）向きを変える時だけ、足を踏み替えて回るモーションを再生する。
				// 小さな向き替えは、頭と上半身の先行だけで済ませる（待機のまま体を回す）。
				float TurnClipMinAngle = Engine::PI * 45.0f / 180.0f;
				// 倒れるモーションの再生の速さ（1で元の速さ。元は、よろけてから約3秒で床に倒れる）。
				float DeathSpeed = 1.3f;
				// プレイヤーが構えている間、視点の上下に合わせて上半身（背骨）を前後へ曲げる割合（1で視点と同じ角度。0で曲げない）と、
				// 曲げる角度の上限（ラジアン）。カメラは上下に大きく動くが、背骨をそこまで曲げると不自然なので、上限で止める。
				float AimPitchScale = 1.0f;
				float AimPitchLimit = Engine::PI * 60.0f / 180.0f;
			};

			// modelとanimatorは同じGameObjectが所有する（animatorはmodelの後に追加済みであること）。
			// weaponは右手に持つ銃（プレイヤーは構えた時だけ出す麻酔銃、警備兵はいつも持つライフル）。なければnullptr。
			// heightは、立って待機している時の見た目の背丈（ワールド単位）。
			CharacterFigure(
				Engine::Component::SkinnedModelRenderer* model,
				Engine::Component::Animator* animator,
				Engine::Component::ModelRenderer* weapon,
				Clips clips,
				float height) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 動きを決める元。どちらか片方を渡す。Sceneが所有し、このComponentより長く生存させる。
			void SetPlayerSource(const PlayerController* player) noexcept { m_player = player; }
			void SetEnemySource(const EnemyController* enemy) noexcept { m_enemy = enemy; }
			// プレイヤーの体力。倒れた後（PlayerHealth::IsDown）は、倒れるモーションを再生する。渡さなければ、倒れる見た目は出さない。
			void SetHealthSource(const PlayerHealth* health) noexcept { m_health = health; }
			// 警備兵の銃。撃っている間・弾倉を替えている間の上半身のモーションを決めるのに読む。渡さなければ、構えだけ。
			void SetEnemyGun(const EnemyGun* gun) noexcept { m_gun = gun; }

			// 体（と麻酔銃）を出す・消す（隠れ場所に入った時など）。
			void SetVisible(bool visible) noexcept;
			bool IsVisible() const noexcept { return m_isVisible; }

			// 手に持つ銃が、今見えているか（プレイヤーは構えている間だけ、警備兵は起きている間）。
			bool IsWeaponShown() const noexcept;
			// 直前のLateUpdateでの、銃口が向いている向き（ワールド。長さ1）。銃を持たない・まだ決まっていない時はゼロ。
			// 自己検証が、構えた銃が前を向いている事を確かめる（モーションや持ち方の値を変えた時に、向きが狂っていないか）。
			Engine::Vector3 GetWeaponDirection() const noexcept;
			// 銃口の位置（銃のモデルの座標。銃口が+X）を渡す。組み立てる時に渡す。
			void SetWeaponMuzzle(const Engine::Vector3& point) noexcept {
				m_weaponMuzzle = point;
				m_hasWeaponMuzzle = true;
			}
			// 直前のLateUpdateでの、銃口の位置（ワールド）。銃を手に持っていない・銃口の位置を渡されていない時はfalse。
			bool GetWeaponMuzzlePosition(Engine::Vector3& outPosition) const noexcept;
			// 直前のLateUpdateで、左の手のひらが、銃の上の添える点からどれだけ離れていたか（ワールドの長さ）。左手を添えていない間は負。
			// 自己検証が、左手が銃へ届いている事を確かめる（銃・モーション・持ち方の値を変えた時に、手が銃から離れていないか）。
			float GetWeaponSupportGap() const noexcept { return m_weaponSupportGap; }
			// 人型のモデルと、手に持つ銃の描画（同じGameObjectが所有する）。銃を読めなかった時はnullptr。
			// 主人公だけを照らす補助光（PlayerFillLight）を、体と銃の両方へ当てるのに使う。
			Engine::Component::SkinnedModelRenderer* GetModelRenderer() const noexcept { return m_model; }
			Engine::Component::ModelRenderer* GetWeaponRenderer() const noexcept { return m_weapon; }

			// 構えた上半身が視点の上下に付いて行ける、視点の上下の角度の上限（ラジアン、0以上）。曲げる上限÷合わせる割合。
			// 上半身を曲げない（プレイヤーでない・合わせる割合が0）なら負（止めない）。PlayerCameraが、構え中の視点の上下をここで止める
			// （企画書「麻酔銃（初版の値）」の「上下」）。
			float GetAimViewPitchLimit() const noexcept;

			// 直前のLateUpdateでの、頭の上の高さ（Transformの位置から、ワールド単位）。
			float GetHeadTopHeight() const noexcept { return m_headTopHeight; }
			// 直前のLateUpdateで再生していた全身のモーションが、足を滑らせずに進む速さ（ワールド単位/秒）。
			// 進まないモーション（待機など）は0。自己検証が、実際の速さと合っているかを確かめる。
			float GetMotionGroundSpeed() const noexcept { return m_motionGroundSpeed; }
			// 直前のLateUpdateで再生していた全身のモーション（構えて歩く間は混ぜた2本）が、足を滑らせずに進む向き（ワールド。長さ1）。
			// 進まないモーションはゼロ。自己検証が、実際に動いた向きと合っているかを確かめる（横・後ろへ歩く、壁に背を付けて横歩きする）。
			const Engine::Vector3& GetMotionGroundDirection() const noexcept { return m_motionGroundDirection; }
			// 足が床に着いた回数（両足の合計。生成してからの通算）。そのフレームに画面へ出す姿勢の、足の骨の高さから見つける。
			// 足音を、見えている足の運びに合わせて鳴らすのに使う（PlayerFootsteps）。足の骨が無ければ増えない。
			std::uint32_t GetFootContactCount() const noexcept { return m_footContactCount; }
			// 足が床に着いた瞬間を見つけられるか（両足の骨があるか）。
			bool TracksFootContacts() const noexcept { return m_feet[0].Bone >= 0 && m_feet[1].Bone >= 0; }
			// 全身のモーションの再生の速さ（負なら逆再生。伏せたまま足から下がる間など）。自己検証用。
			float GetPlaybackSpeed() const noexcept;
			// カバーで落ち着いた姿勢（止まっていて構えていない）の見た目の体が、Transformの位置から
			// Transformの向き（壁に沿って進む向き）の前・後ろへどこまで出ているか（ワールド単位）。crouchingは低い物陰でしゃがんでいる時。
			// カバーで体が全部壁の陰に入る所を決める時に使う。姿勢が移り変わる途中の広がりは使わない（止まる位置が揺れないように）。
			struct CoverExtent {
				float Front = 0.0f;
				float Back = 0.0f;
			};
			CoverExtent GetCoverExtent(bool wallOnRight, bool crouching) const noexcept;
			// 伏せた待機の姿勢の、体の向き（Transformの+Z）の前（手・頭）と後ろ（つま先）への長さ（ワールド単位）。
			// 伏せた待機のモーションが無ければfalse。組み立てる時にPlayerController::SetProneBodyExtentsへ渡す。
			bool GetProneExtent(CoverExtent& outExtent) const noexcept {
				outExtent = m_proneExtent;
				return m_hasProneExtent;
			}
			// 直前のLateUpdateで、伏せた体を前後へずらしていた量（ワールド単位。前が正）。自己検証用。
			float GetProneShift() const noexcept { return m_proneShift; }
			// 直前のLateUpdateで、見た目の体をTransformの向きから回していた角度（ラジアン。+Xへ回すと正）。背中を壁に付けていない時は0。
			// 自己検証が、カバーで向きを変える間も体が壁の外を向いている事・向きが飛ばない事を確かめる。
			float GetCoverYaw() const noexcept { return m_coverYaw; }

			// 体の当たり判定の半径（ワールド単位）。カバーで背中を壁に付ける時、見た目の体をこの円の縁（壁に付く所）まで寄せる。
			// 渡さなければ寄せない。組み立てる時に渡す。
			void SetBodyRadius(float radius) noexcept { m_bodyRadius = radius; }

			// 銃のモデルを、モデルの単位での大きさにする行列（拡大率）。組み立てる時に渡す。
			void SetWeaponShape(const Engine::Matrix4x4& shape) noexcept { m_weaponShape = shape; }
			// 銃の持ち方の初期値（右手の骨から見たグリップの位置と、向き。向きはラジアンで、x：縦、y：横、z：ひねり）。組み立てる時に渡す。
			void SetWeaponGrip(const Engine::Vector3& offset, const Engine::Vector3& euler) noexcept {
				m_tuning.WeaponOffset = offset;
				m_tuning.WeaponEuler = euler;
			}
			// 銃をいつも手に持つか。falseなら、構えている間だけ出す（プレイヤーの麻酔銃）。trueなら、姿が見えている間ずっと持つ（警備兵のライフル）。
			void SetWeaponAlwaysHeld(bool alwaysHeld) noexcept { m_isWeaponAlwaysHeld = alwaysHeld; }
			// 左手を銃へ添える位置の初期値。gunPointは、左の手のひらを当てる銃の上の点（銃のモデルの座標。銃口が+X、上が+Y）。
			// palmOffsetは、左手の骨から見た手のひらの中心（人型のモデルの単位）。組み立てる時に渡す。渡さなければ、左手は添えない（モーションのまま）。
			// 銃は右手の骨に付いているので、左手はモーションのままだと銃に合わない。左腕を曲げて、手のひらをこの点へ届かせる（Animator::ReachWithLimb）。
			void SetWeaponSupport(const Engine::Vector3& gunPoint, const Engine::Vector3& palmOffset) noexcept {
				m_tuning.SupportGunPoint = gunPoint;
				m_tuning.SupportPalmOffset = palmOffset;
				m_hasWeaponSupport = true;
			}

			// 混ぜる秒数・カバーで体を回す秒数・麻酔銃の持ち方などを、プレイヤー・警備兵それぞれの調整値として出す。
			const char* GetTypeName() const noexcept override { return "CharacterFigure"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;
			// エディタが値を変えた・モーションを確かめている時に、時間を進めずに姿勢と手に持つ物を作り直す。
			void OnEditorValuesChanged() override;

		private:
			struct MotionTargets {
				bool IsMoving = false;
				bool IsRunning = false;
				bool IsCrouching = false;
				bool IsProne = false;
				bool IsSleeping = false;
				bool IsDown = false;	// 体力が尽きて倒れた
				// 伏せる・起きる途中なら、その移り変わりのモーション（無ければnullptr）と、かける秒数、移り変わりの種類（0は無し）。
				const Clip* TransitionClip = nullptr;
				float TransitionSeconds = 0.0f;
				int TransitionKind = 0;
				bool IsInCover = false;	// カバー中で、構えていない
				float Aim = 0.0f;
				float IntendedSpeed = 0.0f;
				bool IsCrawlingBackward = false;	// 伏せたまま足から下がっている（這う動きを逆に再生する）
				// 体から見た、動こうとしている向き（モデルの座標。長さ1。入力が無ければゼロ）。構えたまま歩くモーションを選ぶのに使う。
				Engine::Vector3 MoveDirection = Engine::Vector3::Zero;
				float WallSide = 0.0f;	// 壁が体の右（+1）か左（-1）か。向きを変える途中は間の値
			};

			MotionTargets ReadTargets(float horizontalSpeed) const noexcept;
			// 構えたまま歩く時に混ぜる2本のモーション。Firstを全身に、Secondをその上にSecondWeightで重ねる（Secondは無い事もある）。
			// 合うモーションが無ければ、Firstがnullptr。
			struct AimWalk {
				const Clip* First = nullptr;
				const Clip* Second = nullptr;
				float SecondWeight = 0.0f;
			};
			// 体から見た動く向き（モデルの座標。長さ1）に合う、構えたまま歩くモーションを選ぶ。
			// 各モーションが進む向き（取り込みで取り除いた、1周で進む向き）と比べるので、名前と中身の向きが違っても、合う物だけを使う。
			AimWalk SelectAimWalk(const Engine::Vector3& direction) const noexcept;
			// 状態に合った全身のモーションを選ぶ（無い物は代用する）。outIsLocomotionは、歩き・走りのように進むモーションか。
			// outIsCoverPoseは、背中を壁に付けた姿勢のモーションを選んだか（体を壁と反対へ向ける）。
			// aimWalkは、構えたまま歩く時に使うモーション（SelectAimWalk）。outIsAimPoseは、全身の構えのモーションを選んだか
			// （その間は上半身の構えを重ねない）。
			const Clip& SelectBaseClip(
				const MotionTargets& targets, const AimWalk& aimWalk,
				bool& outIsLocomotion, bool& outIsCoverPose, bool& outIsAimPose) const noexcept;
			// カバーで止まっている時の、背中を壁に付けた姿勢のモーション。無ければ空。
			const Clip& SelectCoverClip(bool crouching, bool wallOnRight) const noexcept;
			// 警備兵がその場で大きく向きを変えている間の、足を踏み替えて回るモーションと、その再生位置（秒）。
			// 再生位置は時間で進めず、体（Transform）が回った角度から決める（モーションの腰の回り方を逆に引く）。
			// 回り方が合計と違う時（90°の素材で180°回るなど）は、角度の比で合わせる。使わない時はnullptr。
			const Clip* SelectTurnClip(const MotionTargets& targets, float& outTime) noexcept;
			// クリップが足を滑らせずに進む速さ（ワールド単位/秒、等倍で再生した時）。進まないクリップは0。
			float GetNaturalSpeed(const Clip& clip) const noexcept;
			void ApplyVisibility();
			void UpdateAttachments();
			// 警備兵の頭の向き（EnemyController::GetLookYaw）を、上半身・首・頭へ配分して、上向きの軸まわりに回す。
			// 姿勢を作った後、手に持つ物を付ける前（UpdateAttachments）に呼ぶ。銃と左手は上半身ごと付いて来る。脚・腰は回さない。
			void ApplyLookYaw();
			// プレイヤーが構えている間、視点の上下（PlayerController::GetViewPitch）に合わせて、背骨3本を体の横の軸まわりに曲げる。
			// 構えの度合い（m_aim）を掛けるので、構え始め・やめる時はなめらかに戻る。ApplyLookYawと同じく、UpdateAttachmentsの前に呼ぶ
			// （銃と左手は上半身ごと付いて来る）。脚・腰は曲げない。
			void ApplyAimPitch();
			// 見た目の体をTransformの向きから回す角度（m_coverYaw）と、壁へ寄せる向きを、1フレームぶん進める。
			// isCoverPoseは、背中を壁に付けた姿勢のモーションを再生しているか。turnSecondsは体を回す秒数（0より大きい値）。
			void UpdateCoverYaw(bool isCoverPose, float turnSeconds, float deltaTime);
			// 今の重ねる度合い・体の向きから、モデルの追加行列とレイヤーの重みを決める。
			void ApplyBlendState();
			// エディタが、構えのモーションを確かめているか（その間は麻酔銃を手に出す）。
			bool IsPreviewingAim() const noexcept;
			// 待機・しゃがみ待機の姿勢の、体の前後の広がりを測る（Initで1回。モーションを即座に切り替えるので、再生中には呼ばない）。
			void MeasureCoverExtents();
			// 進むクリップ（歩き・走り・横歩きなど）で、左足が右足より進む向きへ一番出る時刻（再生位置の割合 0〜1）を測って覚える（Initで1回）。
			// 進まないクリップ・足の骨が無い時は覚えない。
			void MeasureStridePhase(const Clip& clip);
			// そのフレームの姿勢の足の高さから、足が床に着いた瞬間を見つけて数える（LateUpdateの最後に呼ぶ）。
			void UpdateFootContacts(float deltaTime);
			// 覚えた、左足が一番前へ出る時刻。覚えていなければfalse。
			bool FindStridePhase(const Clip& clip, float& outPhase) const noexcept;
			Engine::Matrix4x4 MakeModelOffset() const noexcept;

			Engine::Component::SkinnedModelRenderer* m_model = nullptr;	// 同じGameObjectが所有する。
			Engine::Component::Animator* m_animator = nullptr;			// 同じGameObjectが所有する。
			Engine::Component::ModelRenderer* m_weapon = nullptr;		// 同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;		// 同じGameObjectが所有する。
			const PlayerController* m_player = nullptr;					// 所有権は持たない。
			const EnemyController* m_enemy = nullptr;					// 所有権は持たない。
			const PlayerHealth* m_health = nullptr;						// 所有権は持たない。
			const EnemyGun* m_gun = nullptr;							// 同じGameObjectが所有する。
			Clips m_clips;
			Tuning m_tuning;
			float m_height = 90.0f;
			float m_scale = 1.0f;			// モデルの単位 → ワールド単位
			int m_headTopBone = -1;
			int m_rightHandBone = -1;
			// 左手を銃へ添えるために曲げる、左腕の骨（上腕・前腕・手）。
			int m_leftArmBone = -1;
			int m_leftForeArmBone = -1;
			int m_leftHandBone = -1;
			// 警備兵の頭の向きを配分して回す骨（背骨3本・首・頭。根の側から順）。プレイヤーの構えの上下も、このうち背骨3本を曲げる。
			static constexpr int LookBoneCount = 5;
			int m_lookBones[LookBoneCount] = { -1, -1, -1, -1, -1 };
			// 足が床に着いた瞬間を見つけるための、片足ぶんの状態。
			struct FootState {
				int Bone = -1;				// 足首の骨
				int ToeBone = -1;			// つま先の骨（無ければ足首だけで見る）
				float RestHeight = 0.0f;	// 立って待機している時の、足首の高さ（モデルの単位）
				float ToeRestHeight = 0.0f;	// 同じく、つま先の高さ
				Engine::Vector3 PreviousPosition = Engine::Vector3::Zero;	// 1フレーム前の足首の位置（モデルの座標）
				bool HasPrevious = false;
				bool IsDown = true;			// 床に着いているとみなしているか
			};
			FootState m_feet[2];			// 左・右
			std::uint32_t m_footContactCount = 0;
			// 再生中の進むモーションが進む向き（モデルの座標。長さ1。逆再生の間は反対）。進まないモーションはゼロ。
			Engine::Vector3 m_motionTravelModel = Engine::Vector3::Zero;
			int m_aimBlendLayer = -1;		// 構えたまま歩く時、2本目のモーションを全身に重ねるレイヤー
			int m_upperLayer = -1;			// 上半身に構えを重ねるレイヤー
			// 直前のフレームの、伏せる・起きる移り変わりの種類（0は無し）。変わった時に、移り変わりのモーションを頭から再生する。
			int m_lastTransitionKind = 0;

			// 重ねる度合い（0〜1）。目標へ一定の速さで近づけて、切り替えを滑らかにする。
			float m_aim = 0.0f;
			// 上半身の構えのレイヤーの重み。全身の構えのモーションを使う間は0へ、使わない間は構えの度合いへ近づける。
			float m_upperWeight = 0.0f;
			// 上半身の構えと違う全身の構えのモーションを使い始めてからの秒数。全身のモーションが移り終わってから、上半身の構えを抜く。
			float m_aimPoseElapsed = 0.0f;
			// 構えたまま歩く時の、2本目のモーションの重み。使わなくなったら、ふだんの混ぜる秒数で0へ近づける。
			float m_aimBlendWeight = 0.0f;
			// 構えたまま歩く向き（体から見た、モデルの座標での向きの角度。ラジアン）。入力の向きへ、ふだんの混ぜる秒数で寄せる
			// （向きを急に変えても、混ぜる2本と重みが跳ばない）。止まると持たず、次に歩き出した時は入力の向きから始める。
			float m_aimMoveAngle = 0.0f;
			bool m_hasAimMoveAngle = false;
			// 見た目の体をTransformの向きから回している角度（ラジアン）。背中を壁に付ける時に、壁と反対を向ける。
			// 「背中を付けている度合い × Transformの向きから壁の外向きまでの角度」で毎フレーム決める。
			float m_coverYaw = 0.0f;
			// 背中を壁に付けている度合い（0＝Transformの向きのまま歩く、1＝背中を付けて壁の外を向く）と、その変わる速さ。
			// ばねで引くように移すので、止まる・歩き出すを続けて行き来しても、体の回り方がつながる。
			float m_coverPose = 0.0f;
			float m_coverPoseVelocity = 0.0f;
			// 壁の外向きのヨー（ワールド）。壁の向きが急に変わった時（角を回り込んだ瞬間）に体が飛ばないよう、実際の向きへ一定の速さで寄せる。
			// 背中を付けていない間（度合いが0）は持たず、次に付ける時に実際の向きから始める。
			float m_coverOutYaw = 0.0f;
			bool m_hasCoverOutYaw = false;
			// Transformから見た、壁のある向き（長さ1）。見た目の体を壁へ寄せる向きに使う。
			Engine::Vector3 m_coverWallDirection = Engine::Vector3::Zero;
			// 背中を壁に付けた時に、見た目の体を壁の方へ寄せている距離（ワールド単位）。
			float m_coverWallShift = 0.0f;
			// 直前のフレームで、カバー中（構えていない）だったか。カバーを出たフレームのモーションの切り替えも、カバーの秒数で混ぜる。
			bool m_wasInCover = false;
			// 直前のフレームで、しゃがんで構えていたか。続けてしゃがんで構えている間の、止まる・歩き出す切り替えを見分ける。
			bool m_wasCrouchAiming = false;
			// 足を踏み替えて回るモーションを再生している向き（左-1・右+1。再生していなければ0）。
			// 回り始めに角度が大きければ始め、その向き替えが終わるまで続ける（途中で残りが減っても切り替えない）。
			float m_turnClipSide = 0.0f;
			// 直前のフレームでしゃがんでいたか・伏せていたかと、しゃがむ・立つ秒数で混ぜる残りの秒数。
			bool m_wasCrouching = false;
			bool m_wasProne = false;
			// 直前のフレームで倒れていたか。倒れたフレームに、倒れるモーションを頭から再生する。
			bool m_wasDown = false;
			float m_crouchBlendRemaining = 0.0f;
			// 再生している、立つ・しゃがむつなぎのモーション（m_clipsの中を指す。再生していなければnullptr）と、再生し終えるまでの秒数。
			const Clip* m_postureChangeClip = nullptr;
			float m_postureChangeRemaining = 0.0f;
			float m_bodyRadius = 0.0f;
			float m_smoothedSpeed = 0.0f;	// 再生の速さを決める、均した速さ
			Engine::Matrix4x4 m_weaponShape = Engine::Matrix4x4::Identity;
			bool m_isWeaponAlwaysHeld = false;
			bool m_hasWeaponSupport = false;
			// 左手を銃へ添える度合い（0〜1）。銃を持っている間は1へ、持っていない間は0へ、一定の速さで近づける。
			float m_support = 0.0f;
			// 直前に測った、左の手のひらと、銃の上の添える点の間の距離（ワールドの長さ）。添えていない間は負。
			float m_weaponSupportGap = -1.0f;
			// 直前に決めた、銃口の向き（Transformから見た向き。長さ1）。
			Engine::Vector3 m_weaponLocalDirection = Engine::Vector3::Zero;
			// 銃口の位置（銃のモデルの座標）と、直前に決めた銃口の位置（Transformから見た位置）。
			Engine::Vector3 m_weaponMuzzle = Engine::Vector3::Zero;
			Engine::Vector3 m_weaponLocalMuzzle = Engine::Vector3::Zero;
			bool m_hasWeaponMuzzle = false;
			// 直前のフレームで弾倉を替えていたか（替え始めたフレームに、替えるモーションを頭から再生する）と、
			// 眠りから起きた後、ゆっくり混ぜる残りの秒数。
			bool m_wasReloading = false;
			float m_wakeBlendRemaining = 0.0f;
			Engine::Vector3 m_previousPosition = Engine::Vector3::Zero;
			bool m_hasPreviousPosition = false;
			bool m_isVisible = true;
			bool m_isSleeping = false;
			float m_headTopHeight = 0.0f;
			float m_motionGroundSpeed = 0.0f;
			Engine::Vector3 m_motionGroundDirection = Engine::Vector3::Zero;
			// 待機・しゃがみ待機の姿勢の広がり。背中を付けるモーションが無い時のカバーの広がりに使う。
			CoverExtent m_standExtent;
			CoverExtent m_crouchExtent;
			// 背中を壁に付けた姿勢（立ち・しゃがみ）の、進む向きの前後の広がり。モーションが無ければ使わない。
			CoverExtent m_coverStandExtent;
			CoverExtent m_coverCrouchExtent;
			bool m_hasCoverStandExtent = false;
			bool m_hasCoverCrouchExtent = false;
			// 背中を壁に付けた姿勢（立ち・しゃがみ）で、体の一番後ろ（壁の側）がTransformの位置からどこまで出ているか。
			float m_coverStandBackDepth = 0.0f;
			float m_coverCrouchBackDepth = 0.0f;
			// 伏せた待機の体の前後の長さと、見た目の体を前後へずらしている量（ワールド単位。前が正）。
			CoverExtent m_proneExtent;
			bool m_hasProneExtent = false;
			// 進むクリップごとの、左足が一番前へ出る時刻（再生位置の割合）。進むクリップの間を切り替える時に、出ている足の左右をそろえる。
			std::vector<std::pair<const Engine::Resource::AnimationClipResource*, float>> m_stridePhases;
			float m_proneShift = 0.0f;
		};
	} // namespace Component
} // namespace Game
