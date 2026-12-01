#include "SceneManager.h"

// 各シーンのヘッダーファイルをインクルード
#include "../../Scene/GameScene/GameScene.h"
#include "../../Scene/TitleScene/TitleScene.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Manager {
		void SceneManager::Init() {
			// 初期シーン作成。ふだんはタイトル画面から始める。自己検証・ステージの検査・性能の計測などはゲームのSceneの中で動くので、
			// 頼まれた時はタイトルを飛ばす（タイトルで止まって、自動の確認が終わらなくならないように）。
			CreateScene(
				Scene::GameScene::IsDiagnosticRunRequested() ? Scene::SceneType::Game : Scene::SceneType::Title,
				m_currentScene);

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
				// 先に新しいシーンを作る。作れない種類（未実装）なら、今のシーンを終わらせずに切り替えをやめる
				// （先に終わらせると、終わったシーンをもう一度初期化することになる）。
				std::unique_ptr<Engine::Scene::SceneBase> nextScene;
				CreateScene(m_nextScene, nextScene);
				m_nextScene = Scene::SceneType::None;
				if (!nextScene) {
					Engine::LogError("まだ作れない種類のシーンへ切り替えようとしたので、切り替えをやめました。");
					return;
				}

				// 今のシーンを終わらせてから、新しいシーンへ差し替えて初期化する。
				if (m_currentScene) m_currentScene->Uninit();
				m_currentScene = std::move(nextScene);
				m_currentScene->Init();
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
				targetScene = std::make_unique<Scene::TitleScene>();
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
