#include "SceneManager.h"

// 各シーンのヘッダーファイルをインクルード
#include "../../Scene/ClearScene/ClearScene.h"
#include "../../Scene/GameScene/GameScene.h"
#include "../../Scene/TitleScene/TitleScene.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../../Engine/Utility/GameUI/GameUI.h"
#include "../../../Engine/Application/Application.h"

#include <algorithm>
#include <cmath>

namespace {
	// 暗転の秒数（企画書「画面の切り替わり」。待たされると感じない短さ）。
	constexpr float FadeOutSeconds = 0.35f;
	constexpr float FadeInSeconds = 0.45f;
	// 1 フレームで進める暗転の上限（秒）。次のSceneを作るのに掛かった時間で、黒から戻る所を飛ばさない。
	constexpr float MaxFadeStepSeconds = 1.0f / 30.0f;
}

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

			// 暗転は、どのゲームUIよりも上に描く。
			Engine::GameUI::SetTopLayer([this]() {
				DrawFade();
			});
		}

		void SceneManager::Update(float deltaTime)
		{
			ApplyPendingSceneChange();
			UpdateFade(deltaTime);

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
			Engine::GameUI::SetTopLayer({});
			m_fadePhase = FadePhase::None;
			m_fadeAmount = 0.0f;
			// シーンの終了処理
			if (m_currentScene) {
				m_currentScene->Uninit();
				m_currentScene.reset();
			}
		}

		void SceneManager::ChangeScene(Scene::SceneType sceneType, SceneTransition transition)
		{
			// 複数回要求された場合は、最後に指定されたSceneを採用する。
			if (transition == SceneTransition::Immediate) {
				m_nextScene = sceneType;
				return;
			}
			// 黒から戻る途中なら、今の黒さから、もう一度黒くしていく。
			m_fadeTarget = sceneType;
			m_fadePhase = FadePhase::Out;
		}

		void SceneManager::QuitWithFade()
		{
			m_quitAfterFade = true;
			m_fadeTarget = Scene::SceneType::None;
			m_fadePhase = FadePhase::Out;
		}

		void SceneManager::UpdateFade(float deltaTime)
		{
			if (m_fadePhase == FadePhase::None || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			const float step = (std::min)(deltaTime, MaxFadeStepSeconds);
			if (m_fadePhase == FadePhase::Out) {
				m_fadeAmount = (std::min)(m_fadeAmount + step / FadeOutSeconds, 1.0f);
				if (m_fadeAmount < 1.0f) {
					return;
				}
				// 黒くしきったフレームを描いてから、次のUpdateの冒頭で切り替える（作るのに時間が掛かっても、黒いまま待つ）。
				if (m_quitAfterFade) {
					m_quitAfterFade = false;
					// 閉じるのをやめた時（Debug のエディタの保存の確認で断った時）に、黒いまま確認の窓を覆わないよう、黒から戻していく。
					m_fadePhase = FadePhase::In;
					PostMessage(Engine::Application::GetWindowHandle(), WM_CLOSE, 0, 0);
					return;
				}
				m_nextScene = m_fadeTarget;
				m_fadeTarget = Scene::SceneType::None;
				m_fadePhase = FadePhase::In;
				return;
			}
			m_fadeAmount = (std::max)(m_fadeAmount - step / FadeInSeconds, 0.0f);
			if (m_fadeAmount <= 0.0f) {
				m_fadePhase = FadePhase::None;
			}
		}

		void SceneManager::DrawFade() const
		{
			if (m_fadeAmount <= 0.0f || !ImGui::GetCurrentContext()) {
				return;
			}
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			ImDrawList* drawList = ImGui::GetForegroundDrawList();
			if (!viewport || !drawList) {
				return;
			}
			// 始めと終わりをゆっくりにする。
			const float amount = m_fadeAmount * m_fadeAmount * (3.0f - 2.0f * m_fadeAmount);
			const int alpha = static_cast<int>(std::lround(amount * 255.0f));
			drawList->AddRectFilled(viewport->Pos, ImVec2(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y),
				IM_COL32(0, 0, 0, alpha));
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
			case Scene::SceneType::Clear:
				targetScene = std::make_unique<Scene::ClearScene>();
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
