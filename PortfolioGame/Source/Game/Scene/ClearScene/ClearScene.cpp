#include "ClearScene.h"

#include "../../Component/ClearScreen/ClearScreen.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/GameObjectManager/GameObjectManager.h"

namespace Game {
	namespace Scene {
		ClearScene::ClearScene() noexcept = default;
		ClearScene::~ClearScene() = default;

		void ClearScene::Init()
		{
			m_screen = std::make_unique<Engine::GameObject>();
			m_screen->SetName("クリア画面");
			m_screen->SetKind("Clear");
			m_screen->AddComponent<Component::ClearScreen>();
		}

		void ClearScene::Update(float deltaTime)
		{
			Engine::Manager::GameObjectManager::Instance().Update(deltaTime);
		}

		void ClearScene::Draw()
		{
			// 3Dで描く物は無い。絵は全部、ゲームUI（ClearScreenがGameUIへ登録した描画）で描く。
		}

		void ClearScene::Uninit()
		{
			// GameObjectのデストラクターがComponentのUninitと、GameObjectManagerからの登録解除をする。
			m_screen.reset();
			Engine::Manager::GameObjectManager::Instance().ClearGameObjects();
		}
	} // namespace Scene
} // namespace Game
