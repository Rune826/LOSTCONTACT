#pragma once

#include <vector>

#include "../DocumentScene/DocumentScene.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Game {
	namespace Component {
		class HidingSpot;
		class PauseMenu;
		class StageFlow;
	}

	namespace Scene {
		// Building Kitで組んだステージ（企画書「ステージ（初版の値）」）で遊ぶプレイScene。自己検証の時は検証用の部屋のマップを使う。
		// マップの読み込み・物の所有と破棄・エディタとのやり取りは土台（DocumentScene）が受け持ち、
		// ここには、どの種類をどの順に作り、どうつなぐか（隠れ場所・見張り・仲間・ステージ進行）だけを書く。
		class GameScene final : public DocumentScene {
		public:
			GameScene() noexcept;

			// 起動引数で、ゲームのSceneの中で動く確認（自己検証・ステージの検査・性能の計測・キャラクターとキットの確認）を
			// 頼まれているか。頼まれていれば、最初のSceneをタイトル画面ではなくゲームにする（GameSceneDiagnostics.cpp）。
			static bool IsDiagnosticRunRequested() noexcept;

			// 物音を、出たフレームと次のフレームだけ聞こえるよう片付けてから、全GameObjectを更新する。
			void Update(float deltaTime) override;

		protected:
			const char* SelectMap() const override;
			void OnBuild() override;
			void OnDestroyed() override;
			bool ShouldRegisterEditor() const override;
			bool ShouldApplySavedKindValues() const override;
			// エディタから足せる種類（ほかの物とつなぐ必要が無いか、つなぎ方が決まっている物）と、その作り方。
			std::vector<std::string> GetSpawnableKinds() const override;
			Engine::GameObject* SpawnAddedRecord(const Map::MapObjectRecord& record) override;
			Engine::Vector3 AdjustAddPosition(std::string_view kind, const Engine::Vector3& position) const override;

		private:
			// 自己検証・ステージの検査・性能の計測へ渡す、組み立てた物。
			struct StageParts {
				std::vector<Engine::GameObject*> Floors;
				std::vector<Engine::GameObject*> Enemies;
				std::vector<const Game::Component::HidingSpot*> HidingSpots;
				Game::Component::StageFlow* Flow = nullptr;
				Engine::Vector3 GoalCenter = Engine::Vector3::Zero;
				float GoalHalfSize = 0.0f;
			};

			// 起動引数に応じて、自己検証（--selftest）・ステージの検査（--stagecheck）・性能の計測（--perf）のどれかを
			// 最後に作る（GameSceneDiagnostics.cpp）。全てを参照するので、逆順の破棄で最初に消える。
			void InstallDiagnostics(const StageParts& parts);

			// 配線と診断に使う、所有しない参照（所有はDocumentScene）。
			Engine::GameObject* m_camera = nullptr;
			Engine::GameObject* m_player = nullptr;
			Engine::GameObject* m_diagnostics = nullptr;	// 自己検証・ステージの検査・性能の計測のどれか
			Game::Component::PauseMenu* m_pauseMenu = nullptr;	// ゲーム中の設定画面（ESC）
		};
	} // namespace Scene
} // namespace Game
