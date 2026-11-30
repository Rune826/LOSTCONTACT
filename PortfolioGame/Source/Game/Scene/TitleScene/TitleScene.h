#pragma once

#include <memory>

#include "../../../Engine/Scene/SceneBase.h"

namespace Engine {
	class GameObject;
}

namespace Game {
	namespace Scene {
		// タイトル画面（企画書「タイトル画面」）のScene。絵・明かり・メニューはTitleScreenが受け持ち、ここはそれを持つ物を1つ作って片付けるだけ。
		// マップを使わないので、DocumentSceneではなくSceneBaseから作る。調整値はPrefabs.jsonの種類「Title」から読む。
		class TitleScene final : public Engine::Scene::SceneBase {
		public:
			TitleScene() noexcept;
			~TitleScene() override;

			void Init() override;
			void Update(float deltaTime) override;
			void Draw() override;
			void Uninit() override;

		private:
			std::unique_ptr<Engine::GameObject> m_screen;
		};
	} // namespace Scene
} // namespace Game
