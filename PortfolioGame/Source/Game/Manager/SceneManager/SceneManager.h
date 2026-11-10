#pragma once
#include <memory>
#include "../../../Engine/Scene/SceneBase.h"
#include "../../../Engine/Utility/NonCopyable.h"
#include "../../Scene/SceneType.h"

namespace Game {
	namespace Manager {
		// 現在のSceneを1つだけ所有し、更新境界で安全に次Sceneへ切り替える。
		class SceneManager : public Engine::NonCopyable {
		public:
			// SceneManagerのインスタンスを取得するための静的メソッド
			static SceneManager& Instance() {
				static SceneManager instance;
				return instance;
			}

			void Init();
			void Update(float deltaTime);
			void Draw();
			void Uninit();

			// 次のUpdate開始時に切り替えるSceneを予約する。呼び出した場では破棄しない。
			void ChangeScene(Scene::SceneType newSceneType);
			// 予約があれば、今のSceneを終了して次のSceneを作る。Updateの冒頭と同じ処理で、
			// Sceneの更新を止めている間（エディタの編集モード）にも切り替えだけを行うために分けてある。
			void ApplyPendingSceneChange();

			// 現在のシーンを取得するメソッド
			Engine::Scene::SceneBase* GetCurrentScene() const {
				return m_currentScene.get();
			}
		private:
			SceneManager() = default;

			// 現在のシーンを所有するスマートポインタ。
			std::unique_ptr<Engine::Scene::SceneBase> m_currentScene = nullptr;
			// Noneは切り替え要求なしを表す。
			Scene::SceneType m_nextScene = Scene::SceneType::None;

			// シーンを作成するためのファクトリメソッド
			void CreateScene(
				Scene::SceneType sceneType,
				std::unique_ptr<Engine::Scene::SceneBase>& targetScene);
		};
	} // namespace Manager
} // namespace Game

