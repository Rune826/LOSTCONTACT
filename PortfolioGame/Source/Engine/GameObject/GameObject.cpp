#include "GameObject.h"
#include "../Manager/GameObjectManager/GameObjectManager.h"

namespace Engine {
	GameObject::GameObject()
	{
		// 生成したGameObjectをManagerへ登録し、Sceneからまとめて更新・描画できるようにする
		Manager::GameObjectManager::Instance().AddGameObject(this);
	}

	void GameObject::Update(float deltaTime)
	{
		// 追加順を維持し、先に追加した依存元Componentから更新する。
		for (const auto& component : m_components) {
			if (component->IsActive()) {
				component->Update(deltaTime);
			}
		}
	}

	void GameObject::LateUpdate(float deltaTime)
	{
		// 衝突解決後のTransformを使いたいComponentを更新する。
		for (const auto& component : m_components) {
			if (component->IsActive()) {
				component->LateUpdate(deltaTime);
			}
		}
	}

	void GameObject::Draw()
	{
		// 単体描画でも不透明→半透明の順を守る。通常はManagerがScene全体でPassを分ける。
		Draw(Component::RenderPass::Opaque);
		Draw(Component::RenderPass::Transparent);
	}

	void GameObject::Draw(Component::RenderPass renderPass)
	{
		// 指定された描画パスに属するアクティブなComponentだけを描画する。
		for (const auto& component : m_components) {
			if (component->IsActive() &&
				component->GetRenderPass() == renderPass) {
				component->Draw();
			}
		}
	}

	void GameObject::Uninit()
	{
		// 後から追加された利用側が先に参照を手放せるよう、追加順と逆に終了する。
		for (auto component = m_components.rbegin(); component != m_components.rend(); ++component) {
			(*component)->Uninit();
		}
		m_components.clear();
	}

	GameObject::~GameObject()
	{
		Uninit();
		// 破棄済みオブジェクトをManagerが参照しないよう、一覧から取り除く。
		Manager::GameObjectManager::Instance().RemoveGameObject(this);
	}
} // namespace Engine

