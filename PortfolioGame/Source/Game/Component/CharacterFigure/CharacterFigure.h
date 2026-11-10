#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"
#include "../../Utility/HumanFigure.h"

namespace Engine {
	namespace Component {
		class ModelRenderer;
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class EnemyController;
		class PlayerController;

		// カプセルを組んだ人型の見た目（企画書「見た目（初版の値）」）。部位ごとのModelRendererへ、関節の行列をSetPoseOffsetで渡して動かす。
		// 動き（待機・歩き・走り・しゃがみ・構え・眠り）は主人公・鬼の状態と、実際に動いた距離から毎フレーム決める。
		// 歩く周期は動いた距離で進めるので、歩幅と速さが合い、足が床を滑らない。姿勢の切り替えは約0.1秒で混ぜる。
		// Transform・Collider・カメラは変えない（見た目だけ）。押し戻し後の位置で決めるためLateUpdateで動く。
		class CharacterFigure final : public Engine::Component::Component {
		public:
			// 1つの部位の描画。renderer は同じGameObjectが所有する。
			struct PartRenderer {
				Engine::Component::ModelRenderer* Renderer = nullptr;
				Utility::HumanFigure::Joint Bone = Utility::HumanFigure::Joint::Root;
				Utility::HumanFigure::Role ColorRole = Utility::HumanFigure::Role::Torso;
				std::vector<Engine::Vector3> Points;	// 部位の形の頂点（モデル単位）。体の広がりを測る時に使う
			};

			// 姿勢を決める値（角度はラジアン）。ここの初期値の上から、保存データ（Assets/Scenes/Prefabs.json）の値を読み込む。
			// シーンエディタのインスペクターから変えられる（Reflect）。
			struct MotionTuning {
				// 企画書「見た目（初版の値）」：姿勢は約0.1秒で滑らかに混ぜる。
				float BlendSeconds = 0.1f;
				// 歩く周期（左右1歩ずつ）で進む距離（ワールド単位）。脚の振り幅と合わせ、足が床を滑らないようにしてある。
				float WalkCycleLength = 70.0f;
				float RunCycleLength = 120.0f;
				float CrouchCycleLength = 46.0f;
				// 歩き・走り・しゃがみ歩きの、もも・ひざ・腕の振り幅。
				float WalkThighSwing = 0.42f;
				float RunThighSwing = 0.75f;
				float CrouchThighSwing = 0.32f;
				float WalkKneeSwing = 0.6f;
				float RunKneeSwing = 1.3f;
				float CrouchKneeSwing = 0.45f;
				float WalkArmSwing = 0.35f;
				float RunArmSwing = 0.75f;
				float CrouchArmSwing = 0.2f;
				// 立った時・走った時の体の前傾。
				float StandSpine = 0.03f;
				float RunLean = 0.17f;
				// しゃがみ（深さ1）での、もも・ひざ・体・頭・肩・ひじの曲げ。
				float CrouchThigh = -1.35f;
				float CrouchKnee = 2.4f;
				float CrouchSpine = 0.82f;
				float CrouchHead = -0.35f;
				float CrouchShoulder = -0.35f;
				float CrouchElbow = -0.5f;
				// カバー中に腰を落とす深さ（しゃがみを1とした割合）と、体・頭の前かがみ、壁の側への寄りかかり。
				float CoverCrouchDepth = 0.3f;
				float CoverSpineForward = 0.1f;
				float CoverSpineSide = 0.1f;
				float CoverHeadDown = 0.1f;
				float CoverHeadSide = 0.1f;
				// 壁に手を付ける腕と、前へ下ろす腕の肩・ひじ（右腕の値。左腕は左右を反転して使う）。
				Engine::Vector3 CoverWallShoulder = Engine::Vector3(-0.5f, -1.5f, 0.75f);
				float CoverWallElbow = -0.09f;
				Engine::Vector3 CoverFreeShoulder = Engine::Vector3(-0.25f, 0.0f, -0.05f);
				float CoverFreeElbow = -0.7f;
			};

			// 色分けごとの色。
			struct Palette {
				std::array<Engine::Color, 12> Colors{};
				const Engine::Color& Get(Utility::HumanFigure::Role role) const noexcept {
					return Colors[static_cast<std::size_t>(role)];
				}
				void Set(Utility::HumanFigure::Role role, const Engine::Color& color) noexcept {
					Colors[static_cast<std::size_t>(role)] = color;
				}
			};

			// heightは見た目の背丈（ワールド単位）。shadowは足元の丸い影（なければnullptr）。
			CharacterFigure(
				std::vector<PartRenderer> parts,
				Engine::Component::ModelRenderer* shadow,
				const Palette& palette,
				float height) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 動きを決める元。どちらか片方を渡す。Sceneが所有し、このComponentより長く生存させる。
			void SetPlayerSource(const PlayerController* player) noexcept { m_player = player; }
			void SetEnemySource(const EnemyController* enemy) noexcept { m_enemy = enemy; }

