#pragma once
#include <memory>
#include "../../../Engine/Scene/SceneBase.h"
#include "../../../Engine/Utility/NonCopyable.h"
#include "../../Scene/SceneType.h"

namespace Game {
	namespace Manager {
		// Sceneの切り替え方。Fadeは暗転を挟む（企画書「画面の切り替わり」）。Immediateは、すぐ次のフレームで切り替える（エディタの作り直し）。
		enum class SceneTransition {
			Fade,
			Immediate,
		};

		// 現在のSceneを1つだけ所有し、更新境界で安全に次Sceneへ切り替える。
		// 暗転を挟む切り替えは、画面を黒くしきってから次のSceneを作り、作った後に黒から戻す。暗転はゲームUIの一番上に描く。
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

			// 切り替えるSceneを予約する。呼び出した場では破棄しない。Fadeは画面が黒くなりきった次のUpdateの冒頭で、
			// Immediateは次のUpdateの冒頭で切り替える。暗転の途中でもう一度呼ぶと、最後に指定されたSceneを採用する。
			void ChangeScene(Scene::SceneType newSceneType, SceneTransition transition = SceneTransition::Fade);
			// 暗転してから、ゲームを閉じる（窓の閉じるボタンと同じ経路）。
			void QuitWithFade();
			// 暗転して次のSceneへ向かっている途中か（黒から戻る途中は含めない）。
			bool IsFadingOut() const noexcept { return m_fadePhase == FadePhase::Out; }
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

			enum class FadePhase {
				None,
				Out,	// 黒くしていく（しきったら、次のSceneを予約する）
				In,		// 次のSceneを出してから、黒から戻す
			};
			FadePhase m_fadePhase = FadePhase::None;
			// 黒さ（0〜1。描く時は、なめらかに曲げる）。
			float m_fadeAmount = 0.0f;
			// 黒くしきった時に切り替えるScene。
			Scene::SceneType m_fadeTarget = Scene::SceneType::None;
			// 黒くしきった時に、Sceneを替えずにゲームを閉じる。
			bool m_quitAfterFade = false;

			// 暗転を進める（Updateの冒頭、切り替えの後）。
			void UpdateFade(float deltaTime);
			// 暗転を描く（ゲームUIの一番上）。
			void DrawFade() const;

			// シーンを作成するためのファクトリメソッド
			void CreateScene(
				Scene::SceneType sceneType,
				std::unique_ptr<Engine::Scene::SceneBase>& targetScene);
		};
	} // namespace Manager
} // namespace Game

