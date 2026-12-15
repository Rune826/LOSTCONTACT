//! @file ClearScene.h
//! @brief クリア画面のClearScene

#pragma once

#include <memory>

#include "../../../Engine/Scene/SceneBase.h"

namespace Engine {
	class GameObject;
}

namespace Game {
	namespace Scene {
		//! クリア画面（企画書「クリア条件」）のScene。
		//! @detail 絵とメニューはClearScreenが受け持ち、ここはそれを持つ物を1つ作って片付けるだけ。
		//! マップを使わないので、TitleSceneと同じくSceneBaseから作る。
		class ClearScene final : public Engine::Scene::SceneBase {
		public:
			//  何も持たないクリア画面を作る。物はInitで作る。
			ClearScene() noexcept;
			//  クリア画面を破棄する。
			~ClearScene() override;

			void Init() override;
			void Update(float deltaTime) override;
			void Draw() override;
			void Uninit() override;

		private:
			std::unique_ptr<Engine::GameObject> m_screen;	//!< ClearScreenを持つ物
		};
	} // namespace Scene
} // namespace Game
