#pragma once
#include <algorithm>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include "../Component/Component.h"

namespace Engine {
	// 複数のComponentをunique_ptrで所有し、更新・描画・衝突通知をまとめて転送する単位。
	// 自身の所有権はScene側が持ち、GameObjectManagerは非所有ポインターだけを管理する。
	class GameObject {
	public:
		GameObject();
		virtual ~GameObject();

		// Componentを生成してOwnerを設定し、Initまで完了してから所有一覧へ追加する。
		template <typename T, typename... Args>
		T* AddComponent(Args&&... args) {
			// TがComponentを継承しているか確認
			static_assert(std::is_base_of<Component::Component, T>::value, "TはComponentクラスを継承していません");
			// 指定された型のコンポーネントを生成
			std::unique_ptr<T> component = std::make_unique<T>(std::forward<Args>(args)...);
			// このオブジェクトを所有者として設定
			component->SetOwner(this);
			// コンポーネントの初期化処理を呼び出す
			component->Init();
			// 追加したコンポーネントを返すためにポインタを保持
			T* componentPtr = component.get();
			// コンポーネント一覧に追加
			m_components.push_back(std::move(component));
			// 追加したコンポーネントを返す
			return componentPtr;
		}

		// 派生型を含め、追加順で最初に見つかったComponentを返す。
		template <typename T>
		T* GetComponent() const {
			// 登録されているコンポーネントを順番に確認
			for (const auto& comp : m_components) {
				// 指定された型に変換できるか確認
				if (T* castedComp = dynamic_cast<T*>(comp.get())) {
					// 見つかったコンポーネントを返す
					return castedComp;
				}
			}
			// 見つからなかった場合はnullptrを返す
			return nullptr;
		}

		template <typename T>
		void RemoveComponent() {
			// 指定された型へ変換できる全Componentを、Uninitしてから削除する。
			for (auto component = m_components.begin(); component != m_components.end();) {
				if (dynamic_cast<T*>(component->get())) {
					(*component)->Uninit();
					component = m_components.erase(component);
				}
				else {
					++component;
				}
			}
		}

		// 追加順に並んだ全Component。エディタとシーンのJSONが値を読み書きするために使う。
		const std::vector<std::unique_ptr<Component::Component>>& GetComponents() const noexcept {
			return m_components;
		}

		// エディタのヒエラルキーとシーンのJSONで使う名前と種類。
		// 名前は1体ごと（「鬼A」「壁_012」）、種類はどの組み立て方で作ったか（"Enemy"、"Wall"）。
		// どちらも空なら、エディタとJSONの対象にならない（自己検証用の箱など）。
		void SetName(std::string name) { m_name = std::move(name); }
		const std::string& GetName() const noexcept { return m_name; }
		void SetKind(std::string kind) { m_kind = std::move(kind); }
		const std::string& GetKind() const noexcept { return m_kind; }

		// trueなら、Transformを他の値が決める（鬼は巡回路の最初の地点、カメラは主人公への追従）。
		// エディタはTransformを直接動かさせず、JSONにもTransformを書かない。
		void SetTransformDerived(bool derived) noexcept { m_isTransformDerived = derived; }
		bool IsTransformDerived() const noexcept { return m_isTransformDerived; }

		// 各処理はComponentの追加順、Uninitだけは依存関係を戻すため逆順で呼ぶ。
		void Init() {};
		void Update(float deltaTime);
		void LateUpdate(float deltaTime);
		void Draw();
		void Draw(Component::RenderPass renderPass);
		void Uninit();

		// 衝突イベントの通知
		virtual void OnCollisionEnter(Component::Collider* _other)
		{
			for (const auto& comp : m_components) {
				if (comp->IsActive()) {
					comp->OnCollisionEnter(_other);
				}
			}
		}

		virtual void OnCollisionStay(Component::Collider* _other)
		{
			for (const auto& comp : m_components) {
				if (comp->IsActive()) {
					comp->OnCollisionStay(_other);
				}
			}
		}

		virtual void OnCollisionExit(Component::Collider* _other)
		{
			for (const auto& comp : m_components) {
				if (comp->IsActive()) {
					comp->OnCollisionExit(_other);
				}
			}
		}

		virtual void OnCollision(Component::Collider* _other)
		{
			for (const auto& comp : m_components) {
				if (comp->IsActive()) {
					comp->OnCollision(_other);
				}
			}
		}
	private:
		// unique_ptrの並びが更新順・描画順・逆順破棄の基準になる。
		std::vector<std::unique_ptr<Component::Component>> m_components;
		std::string m_name;
		std::string m_kind;
		bool m_isTransformDerived = false;
	};
} // namespace Engine
