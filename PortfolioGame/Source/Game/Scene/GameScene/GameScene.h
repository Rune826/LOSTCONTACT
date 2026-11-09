#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Scene/SceneBase.h"

using namespace Engine;

namespace Game {
	namespace Scene {
		// Building Kitで組んだステージ（企画書「ステージ（初版の値）」）で遊ぶプレイScene。自己検証の時は検証用の部屋を組む。
		// 生成したGameObjectを所有し、別Object間の非所有参照が先に切れる破棄順も管理する。
		class GameScene : public Engine::Scene::SceneBase {
		public:
			GameScene() = default;
			virtual ~GameScene() = default;
			void Init() override;
			void Update(float deltaTime) override;
			void Draw() override;
			void Uninit() override;
		private:
			std::unique_ptr<GameObject> m_camera;	// カメラオブジェクト
			std::unique_ptr<GameObject> m_player;	// プレイヤーオブジェクト
			std::unique_ptr<GameObject> m_selfTest;	// Debugの自己検証（--selftest）・ステージの検査（--stagecheck）か、性能の計測（--perf）。全てを参照するため最初に破棄する
			std::unique_ptr<GameObject> m_stageFlow;	// 勝敗・結果表示・リトライ。Playerと鬼を参照するため最初に破棄する
			std::vector<std::unique_ptr<GameObject>> m_enemies;	// 鬼。Playerを見るため、Playerより先に破棄する
			std::vector<std::unique_ptr<GameObject>> m_stageObjects;	// 部屋の壁・柱
			std::vector<std::unique_ptr<GameObject>> m_grounds;	// 地面オブジェクトの配列

			// 平行光源の調整ウィンドウ。Scene終了時に解除し、破棄後のSceneを呼ばせない。
			std::uint64_t m_lightDebugFunctionId = 0;
		};
	} // namespace Scene
} // namespace Game