			// 体の全部位と影を出す・消す（隠れ場所に入った時など）。
			void SetVisible(bool visible) noexcept;
			bool IsVisible() const noexcept { return m_isVisible; }

			// 見た目の背丈を変える時の、しゃがみの深さ（0〜1）など、今の動きの混ざり具合。
			float GetCrouchBlend() const noexcept { return m_crouch; }
			float GetSleepBlend() const noexcept { return m_sleep; }
			// 直前のLateUpdateで決めた、頭の上と、低い方の足の裏の高さ（Transformの位置から、ワールド単位）。
			float GetHeadTopHeight() const noexcept { return m_headTopHeight; }
			float GetLowestSoleHeight() const noexcept { return m_lowestSoleHeight; }
			// カバーで落ち着いた姿勢（止まっていて構えていない）の見た目の体（麻酔銃を除く）が、Transformの位置から
			// 体の向きの前・後ろへどこまで出ているか（ワールド単位）。壁が体の右か左か、しゃがんでいるかで変わる。
			// カバーで体が全部壁の陰に入る所を決める時に使う。姿勢が移り変わる途中の広がりは使わない（止まる位置が揺れないように）。
			struct CoverExtent {
				float Front = 0.0f;
				float Back = 0.0f;
			};
			CoverExtent GetCoverExtent(bool wallOnRight, bool crouching) const noexcept {
				return m_coverExtents[(wallOnRight ? 1 : 0) + (crouching ? 2 : 0)];
			}

			void SetDebugLabel(std::string label) { m_debugLabel = std::move(label); }

			// 姿勢を決める値と色分けを、主人公・鬼それぞれの調整値として出す。
			const char* GetTypeName() const noexcept override { return "CharacterFigure"; }
			void Reflect(Engine::Editor::PropertyVisitor& visitor) override;

		private:
			struct MotionTargets {
				float Move = 0.0f;		// 歩いている度合い（0＝止まっている）
				float Run = 0.0f;
				float Crouch = 0.0f;
				float Aim = 0.0f;
				float Sleep = 0.0f;
				float Cover = 0.0f;
				bool IsRunning = false;
				bool IsCrouching = false;
			};

			MotionTargets ReadTargets(float horizontalSpeed) const noexcept;
			// 姿勢を決める元（動きの混ざり具合・壁の側・呼吸・歩く周期）。
			struct PoseInputs {
				float Move = 0.0f;
				float Run = 0.0f;
				float Crouch = 0.0f;
				float Aim = 0.0f;
				float Sleep = 0.0f;
				float Cover = 0.0f;
				float WallSide = 0.0f;	// 壁が体の右（+1）か左（-1）か。向きを変える途中は間の値
				float Breathing = 0.0f;
				float GaitPhase = 0.0f;
			};

			PoseInputs MakeLivePoseInputs() const noexcept;
			void BuildPose(const PoseInputs& inputs, Utility::HumanFigure::Pose& pose) const noexcept;
			void ApplyPose(const Utility::HumanFigure::Pose& pose);
			void UpdateCoverExtents();
			void ApplyColors();
			void DrawDebugUI();

			std::vector<PartRenderer> m_parts;
			Engine::Component::ModelRenderer* m_shadow = nullptr;	// 同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			const PlayerController* m_player = nullptr;				// 所有権は持たない。
			const EnemyController* m_enemy = nullptr;				// 所有権は持たない。
			Palette m_palette;
			float m_scale = 1.0f;
			MotionTuning m_tuning;

			// 動きの混ざり具合（0〜1）。目標へ一定の速さで近づけて、姿勢の切り替えを滑らかにする。
			float m_move = 0.0f;
			float m_run = 0.0f;
			float m_crouch = 0.0f;
			float m_aim = 0.0f;
			float m_sleep = 0.0f;
			float m_cover = 0.0f;
			float m_gaitPhase = 0.0f;	// 歩く周期（ラジアン）。動いた距離で進める
			float m_time = 0.0f;		// 待機の呼吸などに使う経過時間
			Engine::Vector3 m_previousPosition = Engine::Vector3::Zero;
			bool m_hasPreviousPosition = false;
			bool m_isVisible = true;
			bool m_isSleepColored = false;
			bool m_isWeaponShown = true;
			float m_headTopHeight = 0.0f;
			float m_lowestSoleHeight = 0.0f;
			// カバーで落ち着いた姿勢の広がり（[壁が右か + しゃがみか*2]）。姿勢の値を変えた時だけ測り直す。
			std::array<CoverExtent, 4> m_coverExtents{};
			bool m_isCoverExtentDirty = true;
			bool m_isPaletteDirty = false;	// 色分けの色を変えた。次のApplyColorsで全部位へ塗り直す
			std::string m_debugLabel;
			std::uint64_t m_debugFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
