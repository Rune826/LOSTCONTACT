//! @file TitleScene.cpp
//! @brief TitleSceneの実装

#include "TitleScene.h"

#include "../../Component/TitleScreen/TitleScreen.h"
#include "../../Prefab/PrefabValues/PrefabValues.h"
#include "../../../Engine/Reflection/JsonPropertyVisitor/JsonPropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/GameObjectManager/GameObjectManager.h"

namespace Game {
	namespace Scene {
		namespace {
			//! Prefabs.jsonで、タイトル画面の調整値を置く種類の名前。
			constexpr const char* TitleKind = "Title";
		}

		//----------------------------------------------------------------------------
		//! 何も持たないタイトル画面を作る。物はInitで作る。
		//----------------------------------------------------------------------------
		TitleScene::TitleScene() noexcept = default;
		//----------------------------------------------------------------------------
		//! タイトル画面を破棄する。
		//! @detail GameObjectの定義が要るので、.hではなくここで定義する。
		//----------------------------------------------------------------------------
		TitleScene::~TitleScene() = default;

		//----------------------------------------------------------------------------
		//! TitleScreenを持つ物を1つ作り、Prefabs.jsonの種類「Title」の調整値を読ませる。
		//----------------------------------------------------------------------------
		void TitleScene::Init()
		{
			m_screen = std::make_unique<Engine::GameObject>();
			m_screen->SetName("タイトル画面");
			m_screen->SetKind(TitleKind);
			m_screen->AddComponent<Component::TitleScreen>();

			// 調整値（明滅の間隔など）。無いキーはコードの初期値のまま。
			Prefab::PrefabValues& prefabValues = Prefab::PrefabValues::Instance();
			prefabValues.EnsureLoaded();
			const Engine::Reflection::Json& kindValues = prefabValues.GetKindValues();
			const auto kind = kindValues.find(TitleKind);
			if (kind != kindValues.end()) {
				Engine::Reflection::ReadObjectValues(*m_screen, *kind, Engine::Reflection::PropertyScopeFilter::KindOnly);
			}
		}

		//----------------------------------------------------------------------------
		//! 全部のGameObjectを更新する。
		//----------------------------------------------------------------------------
		void TitleScene::Update(float deltaTime)
		{
			Engine::Manager::GameObjectManager::Instance().Update(deltaTime);
		}

		//----------------------------------------------------------------------------
		//! 何も描かない。
		//----------------------------------------------------------------------------
		void TitleScene::Draw()
		{
			// 3Dで描く物は無い。絵は全部、ゲームUI（TitleScreenがGameUIへ登録した描画）で描く。
		}

		//----------------------------------------------------------------------------
		//! TitleScreenを持つ物を破棄し、GameObjectの一覧を空にする。
		//----------------------------------------------------------------------------
		void TitleScene::Uninit()
		{
			// GameObjectのデストラクターがComponentのUninitと、GameObjectManagerからの登録解除をする。
			m_screen.reset();
			Engine::Manager::GameObjectManager::Instance().ClearGameObjects();
		}
	} // namespace Scene
} // namespace Game
