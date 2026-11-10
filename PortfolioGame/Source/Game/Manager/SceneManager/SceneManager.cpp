#include "SceneManager.h"

// 各シーンのヘッダーファイルをインクルード
#include "../../Scene/GameScene/GameScene.h"

namespace Game {
	namespace Manager {
		void SceneManager::Init() {
			// 初期シーン作成
			CreateScene(Scene::SceneType::Game, m_currentScene);

			// 生成したシーンの初期化
			if (m_currentScene) {
				m_currentScene->Init();
			}
		}

		void SceneManager::Update(float deltaTime)
		{
			ApplyPendingSceneChange();

			// 現在のシーンの更新処理
			if (m_currentScene) m_currentScene->Update(deltaTime);
		}

		void SceneManager::ApplyPendingSceneChange()
		{
			// 現在SceneのUpdate中に自分自身を破棄しないよう、次フレーム冒頭で切り替える。
			if (m_nextScene != Scene::SceneType::None)
			{
				// 新しくシーンを作る前に現在のシーンの終了処理を実行
				if (m_currentScene) m_currentScene->Uninit();

				// 新たにシーンを作成
				CreateScene(m_nextScene, m_currentScene);

				// 新しく作成したシーンの初期化処理を実行
				if (m_currentScene) m_currentScene->Init();

				// シーン切り替えリクエストをリセット
				m_nextScene = Scene::SceneType::None;
			}
		}

		void SceneManager::Draw()
		{
			// 現在のシーンの描画処理
			if (m_currentScene) m_currentScene->Draw();
		}

		void SceneManager::Uninit()
		{
			// シーンの終了処理
			if (m_currentScene) {
				m_currentScene->Uninit();
				m_currentScene.reset();
			}
		}

		void SceneManager::ChangeScene(Scene::SceneType sceneType)
		{
			// 複数回要求された場合は、最後に指定されたSceneを採用する。
			m_nextScene = sceneType;
		}

		// -----------------------------------------------------------------------------
		// SceneTypeと具象Sceneの対応をこのFactoryへ集約し、呼び出し側から型依存を隠す。
		// -----------------------------------------------------------------------------
		void SceneManager::CreateScene(
			Scene::SceneType sceneType,
			std::unique_ptr<Engine::Scene::SceneBase>& targetScene)
		{
			switch (sceneType)
			{
			case Scene::SceneType::Title:
				// targetScene = std::make_unique<Scene::Title>();
				break;
			case Scene::SceneType::Game:
				targetScene = std::make_unique<Scene::GameScene>();
				break;
			case Scene::SceneType::Ending:
				// targetScene = std::make_unique<Scene::Ending>();
				break;
			default:
				break;
			}
		}
	} // namespace Manager
} // namespace Game
