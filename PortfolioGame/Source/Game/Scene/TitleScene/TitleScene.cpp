#include "TitleScene.h"

#include "../../Component/TitleScreen/TitleScreen.h"
#include "../../Prefab/PrefabValues/PrefabValues.h"
#include "../../../Engine/Reflection/JsonPropertyVisitor/JsonPropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/GameObjectManager/GameObjectManager.h"

namespace Game {
	namespace Scene {
		namespace {
			// Prefabs.jsonで、タイトル画面の調整値を置く種類の名前。
			constexpr const char* TitleKind = "Title";
		}

		TitleScene::TitleScene() noexcept = default;
		TitleScene::~TitleScene() = default;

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

		void TitleScene::Update(float deltaTime)
		{
			Engine::Manager::GameObjectManager::Instance().Update(deltaTime);
		}

		void TitleScene::Draw()
		{
			// 3Dで描く物は無い。絵は全部、ゲームUI（TitleScreenがGameUIへ登録した描画）で描く。
		}

		void TitleScene::Uninit()
		{
			// GameObjectのデストラクターがComponentのUninitと、GameObjectManagerからの登録解除をする。
			m_screen.reset();
			Engine::Manager::GameObjectManager::Instance().ClearGameObjects();
		}
	} // namespace Scene
} // namespace Game
