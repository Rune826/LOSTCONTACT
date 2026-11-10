#pragma once

#include <memory>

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
		class PlayerController;

		// プレイヤーと警備兵の見た目（企画書「見た目（初版の値）」）。骨で動かす人型のモデルに、状態に合ったモーションを再生させる。
		// どのモーションを再生するかは、プレイヤー・警備兵の状態と、実際に動いた速さから毎フレーム決める。
		// 歩き・走りは、モーションが自然に進む速さと実際の速さの比で再生の速さを決めるので、足が床を滑らない。
		// モーションの切り替えは約0.1秒で混ぜる。Transform・Collider・カメラは変えない（見た目だけ）。
		// 押し戻し後の位置で決めるためLateUpdateで動く。骨の位置（頭の高さ・右手）を読むので、Animatorより後に追加する
		// （モーションの切り替えが1フレーム遅れるだけで、手に持つ物は手とずれない）。
		class CharacterFigure final : public Engine::Component::Component {
		public:
			using Clip = std::shared_ptr<Engine::Resource::AnimationClipResource>;

			// 状態ごとのモーション。Idleは必須。ほかは無ければ近いモーションで代用する
			// （走り→歩き→待機、しゃがみ歩き→しゃがみ待機→待機、構え→腕はそのまま、眠り→待機のまま体を暗くする）。
			struct Clips {
				Clip Idle;
				Clip Walk;
				Clip Run;
				Clip CrouchIdle;
				Clip CrouchWalk;
				Clip Aim;	// 上半身だけに重ねる
				Clip Sleep;
			};

			// 調整値。ここの初期値の上から、保存データ（Assets/Prefabs/Prefabs.json）の値を読み込む。
			// シーンエディタのインスペクターから変えられる（Reflect）。
			struct Tuning {
				// 企画書「見た目（初版の値）」：約0.1秒で滑らかに混ぜる。
				float BlendSeconds = 0.1f;
				// カバー中（構えていない時）に腰を落とす深さ。立ちのモーションへ、しゃがみ待機をこの割合で混ぜる。
				float CoverCrouchDepth = 0.3f;
				// 右手の骨から見た、麻酔銃の位置（モデルの単位）と向き（ラジアン）。
				Engine::Vector3 WeaponOffset = Engine::Vector3(0.0f, 14.0f, 4.0f);
				Engine::Vector3 WeaponEuler = Engine::Vector3::Zero;
			};

			// modelとanimatorは同じGameObjectが所有する（animatorはmodelの後に追加済みであること）。
			// shadowは足元の丸い影、weaponは構えた時だけ右手に出す麻酔銃（どちらもなければnullptr）。
			// heightは、立って待機している時の見た目の背丈（ワールド単位）。
			CharacterFigure(
				Engine::Component::SkinnedModelRenderer* model,
				Engine::Component::Animator* animator,
				Engine::Component::ModelRenderer* shadow,
				Engine::Component::ModelRenderer* weapon,
				Clips clips,
				float height) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 動きを決める元。どちらか片方を渡す。Sceneが所有し、このComponentより長く生存させる。
			void SetPlayerSource(const PlayerController* player) noexcept { m_player = player; }
			void SetEnemySource(const EnemyController* enemy) noexcept { m_enemy = enemy; }

			// 体と影（と麻酔銃）を出す・消す（隠れ場所に入った時など）。
			void SetVisible(bool visible) noexcept;
			bool IsVisible() const noexcept { return m_isVisible; }

			// 直前のLateUpdateでの、頭の上の高さ（Transformの位置から、ワールド単位）。
			float GetHeadTopHeight() const noexcept { return m_headTopHeight; }
			// 直前のLateUpdateで再生していた全身のモーションが、足を滑らせずに進む速さ（ワールド単位/秒）。
			// 進まないモーション（待機など）は0。自己検証が、実際の速さと合っているかを確かめる。
			float GetMotionGroundSpeed() const noexcept { return m_motionGroundSpeed; }
			// カバーで落ち着いた姿勢（止まっていて構えていない）の見た目の体が、Transformの位置から
			// 体の向きの前・後ろへどこまで出ているか（ワールド単位）。crouchingは低い物陰でしゃがんでいる時。
			// カバーで体が全部壁の陰に入る所を決める時に使う。姿勢が移り変わる途中の広がりは使わない（止まる位置が揺れないように）。
			struct CoverExtent {
				float Front = 0.0f;
				float Back = 0.0f;
			};
			CoverExtent GetCoverExtent(bool wallOnRight, bool crouching) const noexcept;

			// 麻酔銃のモデルを、モデルの単位での銃の形にする行列（箱のモデルを銃の大きさへ伸縮する）。組み立てる時に渡す。
			void SetWeaponShape(const Engine::Matrix4x4& shape) noexcept { m_weaponShape = shape; }

			// 混ぜる秒数・カバーの腰の深さ・麻酔銃の持ち方を、プレイヤー・警備兵それぞれの調整値として出す。
			const char* GetTypeName() const noexcept override { return "CharacterFigure"; }
			void Reflect(Engine::Editor::PropertyVisitor& visitor) override;

		private:
			struct MotionTargets {
				bool IsMoving = false;
				bool IsRunning = false;
				bool IsCrouching = false;
				bool IsSleeping = false;
				float Aim = 0.0f;
				float Cover = 0.0f;
			};

			MotionTargets ReadTargets(float horizontalSpeed) const noexcept;
			// 状態に合った全身のモーションを選ぶ（無い物は代用する）。outIsLocomotionは、歩き・走りのように進むモーションか。
			const Clip& SelectBaseClip(const MotionTargets& targets, bool& outIsLocomotion) const noexcept;
			// クリップが足を滑らせずに進む速さ（ワールド単位/秒、等倍で再生した時）。進まないクリップは0。
			float GetNaturalSpeed(const Clip& clip) const noexcept;
			void ApplyVisibility();
			void UpdateAttachments();
			// 待機・しゃがみ待機の姿勢の、体の前後の広がりを測る（Initで1回。モーションを即座に切り替えるので、再生中には呼ばない）。
			void MeasureCoverExtents();
			Engine::Matrix4x4 MakeModelOffset() const noexcept;

			Engine::Component::SkinnedModelRenderer* m_model = nullptr;	// 同じGameObjectが所有する。
			Engine::Component::Animator* m_animator = nullptr;			// 同じGameObjectが所有する。
			Engine::Component::ModelRenderer* m_shadow = nullptr;		// 同じGameObjectが所有する。
			Engine::Component::ModelRenderer* m_weapon = nullptr;		// 同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;		// 同じGameObjectが所有する。
			const PlayerController* m_player = nullptr;					// 所有権は持たない。
			const EnemyController* m_enemy = nullptr;					// 所有権は持たない。
			Clips m_clips;
			Tuning m_tuning;
			float m_height = 90.0f;
			float m_scale = 1.0f;			// モデルの単位 → ワールド単位
			int m_headTopBone = -1;
			int m_rightHandBone = -1;
			int m_upperLayer = -1;			// 上半身に構えを重ねるレイヤー
			int m_coverLayer = -1;			// 全身にしゃがみ待機を重ねて腰を落とすレイヤー

			// 重ねる度合い（0〜1）。目標へ一定の速さで近づけて、切り替えを滑らかにする。
			float m_aim = 0.0f;
			float m_cover = 0.0f;
			float m_smoothedSpeed = 0.0f;	// 再生の速さを決める、均した速さ
			Engine::Matrix4x4 m_weaponShape = Engine::Matrix4x4::Identity;
			Engine::Vector3 m_previousPosition = Engine::Vector3::Zero;
			bool m_hasPreviousPosition = false;
			bool m_isVisible = true;
			bool m_isSleeping = false;
			float m_headTopHeight = 0.0f;
			float m_motionGroundSpeed = 0.0f;
			// 待機・しゃがみ待機の姿勢の広がり。高い壁のカバーの広がりは、腰の深さでこの2つを混ぜて求める。
			CoverExtent m_standExtent;
			CoverExtent m_crouchExtent;
		};
	} // namespace Component
} // namespace Game
