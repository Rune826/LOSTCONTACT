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

			void SetDebugLabel(std::string label) { m_debugLabel = std::move(label); }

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
			void BuildPose(Utility::HumanFigure::Pose& pose) const noexcept;
			void ApplyPose(const Utility::HumanFigure::Pose& pose);
			void ApplyColors();
			void DrawDebugUI();

			std::vector<PartRenderer> m_parts;
			Engine::Component::ModelRenderer* m_shadow = nullptr;	// 同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			const PlayerController* m_player = nullptr;				// 所有権は持たない。
			const EnemyController* m_enemy = nullptr;				// 所有権は持たない。
			Palette m_palette;
			float m_scale = 1.0f;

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
			std::string m_debugLabel;
			std::uint64_t m_debugFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
