#pragma once
#include <algorithm>
#include <functional>
#include <vector>
#include "../../Utility/NonCopyable.h"

namespace Engine {
	// 前方宣言
	class GameObject;
	namespace Manager {
		// Sceneが所有するGameObjectを非所有で一覧化し、一括更新・描画する。
		// 登録順はComponent間の更新順にも影響するため、Sceneの生成順を維持する。
		class GameObjectManager : public Engine::NonCopyable {
		public:
			// GameObjectのインスタンスを取得するための静的メソッド
			static GameObjectManager& Instance()
			{
				static GameObjectManager instance;
				return instance;
			}

			void Update(float deltaTime);
			void LateUpdate(float deltaTime);
			void Draw();
			// filterがtrueを返す物だけを、Draw と同じ順（不透明 → 半透明）で描く（反射のプローブを撮る時に、動かない物だけを描く）。
			void Draw(const std::function<bool(GameObject&)>& filter);
			// 影を落とす物だけを描く（不透明の描画だけ。半透明の物・粒子は影を落とさない）。
			// Renderer::BeginShadowPass と EndShadowPass の間で呼ぶ。
			void DrawShadowCasters();
			// filterがtrueを返した物だけを描く（明かりごとの影で、その明かりに関係する物だけを描くために使う）。
			void DrawShadowCasters(const std::function<bool(GameObject&)>& filter);

			// GameObjectのコンストラクターから登録する。同じPointerは重複登録しない。
			void AddGameObject(GameObject* _obj) {
				if (_obj && std::find(m_gameObjects.begin(), m_gameObjects.end(), _obj) == m_gameObjects.end()) {
					m_gameObjects.emplace_back(_obj);
				}
			}

			// GameObjectのデストラクターから呼び、破棄済みPointerを残さない。
			void RemoveGameObject(GameObject* _obj) {
				m_gameObjects.erase(
					std::remove(m_gameObjects.begin(), m_gameObjects.end(), _obj),
					m_gameObjects.end()
				);
			}

			// 生成順に並んだ全GameObject（非所有）。エディタのヒエラルキーが一覧を作るために使う。
			const std::vector<GameObject*>& GetGameObjects() const noexcept {
				return m_gameObjects;
			}

			// GameObject一覧を全て削除
			void ClearGameObjects() {
				m_gameObjects.clear();
			}
		private:
			// デフォルトコンストラクタ
			GameObjectManager() = default;

			// 所有権はScene側にあり、Managerは呼び出し用Pointerだけを保持する。
			std::vector<GameObject*> m_gameObjects;
		};
	} // namespace Manager
} // namespace Engine
