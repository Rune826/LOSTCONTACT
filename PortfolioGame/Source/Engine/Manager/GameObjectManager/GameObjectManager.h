//! @file GameObjectManager.h
//! @brief Sceneが所有するGameObjectを非所有で一覧にし、まとめて更新・描画するGameObjectManager

#pragma once
#include <algorithm>
#include <functional>
#include <vector>
#include "../../Utility/NonCopyable.h"

namespace Engine {
	// 前方宣言
	class GameObject;
	namespace Manager {
		//! Sceneが所有するGameObjectを非所有で一覧化し、一括更新・描画する。
		//! @detail 登録順はComponent間の更新順にも影響するため、Sceneの生成順を維持する。
		class GameObjectManager : public Engine::NonCopyable {
		public:
			//! GameObjectManagerのただ1つのインスタンスを返す。
			//! @return ただ1つのGameObjectManager
			static GameObjectManager& Instance()
			{
				static GameObjectManager instance;
				return instance;
			}

			//  全てのGameObjectを、登録順に更新する。
			//! @param [in] deltaTime 前のフレームからの秒数
			void Update(float deltaTime);
			//  衝突の解決の後に、全てのGameObjectのLateUpdateを登録順に呼ぶ。
			//! @param [in] deltaTime 前のフレームからの秒数
			void LateUpdate(float deltaTime);
			//  全てのGameObjectを、不透明 → 半透明の順で描く。
			void Draw();
			//  filterがtrueを返す物だけを、Drawと同じ順（不透明 → 半透明）で描く。
			//! @param [in] filter 描く物を選ぶ条件。空なら全部を描く。反射のプローブを撮る時に、動かない物だけを描くのに使う
			void Draw(const std::function<bool(GameObject&)>& filter);
			//  影を落とす物だけを描く。
			void DrawShadowCasters();
			//  影を落とす物のうち、filterがtrueを返した物だけを描く。
			//! @param [in] filter 描く物を選ぶ条件。空なら全部を描く。明かりごとの影で、その明かりに関係する物だけを描くのに使う
			void DrawShadowCasters(const std::function<bool(GameObject&)>& filter);

			//! GameObjectを一覧へ登録する。
			//! @detail GameObjectのコンストラクターから登録する。同じPointerは重複登録しない。
			//! @param [in] _obj 登録するGameObject（非所有）。nullptrなら何もしない
			void AddGameObject(GameObject* _obj) {
				if (_obj && std::find(m_gameObjects.begin(), m_gameObjects.end(), _obj) == m_gameObjects.end()) {
					m_gameObjects.emplace_back(_obj);
				}
			}

			//! GameObjectを一覧から外す。
			//! @detail GameObjectのデストラクターから呼び、破棄済みPointerを残さない。
			//! @param [in] _obj 外すGameObject。登録されていなければ何もしない
			void RemoveGameObject(GameObject* _obj) {
				m_gameObjects.erase(
					std::remove(m_gameObjects.begin(), m_gameObjects.end(), _obj),
					m_gameObjects.end()
				);
			}

			//! 生成順に並んだ全GameObject（非所有）を返す。
			//! @detail エディタのヒエラルキーが一覧を作るために使う。
			//! @return 登録中のGameObjectの一覧
			const std::vector<GameObject*>& GetGameObjects() const noexcept {
				return m_gameObjects;
			}

			//! GameObject一覧を全て削除する（GameObjectそのものは破棄しない）。
			void ClearGameObjects() {
				m_gameObjects.clear();
			}
		private:
			//! Instance()からのみ作れるよう、コンストラクターを非公開にする。
			GameObjectManager() = default;

			//! 登録中のGameObject（生成順）。
			//! @detail 所有権はScene側にあり、Managerは呼び出し用Pointerだけを保持する。
			std::vector<GameObject*> m_gameObjects;
		};
	} // namespace Manager
} // namespace Engine
