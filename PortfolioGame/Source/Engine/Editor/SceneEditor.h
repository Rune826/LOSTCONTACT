#pragma once

#include <string>
#include <string_view>

#include "../Utility/CommonTypes.h"
#include "../Utility/NonCopyable.h"

namespace Engine {
	class GameObject;

	namespace Editor {
		// シーンエディタが、今のSceneへ頼む処理。Sceneが実装し、Initで登録してUninitで外す。
		// エディタはGameObjectの一覧と各ComponentのReflectだけを見るので、ゲーム固有の組み立てや保存先はここへ任せる。
		class ISceneEditorHost {
		public:
			virtual ~ISceneEditorHost() = default;

			// ヒエラルキーの見出しに出す、種類の表示名。
			virtual const char* GetKindLabel(std::string_view kind) const = 0;
			// 保存データから作ったSceneか。falseの時は編集できない（検証用の部屋など）。
			virtual bool CanEdit() const = 0;
			// 今のSceneの値を保存データへ写す。includeInstanceValuesがtrueなら、1体ごとの置き方も写す。
			virtual void CaptureScene(bool includeInstanceValues) = 0;
			// 保存データからSceneを作り直すよう予約する（次のフレームの冒頭で作り直される）。
			virtual void RequestRebuild() = 0;
			// 保存データをファイルへ書く。先にCaptureSceneを呼んでおく。
			virtual bool SaveScene() = 0;
			// 保存していない変更を捨てて、ファイルから読み直す。作り直しはRequestRebuildで別に頼む。
			virtual bool RevertScene() = 0;
			virtual bool HasUnsavedChanges() const = 0;
			virtual void MarkChanged() = 0;
		};

		// Unity風のシーンエディタ（Debugビルドだけで使う）。ImGuiで、ヒエラルキー（種類ごとの一覧）と
		// インスペクター（Component::Reflectの値）を出し、編集モードでは自由カメラ・クリック選択・ギズモで物を動かせる。
		//
		// F2 編集モードの出入り：入る時と出る時に、保存データからSceneを作り直す（Unityの再生ボタンと同じ考え）。
		//    編集モード中はゲームの進行が止まり（Game::Update）、ここで変えた置き方が保存データになる。
		// F3 窓の出し入れ：プレイ中も出せるが、変えられるのは種類ごとの調整値だけ（位置などは実行中の状態なので表示のみ）。
		//
		// GameObjectへのポインターはフレームをまたいで持たず、選択は名前で覚えて毎フレーム引き直す
		// （Sceneの作り直しで全GameObjectが入れ替わるため）。
		class SceneEditor final : public NonCopyable {
		public:
			static SceneEditor& Instance()
			{
				static SceneEditor instance;
				return instance;
			}

			// Sceneが自分を登録する。nullptrで外す。登録が無い間、エディタは何もしない。
			void SetHost(ISceneEditorHost* host) noexcept;

			bool IsEditMode() const noexcept { return m_isEditMode; }

			// 3D描画の前（Renderer::Beginの後）に呼ぶ。編集モード中は自由カメラの行列をRendererへ渡し、それ以外は上書きを外す。
			void ApplyCamera();
			// ImGuiのフレームの中（DebugUI::Render）で呼ぶ。キー操作・窓・ギズモ・選択をまとめて処理する。
			void Draw();

		private:
			SceneEditor() = default;

			void HandleShortcuts();
			void ToggleEditMode();
			void Save();
			void InitializeCameraFromCurrentView();
			void UpdateCamera();
			void RebuildCameraMatrices();
			void FocusOn(const Vector3& target);

			GameObject* FindSelected() const;
			void Select(const std::string& name, bool revealInHierarchy);

			void DrawToolbar();
			void DrawHierarchy(GameObject* selected);
			void DrawInspector(GameObject* selected);
			void DrawSelectionOutline(GameObject& selected);
			// 選んだ物の地点の並び（巡回路）を描き、地点のクリックを処理する。地点をクリックしたらtrue。
			bool DrawWorldPoints(GameObject& selected);
			void HandleGizmo(GameObject* selected);
			void HandlePicking();
			// 同じ種類の全GameObjectへ、sourceの種類ごとの調整値を写す。
			void PropagateKindValues(GameObject& source);
			void SetStatus(std::string message);

			// ワールド座標を画面の座標へ。カメラの後ろ・描画範囲の外ならfalse。
			bool ProjectToScreen(const Vector3& world, float& outX, float& outY) const;

			ISceneEditorHost* m_host = nullptr;	// 今のScene。所有権は持たない。
			bool m_isEditMode = false;
			bool m_isPanelVisible = false;
			std::string m_selectedName;			// 選んでいるGameObjectの名前。空なら選択なし。
			int m_selectedPoint = -1;			// 選んでいる地点の番号。-1ならGameObject本体。
			bool m_shouldRevealSelection = false;	// 次にヒエラルキーを描く時、選んだ物まで開いてスクロールする。
			int m_gizmoOperation = 0;			// 0=移動、1=回転、2=拡縮
			bool m_isGizmoLocal = false;
			bool m_isLooking = false;			// 右ドラッグで見回している途中か。
			bool m_isPanning = false;			// 中ドラッグで平行移動している途中か。
			char m_filter[64] = "";

			// 自由カメラ。向きは+Zを0として+Xへ回すと正のYawと、上向きが正のPitch（ラジアン）。
			Vector3 m_cameraPosition = Vector3(0.0f, 300.0f, -300.0f);
			float m_cameraYaw = 0.0f;
			float m_cameraPitch = -0.6f;
			Matrix4x4 m_view = Matrix4x4::Identity;
			Matrix4x4 m_projection = Matrix4x4::Identity;

			std::string m_status;
			float m_statusSeconds = 0.0f;
		};
	} // namespace Editor
} // namespace Engine
