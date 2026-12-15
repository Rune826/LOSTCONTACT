//! @file SceneManager.cpp
//! @brief SceneManagerの実装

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
	//! 黒くしきるまでの秒数（企画書「画面の切り替わり」。待たされると感じない短さ）。
	constexpr float FadeOutSeconds = 0.35f;
	//! 黒から戻るまでの秒数（企画書「画面の切り替わり」。待たされると感じない短さ）。
	constexpr float FadeInSeconds = 0.45f;
	//! 1フレームで進める暗転の上限（秒）。
	//! @detail 次のSceneを作るのに掛かった時間で、黒から戻る所を飛ばさない。
	constexpr float MaxFadeStepSeconds = 1.0f / 30.0f;
}

namespace Game {
	namespace Manager {
		//----------------------------------------------------------------------------
		//! 最初のSceneを作って初期化し、暗転をゲームUIの一番上に描くよう登録する。
		//! @detail ふだんはタイトル画面から始め、診断（自己検証など）を頼まれた時はゲームのSceneから始める。
		//----------------------------------------------------------------------------
		void SceneManager::Init() {
			// 初期シーン作成。ふだんはタイトル画面から始める。
			// 自己検証・ステージの検査・性能の計測などはゲームのSceneの中で動くので、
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

		//----------------------------------------------------------------------------
		//! 予約された切り替えを行い、暗転を進めてから、今のSceneを更新する。
		//----------------------------------------------------------------------------
		void SceneManager::Update(float deltaTime)
		{
			ApplyPendingSceneChange();
			UpdateFade(deltaTime);

			// 現在のシーンの更新処理
			if (m_currentScene) m_currentScene->Update(deltaTime);
		}

		//----------------------------------------------------------------------------
		//! 予約があれば、今のSceneを終了して次のSceneを作る。
		//! @detail Updateの冒頭と同じ処理で、Sceneの更新を止めている間（エディタの編集モード）にも切り替えだけを行うために分けてある。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 今のSceneを描く。
		//! @detail 暗転はここでは描かない（Initで登録したゲームUIの一番上の層で描く）。
		//----------------------------------------------------------------------------
		void SceneManager::Draw()
		{
			// 現在のシーンの描画処理
			if (m_currentScene) m_currentScene->Draw();
		}

		//----------------------------------------------------------------------------
		//! 暗転の登録を外し、今のSceneを終了して捨てる。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 切り替えるSceneを予約する。呼び出した場では破棄しない。
		//! @detail Fadeは画面が黒くなりきった次のUpdateの冒頭で、Immediateは次のUpdateの冒頭で切り替える。
		//! 暗転の途中でもう一度呼ぶと、最後に指定されたSceneを採用する。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 暗転してから、ゲームを閉じる（窓の閉じるボタンと同じ経路）。
		//----------------------------------------------------------------------------
		void SceneManager::QuitWithFade()
		{
			m_quitAfterFade = true;
			m_fadeTarget = Scene::SceneType::None;
			m_fadePhase = FadePhase::Out;
		}

		//----------------------------------------------------------------------------
		//! 暗転を進める（Updateの冒頭、切り替えの後）。
		//! @detail 黒くしきったら、次のSceneを予約する（閉じる時は、窓へ閉じる知らせを送る）。黒から戻しきったら暗転を終える。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 暗転を描く（ゲームUIの一番上）。
		//! @detail 画面全体を、黒さに応じた透明度の黒で塗る。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! sceneTypeの種類のSceneを作る。
		//! @detail SceneTypeと具象Sceneの対応をこのFactoryへ集約し、呼び出し側から型依存を隠す。
		//----------------------------------------------------------------------------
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
