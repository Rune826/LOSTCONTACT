//! @file SceneManager.h
//! @brief 現在のSceneを1つだけ所有し、暗転を挟んで次のSceneへ切り替えるSceneManager

#pragma once
#include <memory>
#include "../../../Engine/Scene/SceneBase.h"
#include "../../../Engine/Utility/NonCopyable.h"
#include "../../Scene/SceneType.h"

namespace Game {
	namespace Manager {
		//! Sceneの切り替え方。
		enum class SceneTransition {
			Fade,		//!< 暗転を挟む（企画書「画面の切り替わり」）
			Immediate,	//!< すぐ次のフレームで切り替える（エディタの作り直し）
		};

		//! 現在のSceneを1つだけ所有し、更新境界で安全に次Sceneへ切り替える。
		//! @detail 暗転を挟む切り替えは、画面を黒くしきってから次のSceneを作り、作った後に黒から戻す。
		//! 暗転はゲームUIの一番上に描く。
		class SceneManager : public Engine::NonCopyable {
		public:
			//! SceneManagerのインスタンスを取得するための静的メソッド。
			//! @return ただ1つのSceneManager
			static SceneManager& Instance() {
				static SceneManager instance;
				return instance;
			}

			//  最初のSceneを作って初期化し、暗転をゲームUIの一番上に描くよう登録する。
			void Init();
			//  予約された切り替えを行い、暗転を進めてから、今のSceneを更新する。
			//! @param [in] deltaTime 前のフレームからの秒数
			void Update(float deltaTime);
			//  今のSceneを描く。
			void Draw();
			//  暗転の登録を外し、今のSceneを終了して捨てる。
			void Uninit();

			//  切り替えるSceneを予約する。呼び出した場では破棄しない。
			//! @param [in] sceneType  切り替える先のSceneの種類
			//! @param [in] transition 切り替え方
			void ChangeScene(Scene::SceneType newSceneType, SceneTransition transition = SceneTransition::Fade);
			//  暗転してから、ゲームを閉じる（窓の閉じるボタンと同じ経路）。
			void QuitWithFade();
			//! 暗転して次のSceneへ向かっている途中かを返す。
			//! @retval true  黒くしていく途中
			//! @retval false 暗転していない・黒から戻る途中
			bool IsFadingOut() const noexcept { return m_fadePhase == FadePhase::Out; }
			//  予約があれば、今のSceneを終了して次のSceneを作る。
			void ApplyPendingSceneChange();

			//! 現在のシーンを取得する。
			//! @return 現在のシーン。無ければnullptr
			Engine::Scene::SceneBase* GetCurrentScene() const {
				return m_currentScene.get();
			}
		private:
			//! Instance()からのみ生成できるよう、コンストラクタを非公開にする。
			SceneManager() = default;

			//! 現在のシーンを所有するスマートポインタ。
			std::unique_ptr<Engine::Scene::SceneBase> m_currentScene = nullptr;
			//! 次のUpdateの冒頭で切り替えるScene。Noneは切り替え要求なしを表す。
			Scene::SceneType m_nextScene = Scene::SceneType::None;

			//! 暗転の段階。
			enum class FadePhase {
				None,	//!< 暗転していない
				Out,	//!< 黒くしていく（しきったら、次のSceneを予約する）
				In,		//!< 次のSceneを出してから、黒から戻す
			};
			FadePhase m_fadePhase = FadePhase::None;	//!< 今の暗転の段階
			//! 黒さ（0〜1。描く時は、なめらかに曲げる）。
			float m_fadeAmount = 0.0f;
			//! 黒くしきった時に切り替えるScene。
			Scene::SceneType m_fadeTarget = Scene::SceneType::None;
			//! 黒くしきった時に、Sceneを替えずにゲームを閉じる。
			bool m_quitAfterFade = false;

			//  暗転を進める（Updateの冒頭、切り替えの後）。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateFade(float deltaTime);
			//  暗転を描く（ゲームUIの一番上）。
			void DrawFade() const;

			//  sceneTypeの種類のSceneを作る。
			//! @param [in]  sceneType   作るSceneの種類
			//! @param [out] targetScene 作ったScene。作れない種類（未実装）の時は書き換えない
			void CreateScene(
				Scene::SceneType sceneType,
				std::unique_ptr<Engine::Scene::SceneBase>& targetScene);
		};
	} // namespace Manager
} // namespace Game

