#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../../../Engine/Editor/SceneEditor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Scene/SceneBase.h"

namespace Game {
	namespace Map {
		class GameMap;
	}
}

using namespace Engine;

namespace Game {
	namespace Scene {
		// Building Kitで組んだステージ（企画書「ステージ（初版の値）」）で遊ぶプレイScene。自己検証の時は検証用の部屋のマップを使う。
		// 生成したGameObjectを所有し、別Object間の非所有参照が先に切れる破棄順も管理する。
		// Debugビルドでは、シーンエディタ（Engine::Editor::SceneEditor）からの保存・作り直しの頼みも受け持つ。
		class GameScene : public Engine::Scene::SceneBase, public Engine::Editor::ISceneEditorHost {
		public:
			GameScene() = default;
			virtual ~GameScene() = default;
			void Init() override;
			void Update(float deltaTime) override;
			void Draw() override;
			void Uninit() override;

			// 今のシーンの値を、マップ（GameMap）と調整値（PrefabValues）へ写す。種類ごとの調整値は必ず写し、
			// includeInstanceValuesがtrueなら1体ごとの置き方（Transform・巡回路）も写す。
			// プレイ中の位置は実行中の状態なので、置き方を写すのは編集モードの時だけにする。
			void CaptureToDocument(bool includeInstanceValues);
			// 読み込んだマップと、今のシーンから書き出した内容が同じかを確かめる（--stagecheck用）。違いはdetailへ書く。
			bool CheckSavedScene(std::string& detail);

			// シーンエディタから頼まれる処理（ISceneEditorHost）。
			const char* GetKindLabel(std::string_view kind) const override;
			bool CanEdit() const override;
			void CaptureScene(bool includeInstanceValues) override { CaptureToDocument(includeInstanceValues); }
			void RequestRebuild() override;
			bool SaveScene() override;
			bool RevertScene() override;
			bool HasUnsavedChanges() const override;
			void MarkChanged() override;
		private:
			// このSceneが所有する全GameObjectを、生成した順に回る。
			void ForEachOwnedObject(const std::function<void(GameObject&)>& function);

			std::unique_ptr<GameObject> m_camera;	// カメラオブジェクト
			std::unique_ptr<GameObject> m_player;	// プレイヤーオブジェクト
			std::unique_ptr<GameObject> m_selfTest;	// Debugの自己検証（--selftest）・ステージの検査（--stagecheck）か、性能の計測（--perf）。全てを参照するため最初に破棄する
			std::unique_ptr<GameObject> m_stageFlow;	// 勝敗・結果表示・リトライ。Playerと鬼を参照するため最初に破棄する
			std::vector<std::unique_ptr<GameObject>> m_enemies;	// 鬼。Playerを見るため、Playerより先に破棄する
			std::vector<std::unique_ptr<GameObject>> m_stageObjects;	// 部屋の壁・柱・目標地点・箱・隠れ場所・平行光源
			std::vector<std::unique_ptr<GameObject>> m_grounds;	// 地面オブジェクトの配列

			// 組み立てに使ったマップ（GameMapStoreが持つ。所有しない）。読み取り専用なら、エディタで編集できず書き戻さない。
			Game::Map::GameMap* m_map = nullptr;
		};
	} // namespace Scene
} // namespace Game
