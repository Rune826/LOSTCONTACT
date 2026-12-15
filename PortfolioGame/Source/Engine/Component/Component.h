//! @file Component.h
//! @brief GameObjectへ機能を足すComponentの基底クラスと、描画パスの列挙

#pragma once

namespace Engine {
	// 前方宣言
	class GameObject;
	namespace Reflection {
		class PropertyVisitor;
	}
	namespace Component {
		// 前方宣言
		class Collider;

		//! 描画順を不透明物と半透明物に分けるための描画パス。
		//! @detail GameObjectManagerは全Opaqueを先に描き、その後でTransparentを描く。
		enum class RenderPass {
			Opaque,			//!< 不透明物。先に描く。
			Transparent,	//!< 半透明物。全Opaqueを描いた後に描く。
		};

		//! GameObjectへ機能を追加する基底クラス。所有権はGameObjectが持つ。
		//! @detail Ownerは非所有参照で、GameObjectより先にComponentが破棄される。
		class Component {
		public:
			Component() = default;
			virtual ~Component() = default;

			//--------------------------------------------------------------
			//! @name 更新の流れ
			//! @detail Init→Update→衝突解決→LateUpdate→Draw→Uninitの順で呼ばれる。派生クラスは必要な処理だけを上書きする。
			//--------------------------------------------------------------
			//!@{

			//! GameObjectへ追加された時に1回だけ行う初期化。
			//! @detail GameObject::AddComponentが、Ownerを設定した後、所有一覧へ加える前に呼ぶ。
			virtual void Init() {};
			//! 毎フレームの通常の更新。
			//! @param [in] deltaTime 前のフレームからの経過秒数
			virtual void Update(float deltaTime) {};
			//! 通常更新と衝突解決が終わったあとに行う更新。
			//! @param [in] deltaTime 前のフレームからの経過秒数
			virtual void LateUpdate(float deltaTime) {};
			//! 描く。GetRenderPassが返す描画パスの時にだけ呼ばれる。
			virtual void Draw() {};
			//! 終了処理。GameObjectの終了・破棄と、RemoveComponentで外される時に呼ばれる。
			virtual void Uninit() {};

			//!@}

			//! このComponentを描く描画パスを返す。
			//! @detail 通常のComponentは不透明描画で一度だけDrawされる。半透明の物は上書きしてTransparentを返す。
			//! @return 描く描画パス
			virtual RenderPass GetRenderPass() const noexcept {
				return RenderPass::Opaque;
			}

			//! 所有元のGameObjectを返す。
			//! @return 所有元GameObjectへの非所有ポインター。設定前はnullptr
			GameObject* GetOwner() const { return m_owner; }
			//! 所有元GameObjectを指すポインターそのものへの参照を返す。
			//! @return m_ownerへの参照
			GameObject*& GetOwnerRef() { return m_owner; }
			//! 所有元のGameObjectを設定する。GameObject::AddComponentが呼ぶ。
			//! @param [in] _owner 所有元のGameObject
			void SetOwner(GameObject* _owner) { m_owner = _owner; }

			//--------------------------------------------------------------
			//! @name 衝突の通知
			//! @detail GameObjectが受けた衝突イベントを、GameObjectがアクティブな各Componentへ転送する。
			//--------------------------------------------------------------
			//!@{

			//! 衝突が始まった時に呼ばれる。
			//! @param [in] _other 衝突した相手のCollider
			virtual void OnCollisionEnter(Collider* _other) {}
			//! 衝突が続いている間に呼ばれる。
			//! @param [in] _other 衝突している相手のCollider
			virtual void OnCollisionStay(Collider* _other) {}
			//! 衝突が終わった時に呼ばれる。
			//! @param [in] _other 離れた相手のCollider
			virtual void OnCollisionExit(Collider* _other) {}

			//! 衝突が始まった時と、続いている間に呼ばれる。
			//! @detail ColliderManagerが、OnCollisionEnter・OnCollisionStayのそれぞれの直後に続けて呼ぶ。
			//! @param [in] _other 衝突している相手のCollider
			virtual void OnCollision(Collider* _other) {}

			//!@}

			//! アクティブかどうかを設定する。
			//! @detail 非アクティブ中はUpdate・LateUpdate・Draw・衝突通知の対象から外れる。
			//! @param [in] _isActive trueでアクティブにする
			void SetActive(bool _isActive) { m_isActive = _isActive; }
			//! アクティブかどうかを返す。
			//! @retval true  アクティブ
			//! @retval false 非アクティブ（更新・描画・衝突通知の対象外）
			bool IsActive() const { return m_isActive; }

			//--------------------------------------------------------------
			//! @name エディタとシーンのJSON
			//--------------------------------------------------------------
			//!@{

			//! エディタとシーンのJSONで使う型名を返す。
			//! @detail nullptrを返すComponentは、インスペクターにもJSONにも出ない。
			//! 同じ型名はJSONのキーになるので、付けた後は変えない。
			//! @return 型名。エディタとJSONの対象にしない時はnullptr
			virtual const char* GetTypeName() const noexcept { return nullptr; }
			//! 持っている値を1つずつvisitorへ渡す。
			//! @detail インスペクターの表示、JSONへの書き出し、JSONからの読み込みを、この1つの関数で兼ねる（→ Reflection/PropertyVisitor.h）。
			//! 値を変えられた時の後始末もこの中で行う。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			virtual void Reflect(Reflection::PropertyVisitor& visitor) { (void)visitor; }
			//! シーンエディタが、このGameObjectの値を変えた直後に呼ぶ。
			//! @detail 値を変えるのは、インスペクター・ギズモ・元に戻す・モーションの確かめ。
			//! ゲームを止めている間はUpdate・LateUpdateが呼ばれないので、値から作り直す見た目（姿勢・手に持つ物など）は、
			//! ここで作り直して止まったままの画面へ出す。時間は進めない。
			virtual void OnEditorValuesChanged() {}

			//! エディタのギズモ（床の上のデバッグ描画）を描く。
			//! @detail Engine::Editor::Gizmos の関数だけで描く（→ Editor/Gizmos.h）。
			//! シーンエディタが、シーン窓（とプレイ中の表示を選んだ時は全画面）へ描く時に、全Componentへ呼ぶ。
			virtual void OnDrawGizmos() {}

			//! インスペクターとJSONから外すかを設定する。
			//! @detail trueにすると、型名があっても外す（人型の部位のModelRendererなど、他のComponentが動かす物）。
			//! @param [in] hidden trueで外す
			void SetEditorHidden(bool hidden) noexcept { m_isEditorHidden = hidden; }
			//! インスペクターとJSONから外しているかを返す。
			//! @retval true  外している
			//! @retval false 型名があれば出す
			bool IsEditorHidden() const noexcept { return m_isEditorHidden; }

			//!@}
		protected:
			GameObject* m_owner = nullptr; //!< 所有元GameObjectへの非所有ポインター。
			bool		m_isActive = true; //!< コンポーネントのアクティブ状態
			bool		m_isEditorHidden = false; //!< エディタとJSONから外すか
		};
	} // namespace Component
} // namespace Engine
