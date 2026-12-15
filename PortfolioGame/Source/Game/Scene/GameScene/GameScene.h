//! @file GameScene.h
//! @brief ステージで遊ぶプレイSceneのGameScene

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
		//! Building Kitで組んだステージ（企画書「ステージ（初版の値）」）で遊ぶプレイScene。
		//! @detail 自己検証の時は検証用の部屋のマップを使う。
		//! マップの読み込み・物の所有と破棄・エディタとのやり取りは土台（DocumentScene）が受け持ち、
		//! ここには、どの種類をどの順に作り、どうつなぐか（隠れ場所・見張り・仲間・ステージ進行）だけを書く。
		class GameScene final : public DocumentScene {
		public:
			//  種類SceneType::GameのSceneとして作る。
			GameScene() noexcept;

			//  起動引数で、ゲームのSceneの中で動く確認を頼まれているかを返す。
			//! @retval true  自己検証・ステージの検査・性能の計測・キャラクターとキットの確認のどれかを頼まれている。
			//! 最初のSceneをタイトル画面ではなくゲームにする
			//! @retval false 頼まれていない
			static bool IsDiagnosticRunRequested() noexcept;

			//  物音を、出たフレームと次のフレームだけ聞こえるよう片付けてから、全GameObjectを更新する。
			void Update(float deltaTime) override;

		protected:
			const char* SelectMap() const override;
			void OnBuild() override;
			void OnDestroyed() override;
			bool ShouldRegisterEditor() const override;
			bool ShouldApplySavedKindValues() const override;
			//  エディタから足せる種類（ほかの物とつなぐ必要が無いか、つなぎ方が決まっている物）を返す。
			//! @return 足せる種類。作り方はSpawnAddedRecordが持つ
			std::vector<std::string> GetSpawnableKinds() const override;
			Engine::GameObject* SpawnAddedRecord(const Map::MapObjectRecord& record) override;
			Engine::Vector3 AdjustAddPosition(std::string_view kind, const Engine::Vector3& position) const override;

		private:
			//! 自己検証・ステージの検査・性能の計測へ渡す、組み立てた物。
			struct StageParts {
				std::vector<Engine::GameObject*> Floors;						//!< 床
				std::vector<Engine::GameObject*> Enemies;						//!< Enemy
				std::vector<const Game::Component::HidingSpot*> HidingSpots;	//!< 隠れ場所
				Game::Component::StageFlow* Flow = nullptr;						//!< ステージの進行
				Engine::Vector3 GoalCenter = Engine::Vector3::Zero;				//!< 目標地点の中心
				float GoalHalfSize = 0.0f;										//!< 目標地点の正方形の半分の大きさ
			};

			//  起動引数に応じて、自己検証・ステージの検査・性能の計測のどれかを最後に作る。
			//! @param [in] parts 組み立てた物
			void InstallDiagnostics(const StageParts& parts);

			//--------------------------------------------------------------
			//! @name 配線と診断に使う、所有しない参照
			//! @detail 所有はDocumentScene。
			//--------------------------------------------------------------
			//!@{

			Engine::GameObject* m_camera = nullptr;				//!< カメラ
			Engine::GameObject* m_player = nullptr;				//!< Player
			Engine::GameObject* m_diagnostics = nullptr;		//!< 自己検証・ステージの検査・性能の計測のどれか
			Game::Component::PauseMenu* m_pauseMenu = nullptr;	//!< ゲーム中の設定画面（ESC）

			//!@}
		};
	} // namespace Scene
} // namespace Game
