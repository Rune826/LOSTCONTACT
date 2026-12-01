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

		// 描画順を不透明物と半透明物に分けるための描画パス。
		// GameObjectManagerは全Opaqueを先に描き、その後でTransparentを描く。
		enum class RenderPass {
			Opaque,
			Transparent,
		};

		// GameObjectへ機能を追加する基底クラス。所有権はGameObjectが持つ。
		// Ownerは非所有参照で、GameObjectより先にComponentが破棄される。
		class Component {
		public:
			Component() = default;
			virtual ~Component() = default;

			// Init→Update→衝突解決→LateUpdate→Draw→Uninitの順で必要な処理だけを上書きする。
			virtual void Init() {};
			virtual void Update(float deltaTime) {};
			virtual void LateUpdate(float deltaTime) {};	// 通常更新と衝突解決が終わったあとに行う更新。
			virtual void Draw() {};
			virtual void Uninit() {};

			// 通常のComponentは不透明描画で一度だけDrawされる。
			virtual RenderPass GetRenderPass() const noexcept {
				return RenderPass::Opaque;
			}

			// オーナーの取得・設定
			GameObject* GetOwner() const { return m_owner; }
			GameObject*& GetOwnerRef() { return m_owner; }
			void SetOwner(GameObject* _owner) { m_owner = _owner; }

			// GameObjectが受けた衝突イベントを、アクティブな各Componentへ転送する。
			virtual void OnCollisionEnter(Collider* _other) {}
			virtual void OnCollisionStay(Collider* _other) {}
			virtual void OnCollisionExit(Collider* _other) {}

			virtual void OnCollision(Collider* _other) {}

			// 非アクティブ中はUpdate・LateUpdate・Draw・衝突通知の対象から外れる。
			void SetActive(bool _isActive) { m_isActive = _isActive; }
			bool IsActive() const { return m_isActive; }

			// エディタとシーンのJSONで使う型名。nullptrを返すComponentは、インスペクターにもJSONにも出ない。
			// 同じ型名はJSONのキーになるので、付けた後は変えない。
			virtual const char* GetTypeName() const noexcept { return nullptr; }
			// 持っている値を1つずつvisitorへ渡す。インスペクターの表示、JSONへの書き出し、JSONからの読み込みを
			// この1つの関数で兼ねる（→ Reflection/PropertyVisitor.h）。値を変えられた時の後始末もこの中で行う。
			virtual void Reflect(Reflection::PropertyVisitor& visitor) { (void)visitor; }
			// シーンエディタが、このGameObjectの値を変えた直後に呼ぶ（インスペクター・ギズモ・元に戻す・モーションの確かめ）。
			// ゲームを止めている間はUpdate・LateUpdateが呼ばれないので、値から作り直す見た目（姿勢・手に持つ物など）は、
			// ここで作り直して止まったままの画面へ出す。時間は進めない。
			virtual void OnEditorValuesChanged() {}

			// エディタのギズモ（床の上のデバッグ描画）を描く。Engine::Editor::Gizmos の関数だけで描く（→ Editor/Gizmos.h）。
			// シーンエディタが、シーン窓（とプレイ中の表示を選んだ時は全画面）へ描く時に、全Componentへ呼ぶ。
			virtual void OnDrawGizmos() {}

			// trueにすると、型名があってもインスペクターとJSONから外す（人型の部位のModelRendererなど、他のComponentが動かす物）。
			void SetEditorHidden(bool hidden) noexcept { m_isEditorHidden = hidden; }
			bool IsEditorHidden() const noexcept { return m_isEditorHidden; }
		protected:
			GameObject* m_owner = nullptr; // 所有元GameObjectへの非所有ポインター。
			bool		m_isActive = true; // コンポーネントのアクティブ状態
			bool		m_isEditorHidden = false; // エディタとJSONから外すか
		};
	} // namespace Component
} // namespace Engine
