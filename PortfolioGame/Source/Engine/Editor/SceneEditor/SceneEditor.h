#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "../EditHistory/EditHistory.h"
#include "../../Reflection/JsonPropertyVisitor/JsonPropertyVisitor.h"
#include "../../Renderer/Renderer.h"
#include "../../Utility/CommonTypes.h"
#include "../../Utility/NonCopyable.h"
#include "../../../Library/Imgui/imgui.h"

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
			// 「足す」の一覧で、この種類をまとめる見出し（「小物」など）。空なら、一覧へそのまま出す。
			virtual const char* GetKindGroup(std::string_view /*kind*/) const { return ""; }
			// 編集できるSceneか。falseの時は値を変えられず、保存もしない（読み取り専用のマップなど）。
			virtual bool CanEdit() const = 0;
			// 種類ごとの調整値を、今のSceneから保存データへ写す。保存データが変わったらtrue。
			// 1体ごとの置き方は写さない（プレイ中に動いた位置が、最初の配置へ混ざらないように。置き方はCaptureEditで写す）。
			virtual bool CaptureKindValues() = 0;
			// エディタの1回の操作（元に戻す・やり直すも含む）で物の値がbeforeからafterへ変わった時に、保存データへ写す。
			// before・afterはWriteObjectValues（全ての層）の形。種類ごとの調整値はそのまま写す。
			// 1体ごとの置き方は、変える前の値が保存データと同じだった値だけを写す。保存データと違っていた値は、
			// プレイ中に動いた値なので写さない（その場だけの変更になる）。
			struct EditCapture {
				bool HasChanged = false;	// 保存データが変わったか
				bool HasSkipped = false;	// プレイ中に動いた値で、保存データへ写さなかった物があるか
			};
			virtual EditCapture CaptureEdit(GameObject& object, const Reflection::Json& before, const Reflection::Json& after) = 0;
			// 物の今の置き方が、保存データ（最初の配置）と違うか。プレイ中に動いた物かどうかを、インスペクターに出すために使う。
			virtual bool HasPlayDrift(GameObject& object) = 0;
			// エディタから足せる・消せる種類（ヒエラルキーの「足す」に、この順で出す）。
			virtual std::vector<std::string> GetAddableKinds() const = 0;
			// 種類kindの物を1つ、positionの近く（高さは種類に合わせて決める）へ足す。足した物の名前を返す。足せなければ空。
			// 保存データへ記録を足し、今のSceneにもその場で作る（Sceneを作り直さないので、止めた所の状態はそのまま）。
			virtual std::string AddObject(std::string_view kind, const Vector3& position) = 0;
			// 物を複製する（同じ種類・同じ向きと大きさ・同じ1体ごとの値で、位置だけ少しずらす）。複製の名前を返す。できなければ空。
			virtual std::string DuplicateObject(const std::string& name) = 0;
			// その物を消せるか（足せる種類の物だけ）。
			virtual bool CanRemoveObject(const GameObject& object) const = 0;
			// 物を保存データから消す。消した後は、RequestRebuildでSceneを作り直す（動いている物を途中で壊さないため）。
			virtual bool RemoveObject(const std::string& name) = 0;
			// 保存データからSceneを作り直すよう予約する（次のフレームの冒頭で作り直される）。
			virtual void RequestRebuild() = 0;
			// 保存データをファイルへ書く。先にCaptureKindValuesを呼んでおく。
			virtual bool SaveScene() = 0;
			// 保存していない変更を捨てて、ファイルから読み直す。作り直しはRequestRebuildで別に頼む。
			virtual bool RevertScene() = 0;
			virtual bool HasUnsavedChanges() const = 0;
		};

		// Unity風のシーンエディタ（Debugビルドだけで使う）。F1（またはツールバーの再生ボタン）で出し入れする。
		//
		// F1で出すと、ゲームは進んだ所のまま止まる（Sceneを作り直さない）。止まっている物をそのまま動かし、値を変える。
		// もう一度F1で、続きから再開する。F2は1フレームだけ進める。F3はエディタを出したまま進める・止める。
		// F5は保存データからSceneを作り直して、最初の配置で止まる。
		// 出している間、3Dは画像（RenderTarget）へ自由カメラで描いて、ドッキングできる「シーン」の窓に表示する。
		// 他に「ヒエラルキー」「インスペクター」「モーション」「コンソール」の窓と、メインメニュー・ツールバー・ステータスバーを出す。
		// 消している間（プレイ中）は、全画面でプレイする。ギズモの「プレイ中も表示」を選んでいれば、ギズモだけ重ねる。
		//
		// 保存データへは、エディタで変えた値だけを、変えた時に写す（ISceneEditorHost::CaptureEdit）。
		// プレイで動いた位置は、最初の配置へ混ざらない。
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

			// エディタを出しているか（3Dをシーン窓へ描き、ゲームUIは描かない）。
			bool IsEditorOpen() const noexcept { return m_isOpen; }
			// ゲームの進行を止めるか（エディタを出していて、「進める」を選んでいない）。Game::Updateが毎フレーム聞く。
			bool IsGameStopped() const noexcept { return m_isOpen && !m_isAdvancing; }
			// 止まっている間に、1フレームだけ進めるよう頼まれていたか。聞くと頼みは消える（Game::Updateが、止まっている時に聞く）。
			bool ConsumeStep() noexcept;

			// 持っている描画先（GPUの物）を手放す。Game::UninitでRendererを破棄する前に呼ぶ。
			void ReleaseResources() noexcept { m_sceneView.Target.Release(); }

			// 窓を閉じてよいか。保存していない変更があれば、保存するか尋ねる
			// （はい：保存して閉じる / いいえ：捨てて閉じる / キャンセル・保存の失敗：閉じない）。
			bool ConfirmClose();

			// エディタを出している間の3D描画（Game::Drawから、Renderer::Beginの後で呼ぶ）。
			// 「シーン」の窓が見えていれば、その画像へ自由カメラでdrawSceneを描き、
			// 最後にBackBufferへ戻してエディタの背景色で消す。
			void RenderViews(const std::function<void()>& drawScene);
			// ImGuiのフレームの中（ImGuiSystem::RenderからDebugUI::Draw）で呼ぶ。キー操作・窓・ギズモ・選択をまとめて処理する。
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
			// F1：止めてエディタを出す ⇄ エディタを消して続きから再開する。どちらもSceneを作り直さない。
			void ToggleOpen();
			// F2：止まっている間に、1フレームだけ進める。
			void RequestStep();
			// F3：エディタを出したまま進める ⇄ 止める。
			void ToggleAdvance();
			// F5：保存データからSceneを作り直して、最初の配置で止まる。
			void RestartStopped();
			// ゲームが進む前に呼ぶ。確かめ用の再生を終え、その場だけの変更を元に戻す履歴から外す。
			void PrepareToAdvance();
			// 物を足す・選んだ物を複製する・選んだ物を消す。
			void AddObject(const std::string& kind);
			void DuplicateSelected();
			void RemoveSelected();
			// 物を足す位置：シーン窓のカメラが見ている床（Y=0）の点。床を見ていない時は、カメラの前方。
			Vector3 GetAddPosition() const;
			// 「足す」の一覧（足せる種類。見出しのある種類は、見出しの下にまとめる）を描く。選ばれた種類を返す（選ばれなければ空）。
			// メニューかポップアップの中で呼ぶ。
			std::string DrawAddMenuItems();
			void Save();
			void Revert();
			void Undo();
			void Redo();
			// 記録のfromからtoへ、違う値だけを読み込む。
			void ApplyRecord(const EditRecord& record, const Reflection::Json& from, const Reflection::Json& to, const char* verb);
			// エディタが値を変えた物の全Componentへ知らせる（止まったままの画面へ、変えた結果を出させる）。
			static void NotifyValuesChanged(GameObject& object);
			// 確かめ用のモーションの再生を終える。
			void EndMotionPreview();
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
			// ツールバーの、フレームレートの決め方（画面に合わせる・毎秒 N コマ・上限なし）を選ぶボタン。右端をrightXに合わせて置く。
			void DrawFrameRateButton(float rightX);
			void DrawStatusBar();
			void DrawDockSpace();
			void BuildDefaultLayout(ImGuiID dockSpaceId, const ImVec2& size);
			void DrawHierarchy(GameObject* selected);
			void DrawSceneWindow(GameObject* selected);
			void DrawConsole();
			// 描画設定（質の段階と、項目ごとの値）を変える窓。
			void DrawGraphicsSettings();
			void DrawMotion(GameObject* selected);
			// 窓の中に、使える大きさいっぱいの画像を描く。描いた位置と大きさをviewへ書く。
			static void DrawViewImage(View& view, const ImVec2& available);

			// --- インスペクター（EditorInspector.cpp） ---
			void DrawInspector(GameObject* selected);
			// 「プレイ中に動いた物です」の注意書きを出すか。編集の途中は比べ直さず、前の答えを返す（→ m_isPlayDriftNoticeShown）。
			bool UpdatePlayDriftNotice(GameObject& selected);

			ISceneEditorHost* m_host = nullptr;	// 今のScene。所有権は持たない。
			bool m_isOpen = false;			// エディタを出しているか
			bool m_isAdvancing = false;		// 出したまま、ゲームを進めているか
			bool m_stepRequested = false;	// 次のフレームに、1フレームだけ進める
			bool m_hasProgressed = false;	// 今のSceneを作ってから、ゲームが1フレームでも進んだか（最初の配置のままではない）
			bool m_isBlockingInput = false;	// 出したまま進めている間、ゲームへの入力を止めているか
			std::string m_temporaryNoticeName;	// 「この場だけの変更」を最後に知らせた物（同じ物で何度も知らせない）

			// 窓の表示。
			bool m_showHierarchy = true;
			bool m_showInspector = true;
			bool m_showScene = true;
			bool m_showConsole = true;
			bool m_showMotion = true;
			bool m_showGraphics = false;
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
			int m_frameRateInput = 60;			// ツールバーのフレームレートの一覧で、「指定」の欄に打っている数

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
			Reflection::Json m_snapshot;					// 今のフレームの、変える前の値
			bool m_hasPendingEdit = false;
			EditRecord m_pendingEdit;
			// インスペクターの「プレイ中に動いた物です」の注意書きを出すかと、その物の名前。
			// 編集の途中（値をドラッグしている間・確定する前）は、保存データの値がまだ古く、比べると「動いた」と取り違えるので、
			// 触り始める前の答えのまま出す（出し入れで表がずれ、ドラッグ中のスライダーがマウスの下から逃げないように）。
			bool m_isPlayDriftNoticeShown = false;
			std::string m_playDriftNoticeName;

			// コンソール。
			bool m_consoleShowInfo = true;
			bool m_consoleShowWarning = true;
			bool m_consoleShowError = true;
			bool m_consoleCollapse = false;
			char m_consoleFilter[64] = "";
			std::uint64_t m_consoleLastSerial = 0;

			// 「保存した状態へ戻す」の確認を開く（メニューの中からはポップアップを開けないので、窓の外で開く）。
			bool m_shouldOpenRevert = false;
			// 「消す」の確認を開く。
			bool m_shouldOpenRemove = false;

			// モーションの確かめ（「モーション」の窓）。確かめている物は名前で覚える。
			std::string m_previewName;
			bool m_isPreviewPlaying = false;
			bool m_isPreviewLooping = true;
			float m_previewSpeed = 1.0f;
		};
	} // namespace Editor
} // namespace Engine
