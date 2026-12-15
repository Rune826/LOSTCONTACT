//! @file GameObject.h
//! @brief Componentを所有し、更新・描画・衝突通知をまとめて転送するGameObject

#pragma once
#include <algorithm>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include "../Component/Component.h"

namespace Engine {
	//! 複数のComponentをunique_ptrで所有し、更新・描画・衝突通知をまとめて転送する単位。
	//! @detail 自身の所有権はScene側が持ち、GameObjectManagerは非所有ポインターだけを管理する。
	class GameObject {
	public:
		//  作ったGameObjectをGameObjectManagerへ登録する。
		GameObject();
		//  全Componentを終了し、GameObjectManagerの一覧から外す。
		virtual ~GameObject();

		//! Componentを生成してOwnerを設定し、Initまで完了してから所有一覧へ追加する。
		//! @tparam T    追加するComponentの型。Component::Componentを継承している事
		//! @tparam Args Tのコンストラクターへ渡す引数の型
		//! @param [in] args Tのコンストラクターへそのまま渡す引数
		//! @return 追加したComponent。所有はこのGameObjectが持つ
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

		//! 派生型を含め、追加順で最初に見つかったComponentを返す。
		//! @tparam T 探すComponentの型
		//! @return 見つかったComponent。無ければnullptr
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

		//! 指定された型へ変換できる全Componentを、Uninitしてから削除する。
		//! @tparam T 削除するComponentの型。派生型も削除する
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

		//! 追加順に並んだ全Componentを返す。
		//! @detail エディタとシーンのJSONが値を読み書きするために使う。
		//! @return 所有しているComponentの一覧（追加順）
		const std::vector<std::unique_ptr<Component::Component>>& GetComponents() const noexcept {
			return m_components;
		}

		//--------------------------------------------------------------
		//! @name エディタとシーンのJSON
		//! @detail エディタのヒエラルキーとシーンのJSONで使う名前と種類。
		//! 名前は1体ごと（「ロッカー_001」「壁_012」）、種類はどの組み立て方で作ったか（"Enemy"、"Wall"）。
		//! 名前が空ならエディタに出ず、名前と種類のどちらかが空ならJSONへ保存しない（自己検証用の箱など）。
		//--------------------------------------------------------------
		//!@{

		//! 1体ごとの名前を設定する（「ロッカー_001」「壁_012」）。
		//! @param [in] name 名前
		void SetName(std::string name) { m_name = std::move(name); }
		//! 1体ごとの名前を返す。
		//! @return 名前。設定していなければ空
		const std::string& GetName() const noexcept { return m_name; }
		//! どの組み立て方で作ったかの種類を設定する（"Enemy"、"Wall"）。
		//! @param [in] kind 種類
		void SetKind(std::string kind) { m_kind = std::move(kind); }
		//! どの組み立て方で作ったかの種類を返す。
		//! @return 種類。設定していなければ空
		const std::string& GetKind() const noexcept { return m_kind; }

		//! Transformを他の値が決めるかを設定する。
		//! @detail trueなら、Transformを他の値が決める（Enemyは巡回路の最初の地点、カメラはPlayerへの追従）。
		//! エディタはTransformを直接動かさせず、JSONにもTransformを書かない。
		//! @param [in] derived trueで、Transformを他の値が決める物にする
		void SetTransformDerived(bool derived) noexcept { m_isTransformDerived = derived; }
		//! Transformを他の値が決めるかを返す。
		//! @retval true  他の値が決める。エディタで動かさず、JSONにも書かない
		//! @retval false エディタで動かせて、JSONにも書く
		bool IsTransformDerived() const noexcept { return m_isTransformDerived; }

		//!@}

		//--------------------------------------------------------------
		//! @name 更新の流れ
		//! @detail 各処理はComponentの追加順、Uninitだけは依存関係を戻すため逆順で呼ぶ。
		//--------------------------------------------------------------
		//!@{

		//! 何もしない。Componentの初期化は、AddComponentが1つ追加するたびに済ませる。
		void Init() {};
		//  アクティブなComponentを追加順に更新する。
		//! @param [in] deltaTime 前のフレームからの経過秒数
		void Update(float deltaTime);
		//  衝突解決の後に、アクティブなComponentのLateUpdateを追加順に呼ぶ。
		//! @param [in] deltaTime 前のフレームからの経過秒数
		void LateUpdate(float deltaTime);
		//  このGameObjectだけを、不透明→半透明の順で描く。
		void Draw();
		//  指定された描画パスに属するアクティブなComponentだけを描く。
		//! @param [in] renderPass 描く描画パス
		void Draw(Component::RenderPass renderPass);
		//  全Componentを追加順と逆に終了し、所有一覧を空にする。
		void Uninit();

		//!@}

		//--------------------------------------------------------------
		//! @name 衝突イベントの通知
		//! @detail ColliderManagerから受けた衝突イベントを、アクティブな各Componentへ追加順に転送する。
		//--------------------------------------------------------------
		//!@{

		//! 衝突が始まった事を、アクティブな各Componentへ伝える。
		//! @param [in] _other 衝突した相手のCollider
		virtual void OnCollisionEnter(Component::Collider* _other)
		{
			for (const auto& comp : m_components) {
				if (comp->IsActive()) {
					comp->OnCollisionEnter(_other);
				}
			}
		}

		//! 衝突が続いている事を、アクティブな各Componentへ伝える。
		//! @param [in] _other 衝突している相手のCollider
		virtual void OnCollisionStay(Component::Collider* _other)
		{
			for (const auto& comp : m_components) {
				if (comp->IsActive()) {
					comp->OnCollisionStay(_other);
				}
			}
		}

		//! 衝突が終わった事を、アクティブな各Componentへ伝える。
		//! @param [in] _other 離れた相手のCollider
		virtual void OnCollisionExit(Component::Collider* _other)
		{
			for (const auto& comp : m_components) {
				if (comp->IsActive()) {
					comp->OnCollisionExit(_other);
				}
			}
		}

		//! 衝突が始まった時と続いている間に、アクティブな各ComponentのOnCollisionを呼ぶ。
		//! @detail ColliderManagerが、OnCollisionEnter・OnCollisionStayのそれぞれの直後に続けて呼ぶ。
		//! @param [in] _other 衝突している相手のCollider
		virtual void OnCollision(Component::Collider* _other)
		{
			for (const auto& comp : m_components) {
				if (comp->IsActive()) {
					comp->OnCollision(_other);
				}
			}
		}

		//!@}
	private:
		//! 所有しているComponent（追加順）。
		//! @detail unique_ptrの並びが更新順・描画順・逆順破棄の基準になる。
		std::vector<std::unique_ptr<Component::Component>> m_components;
		std::string m_name;						//!< 1体ごとの名前。空ならエディタにもJSONにも出ない
		std::string m_kind;						//!< どの組み立て方で作ったかの種類。空ならJSONへ保存しない
		bool m_isTransformDerived = false;		//!< trueなら、Transformを他の値が決める
	};
} // namespace Engine
