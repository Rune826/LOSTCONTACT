#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "EditHistory.h"
#include "JsonPropertyVisitor.h"
#include "../Renderer/Renderer.h"
#include "../Utility/CommonTypes.h"
#include "../Utility/NonCopyable.h"
#include "../../Library/Imgui/imgui.h"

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
			// 編集できるSceneか。falseの時は値を変えられず、保存もしない（読み取り専用のマップなど）。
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

		// Unity風のシーンエディタ（Debugビルドだけで使う）。F1（またはツールバーの再生ボタン）で出し入れする。
		//
		// 出している間（編集モード）はゲームの進行が止まり（Game::Update）、3Dは画像（RenderTarget）へ描いて
		// ドッキングできる「シーン」の窓に表示する。他に「ヒエラルキー」「インスペクター」「コンソール」の窓と、
		// メインメニュー・ツールバー・ステータスバーを出す。出し入れのたびに、保存データからSceneを作り直す
		// （Unityの再生ボタンと同じ考え。プレイ中に動いた位置は保存しない）。
		// 消している間（プレイ中）は、今までどおり全画面でプレイする。ギズモの「プレイ中も表示」を選んでいれば、ギズモだけ重ねる。
		//
		// GameObjectへのポインターはフレームをまたいで持たず、選択は名前で覚えて毎フレーム引き直す
		// （Sceneの作り直しで全GameObjectが入れ替わるため）。元に戻す・やり直すの履歴も名前で物を引く。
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

			// 持っている描画先（GPUの物）を手放す。Game::UninitでRendererを破棄する前に呼ぶ。
			void ReleaseResources() noexcept { m_sceneView.Target.Release(); }

			// 窓を閉じてよいか。保存していない変更があれば、保存するか尋ねる
			// （はい：保存して閉じる / いいえ：捨てて閉じる / キャンセル・保存の失敗：閉じない）。
			bool ConfirmClose();

			// 編集モード中の3D描画（Game::Drawから、Renderer::Beginの後で呼ぶ）。
			// 「シーン」の窓が見えていれば、その画像へ自由カメラでdrawSceneを描き、
			// 最後にBackBufferへ戻してエディタの背景色で消す。
			void RenderViews(const std::function<void()>& drawScene);
			// ImGuiのフレームの中（DebugUI::Render）で呼ぶ。キー操作・窓・ギズモ・選択をまとめて処理する。
			void Draw();

		private:
			// ツール（Unityと同じQ・W・E・R）。
			enum class Tool {
				View,	// 手：左ドラッグで視点を平行移動する
				Move,
				Rotate,
				Scale,
			};

			// 3Dを映す窓（シーン）。画像の大きさは前のフレームの窓の大きさで決める。
			struct View {
				RenderTarget Target;
				ImVec2 ImagePosition = ImVec2(0.0f, 0.0f);	// 画像を描いた画面上の位置
				ImVec2 ImageSize = ImVec2(0.0f, 0.0f);
				ImVec2 RequestedSize = ImVec2(0.0f, 0.0f);	// 窓の中で画像に使える大きさ（次のフレームの描画先の大きさ）
				bool IsVisible = false;						// 窓が開いていて、タブが選ばれているか
				bool IsHovered = false;						// マウスが画像の上にあるか
			};

			SceneEditor() = default;

			// --- 中核（SceneEditor.cpp） ---
			void HandleShortcuts();
			void ToggleEditMode();
			void Save();
			void Revert();
			void Undo();
			void Redo();
			void ApplyRecord(const EditRecord& record, const Json& values, const char* verb);
			void BeginEditTracking(GameObject* selected);
			void EndEditTracking();
			void CommitPendingEdit();
			void MarkEdited(const char* label);
			// 物の今の値を「変更前」として控える。
			void TakeSnapshot(GameObject& object);

			void InitializeCameraFromCurrentView();
			void UpdateSceneCamera();
			void RebuildCameraMatrices();
			Vector3 GetCameraForward() const noexcept;
			void FocusOn(const Vector3& target);

			GameObject* FindObject(const std::string& name) const;
			GameObject* FindSelected() const { return FindObject(m_selectedName); }
			void Select(const std::string& name, bool revealInHierarchy);
			void ClearSelection();

			void DrawSceneOverlays(GameObject* selected);
			void DrawGizmos(const ImVec2& position, const ImVec2& size, ImDrawList* drawList,
				const Matrix4x4& view, const Matrix4x4& projection);
			void DrawSelectionOutline(GameObject& selected);
			bool DrawWorldPoints(GameObject& selected);
			void HandleGizmo(GameObject* selected);
			void HandlePicking();
			// マウスがギズモの上にあるか（ギズモを描いた時だけ）。
			bool IsOverGizmo() const;
			void PropagateKindValues(GameObject& source);
			bool ProjectToScene(const Vector3& world, ImVec2& outScreen) const;
			void SetStatus(std::string message);

			// --- 窓（EditorPanels.cpp） ---
			void DrawMainMenu();
			void DrawToolbar();
			void DrawStatusBar();
			void DrawDockSpace();
			void BuildDefaultLayout(ImGuiID dockSpaceId, const ImVec2& size);
			void DrawHierarchy(GameObject* selected);
			void DrawSceneWindow(GameObject* selected);
			void DrawConsole();
			// 窓の中に、使える大きさいっぱいの画像を描く。描いた位置と大きさをviewへ書く。
			static void DrawViewImage(View& view, const ImVec2& available);

			// --- インスペクター（EditorInspector.cpp） ---
			void DrawInspector(GameObject* selected);

			ISceneEditorHost* m_host = nullptr;	// 今のScene。所有権は持たない。
			bool m_isEditMode = false;

			// 窓の表示。
			bool m_showHierarchy = true;
			bool m_showInspector = true;
			bool m_showScene = true;
			bool m_showConsole = true;
			bool m_shouldResetLayout = false;
			bool m_shouldFocusScene = false;

			// 選択。
			std::string m_selectedName;			// 選んでいるGameObjectの名前。空なら選択なし。
			int m_selectedPoint = -1;			// 選んでいる地点の番号。-1ならGameObject本体。
			bool m_shouldRevealSelection = false;	// 次にヒエラルキーを描く時、選んだ物まで開いてスクロールする。
			char m_hierarchyFilter[64] = "";

			// ツールとギズモ。
			Tool m_tool = Tool::Move;
			bool m_isGizmoLocal = false;
			bool m_showSceneGizmos = true;		// シーン窓に、Componentのギズモを描くか
			bool m_showPlayGizmos = false;		// プレイ中の全画面にも、Componentのギズモを描くか
			bool m_isGizmoShown = false;		// 最後のHandleGizmoで、操作のギズモ（ImGuizmo）を描いたか

			// シーン窓の自由カメラ。向きは+Zを0として+Xへ回すと正のYawと、上向きが正のPitch（ラジアン）。
			View m_sceneView;
			bool m_hasCameraPosition = false;
			Vector3 m_cameraPosition = Vector3(0.0f, 300.0f, -300.0f);
			float m_cameraYaw = 0.0f;
			float m_cameraPitch = -0.6f;
			float m_cameraSpeed = 1.0f;			// 飛ぶ速さの倍率
			bool m_isLooking = false;			// 右ドラッグで見回している途中か
			bool m_isPanning = false;			// 中ドラッグ（手のツールでは左ドラッグ）で平行移動している途中か
			bool m_isOrbiting = false;			// Alt＋左ドラッグで回っている途中か
			Vector3 m_orbitPivot = Vector3::Zero;
			Matrix4x4 m_view = Matrix4x4::Identity;
			Matrix4x4 m_projection = Matrix4x4::Identity;

			// 元に戻す・やり直す。操作が始まる前の値を毎フレーム控え、変わり始めた時に「変更前」として確定し、
			// どの部品もギズモも使われなくなった時に「変更後」を取って積む。
			EditHistory m_history;
			std::string m_snapshotName;			// 控えている物の名前
			Json m_snapshot;					// 今のフレームの、変える前の値
			bool m_hasPendingEdit = false;
			EditRecord m_pendingEdit;

			// コンソール。
			bool m_consoleShowInfo = true;
			bool m_consoleShowWarning = true;
			bool m_consoleShowError = true;
			bool m_consoleCollapse = false;
			char m_consoleFilter[64] = "";
			std::uint64_t m_consoleLastSerial = 0;

			// 「保存した状態へ戻す」の確認を開く（メニューの中からはポップアップを開けないので、窓の外で開く）。
			bool m_shouldOpenRevert = false;
		};
	} // namespace Editor
} // namespace Engine
