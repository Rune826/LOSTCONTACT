//! @file ClearScene.cpp
//! @brief ClearSceneの実装

#include "ClearScene.h"

#include "../../Component/ClearScreen/ClearScreen.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/GameObjectManager/GameObjectManager.h"

namespace Game {
	namespace Scene {
		//----------------------------------------------------------------------------
		//! 何も持たないクリア画面を作る。物はInitで作る。
		//----------------------------------------------------------------------------
		ClearScene::ClearScene() noexcept = default;
		//----------------------------------------------------------------------------
		//! クリア画面を破棄する。
		//! @detail GameObjectの定義が要るので、.hではなくここで定義する。
		//----------------------------------------------------------------------------
		ClearScene::~ClearScene() = default;

		//----------------------------------------------------------------------------
		//! ClearScreenを持つ物を1つ作る。
		//----------------------------------------------------------------------------
		void ClearScene::Init()
		{
			m_screen = std::make_unique<Engine::GameObject>();
			m_screen->SetName("クリア画面");
			m_screen->SetKind("Clear");
			m_screen->AddComponent<Component::ClearScreen>();
		}

		//----------------------------------------------------------------------------
		//! 全部のGameObjectを更新する。
		//----------------------------------------------------------------------------
		void ClearScene::Update(float deltaTime)
		{
			Engine::Manager::GameObjectManager::Instance().Update(deltaTime);
		}

		//----------------------------------------------------------------------------
		//! 何も描かない。
		//----------------------------------------------------------------------------
		void ClearScene::Draw()
		{
			// 3Dで描く物は無い。絵は全部、ゲームUI（ClearScreenがGameUIへ登録した描画）で描く。
		}

		//----------------------------------------------------------------------------
		//! ClearScreenを持つ物を破棄し、GameObjectの一覧を空にする。
		//----------------------------------------------------------------------------
		void ClearScene::Uninit()
		{
			// GameObjectのデストラクターがComponentのUninitと、GameObjectManagerからの登録解除をする。
			m_screen.reset();
			Engine::Manager::GameObjectManager::Instance().ClearGameObjects();
		}
	} // namespace Scene
} // namespace Game
