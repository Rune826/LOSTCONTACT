//! @file SceneEditor.h
//! @brief Unity風のシーンエディタ（SceneEditor）と、エディタがSceneへ頼む処理の窓口（ISceneEditorHost）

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
		//! シーンエディタが、今のSceneへ頼む処理。Sceneが実装し、Initで登録してUninitで外す。
		//! @detail エディタはGameObjectの一覧と各ComponentのReflectだけを見るので、ゲーム固有の組み立てや保存先はここへ任せる。
		class ISceneEditorHost {
		public:
			virtual ~ISceneEditorHost() = default;

			//! ヒエラルキーの見出しに出す、種類の表示名を返す。
			//! @param [in] kind 種類
			//! @return 種類の表示名
			virtual const char* GetKindLabel(std::string_view kind) const = 0;
			//! 「足す」の一覧で、この種類をまとめる見出し（「小物」など）を返す。
			//! @detail 基底では、どの種類も見出し無し（空）を返す。
			//! @return 見出し。空なら、一覧へそのまま出す
			virtual const char* GetKindGroup(std::string_view /*kind*/) const { return ""; }
			//! 編集できるSceneかを返す。
			//! @retval true  編集できる
			//! @retval false 値を変えられず、保存もしない（読み取り専用のマップなど）
			virtual bool CanEdit() const = 0;
			//! 種類ごとの調整値を、今のSceneから保存データへ写す。
			//! @detail 1体ごとの置き方は写さない（プレイ中に動いた位置が、最初の配置へ混ざらないように。置き方はCaptureEditで写す）。
			//! @retval true  保存データが変わった
			//! @retval false 保存データは変わらなかった
			virtual bool CaptureKindValues() = 0;
			//! CaptureEditの結果。
			struct EditCapture {
				bool HasChanged = false;	//!< 保存データが変わったか
				bool HasSkipped = false;	//!< プレイ中に動いた値で、保存データへ写さなかった物があるか
			};
			//! エディタの1回の操作（元に戻す・やり直すも含む）で物の値がbeforeからafterへ変わった時に、保存データへ写す。
			//! @detail 種類ごとの調整値はそのまま写す。
			//! 1体ごとの置き方は、変える前の値が保存データと同じだった値だけを写す。保存データと違っていた値は、
			//! プレイ中に動いた値なので写さない（その場だけの変更になる）。
			//! @param [in,out] object 値が変わった物
			//! @param [in]     before 変える前の値。WriteObjectValues（全ての層）の形
			//! @param [in]     after  変えた後の値。WriteObjectValues（全ての層）の形
			//! @return 保存データが変わったか・写さなかった値があるか
			virtual EditCapture CaptureEdit(GameObject& object, const Reflection::Json& before, const Reflection::Json& after) = 0;
			//! 物の今の置き方が、保存データ（最初の配置）と違うかを返す。
			//! @detail プレイ中に動いた物かどうかを、インスペクターに出すために使う。
			//! @param [in,out] object 調べる物
			//! @retval true  保存データと違う（プレイ中に動いた）
			//! @retval false 保存データと同じ
			virtual bool HasPlayDrift(GameObject& object) = 0;
			//! エディタから足せる・消せる種類を返す。
			//! @return 足せる種類。ヒエラルキーの「足す」に、この順で出す
			virtual std::vector<std::string> GetAddableKinds() const = 0;
			//! 種類kindの物を1つ、positionの近くへ足す。
			//! @detail 保存データへ記録を足し、今のSceneにもその場で作る（Sceneを作り直さないので、止めた所の状態はそのまま）。
			//! @param [in] kind     足す種類
			//! @param [in] position 置く位置。高さは種類に合わせて決める
			//! @return 足した物の名前。足せなければ空
			virtual std::string AddObject(std::string_view kind, const Vector3& position) = 0;
			//! 物を複製する（同じ種類・同じ向きと大きさ・同じ1体ごとの値で、位置だけ少しずらす）。
			//! @param [in] name 複製する物の名前
			//! @return 複製の名前。できなければ空
			virtual std::string DuplicateObject(const std::string& name) = 0;
			//! その物を消せるか（足せる種類の物だけ）を返す。
			//! @param [in] object 調べる物
			//! @retval true  消せる
			//! @retval false 消せない
			virtual bool CanRemoveObject(const GameObject& object) const = 0;
			//! 物を保存データから消す。
			//! @detail 消した後は、RequestRebuildでSceneを作り直す（動いている物を途中で壊さないため）。
			//! @param [in] name 消す物の名前
			//! @retval true  消した
			//! @retval false 消せなかった
			virtual bool RemoveObject(const std::string& name) = 0;
			//! 保存データからSceneを作り直すよう予約する（次のフレームの冒頭で作り直される）。
			virtual void RequestRebuild() = 0;
			//! 保存データをファイルへ書く。
			//! @detail 先にCaptureKindValuesを呼んでおく。
			//! @retval true  書いた
			//! @retval false 書けなかった
			virtual bool SaveScene() = 0;
			//! 保存していない変更を捨てて、ファイルから読み直す。
			//! @detail 作り直しはRequestRebuildで別に頼む。
			//! @retval true  読み直した
			//! @retval false 読み直せなかった
			virtual bool RevertScene() = 0;
			//! 保存していない変更があるかを返す。
			//! @retval true  保存していない変更がある
			//! @retval false 保存していない変更は無い
			virtual bool HasUnsavedChanges() const = 0;
		};

		//! Unity風のシーンエディタ（Debugビルドだけで使う）。F1（またはツールバーの再生ボタン）で出し入れする。
		//! @detail F1で出すと、ゲームは進んだ所のまま止まる（Sceneを作り直さない）。止まっている物をそのまま動かし、値を変える。
		//! もう一度F1で、続きから再開する。F2は1フレームだけ進める。F3はエディタを出したまま進める・止める。
		//! F5は保存データからSceneを作り直して、最初の配置で止まる。
		//! 出している間、3Dは画像（RenderTarget）へ自由カメラで描いて、ドッキングできる「シーン」の窓に表示する。
		//! 他に「ヒエラルキー」「インスペクター」「モーション」「コンソール」の窓と、メインメニュー・ツールバー・ステータスバーを出す。
		//! 消している間（プレイ中）は、全画面でプレイする。ギズモの「プレイ中も表示」を選んでいれば、ギズモだけ重ねる。
		//!
		//! 保存データへは、エディタで変えた値だけを、変えた時に写す（ISceneEditorHost::CaptureEdit）。
		//! プレイで動いた位置は、最初の配置へ混ざらない。
		//!
		//! GameObjectへのポインターはフレームをまたいで持たず、選択は名前で覚えて毎フレーム引き直す
		//! （Sceneの作り直しで全GameObjectが入れ替わるため）。元に戻す・やり直すの履歴も名前で物を引く。
		class SceneEditor final : public NonCopyable {
		public:
			//! ただ1つのシーンエディタを返す。
			//! @return シーンエディタ
			static SceneEditor& Instance()
			{
				static SceneEditor instance;
				return instance;
			}

			//  Sceneが自分を登録する。nullptrで外す。
			//! @param [in] host 登録するScene。nullptrで外す。登録が無い間、エディタは何もしない
			void SetHost(ISceneEditorHost* host) noexcept;

			//! エディタを出しているかを返す。
			//! @detail 出している間は、3Dをシーン窓へ描き、ゲームUIは描かない。
			//! @retval true  出している
			//! @retval false 消している（プレイ中）
			bool IsEditorOpen() const noexcept { return m_isOpen; }
			//! ゲームの進行を止めるかを返す。
			//! @detail Game::Updateが毎フレーム聞く。
			//! @retval true  止める（エディタを出していて、「進める」を選んでいない）
			//! @retval false 進める
			bool IsGameStopped() const noexcept { return m_isOpen && !m_isAdvancing; }
			//  止まっている間に、1フレームだけ進めるよう頼まれていたかを返し、頼みを消す。
			//! @retval true  頼まれていた
			//! @retval false 頼まれていなかった
			bool ConsumeStep() noexcept;

			//! 持っている描画先（GPUの物）を手放す。
			//! @detail Game::UninitでRendererを破棄する前に呼ぶ。
			void ReleaseResources() noexcept { m_sceneView.Target.Release(); }

			//  窓を閉じてよいかを調べ、保存していない変更があれば、保存するか尋ねる。
			//! @retval true  閉じてよい（変更が無い・はい：保存した・いいえ：捨てる）
			//! @retval false 閉じない（キャンセル・保存の失敗）
			bool ConfirmClose();

			//  エディタを出している間の3Dを、シーン窓の画像へ描く。
			//! @param [in] drawScene 3Dを描く処理。シーン窓が見えている時だけ、自由カメラの行列で呼ぶ
			void RenderViews(const std::function<void()>& drawScene);
			//  キー操作・窓・ギズモ・選択をまとめて処理する。
			void Draw();

		private:
			//! ツール（Unityと同じQ・W・E・R）。
			enum class Tool {
				View,	//!< 手：左ドラッグで視点を平行移動する
				Move,	//!< 移動
				Rotate,	//!< 回転
				Scale,	//!< 拡縮
			};

			//! 3Dを映す窓（シーン）。
			//! @detail 画像の大きさは前のフレームの窓の大きさで決める。
			struct View {
				RenderTarget Target;	//!< 3Dを描く画像
				ImVec2 ImagePosition = ImVec2(0.0f, 0.0f);	//!< 画像を描いた画面上の位置
				ImVec2 ImageSize = ImVec2(0.0f, 0.0f);		//!< 画像を描いた画面上の大きさ。描いていなければ0
				ImVec2 RequestedSize = ImVec2(0.0f, 0.0f);	//!< 窓の中で画像に使える大きさ（次のフレームの描画先の大きさ）
				bool IsVisible = false;						//!< 窓が開いていて、タブが選ばれているか
				bool IsHovered = false;						//!< マウスが画像の上にあるか
			};

			//! シングルトンなので、Instanceの中でだけ作る。
			SceneEditor() = default;

			// --- 中核（SceneEditor.cpp） ---
			//  F1〜F5・Ctrlとの組み合わせ・Q・W・E・R・F・Deleteのキー操作を処理する。
			void HandleShortcuts();
			//  F1：止めてエディタを出す ⇄ エディタを消して続きから再開する。
			void ToggleOpen();
			//  F2：止まっている間に、1フレームだけ進める。
			void RequestStep();
			//  F3：エディタを出したまま進める ⇄ 止める。
			void ToggleAdvance();
			//  F5：保存データからSceneを作り直して、最初の配置で止まる。
			void RestartStopped();
			//  ゲームが進む前に呼ぶ。確かめ用の再生を終え、その場だけの変更を元に戻す履歴から外す。
			void PrepareToAdvance();
			//  種類kindの物を、シーン窓のカメラが見ている所へ足し、選ぶ。
			//! @param [in] kind 足す種類
			void AddObject(const std::string& kind);
			//  選んだ物を複製し、複製を選ぶ。
			void DuplicateSelected();
			//  選んだ物を消し、Sceneを作り直す。
			void RemoveSelected();
			//  物を足す位置を求める。
			//! @return シーン窓のカメラが見ている床の点。床を見ていない時は、カメラの前方
			Vector3 GetAddPosition() const;
			//  「足す」の一覧（足せる種類。見出しのある種類は、見出しの下にまとめる）を描く。
			//! @return 選ばれた種類。選ばれなければ空
			std::string DrawAddMenuItems();
			//  種類ごとの調整値を保存データへ写し、ファイルへ書く。
			void Save();
			//  保存していない変更を捨てて、保存した状態へ戻す。
			void Revert();
			//  直前の操作を元に戻す。
			void Undo();
			//  元に戻した操作をやり直す。
			void Redo();
			//  記録のfromからtoへ、違う値だけを読み込む。
			//! @param [in] record 戻す・やり直す操作
			//! @param [in] from   今の値として扱う側（元に戻す時はAfter、やり直す時はBefore）
			//! @param [in] to     読み込む側（元に戻す時はBefore、やり直す時はAfter）
			//! @param [in] verb   ログに出す操作名（「元に戻す」「やり直す」）
			void ApplyRecord(const EditRecord& record, const Reflection::Json& from, const Reflection::Json& to, const char* verb);
			//  エディタが値を変えた物の全Componentへ知らせる。
			//! @param [in,out] object 値を変えた物
			static void NotifyValuesChanged(GameObject& object);
			//  確かめ用のモーションの再生を終える。
			void EndMotionPreview();
			//  まだ何も触っていない間、選んでいる物の値を毎フレーム控える。
			//! @param [in] selected 選んでいる物。nullptrなら控えを捨てる
			void BeginEditTracking(GameObject* selected);
			//  どの部品もギズモも使われなくなったら、1回の操作として確定する。
			void EndEditTracking();
			//  確定していない操作の「変更後」を取り、保存データへ写して履歴へ積む。
			void CommitPendingEdit();
			//  選んでいる物の値を変えた事を記録する。
			//! @param [in] label メニューに出す操作名（「移動」「透明度の変更」など）
			void MarkEdited(const char* label);
			//  物の今の値を「変更前」として控える。
			//! @param [in] object 控える物
			void TakeSnapshot(GameObject& object);

			//  直前まで描いていたカメラの位置と向きから、自由カメラを始める。
			void InitializeCameraFromCurrentView();
			//  シーン窓でのマウスとキーの操作で、自由カメラを動かす。
			void UpdateSceneCamera();
			//  自由カメラの位置と向き・シーン窓の大きさから、ビュー行列と射影行列を作り直す。
			void RebuildCameraMatrices();
			//  自由カメラの前方の向きを返す。
			//! @return 長さ1の前方の向き
			Vector3 GetCameraForward() const noexcept;
			//  自由カメラを、向きはそのままでtargetへ寄せる。
			//! @param [in] target 寄る先（ワールド座標）
			void FocusOn(const Vector3& target);

			//  名前がnameのGameObjectを探す。
			//! @param [in] name 探す名前
			//! @return 見つかった物。名前が空・見つからなければnullptr
			GameObject* FindObject(const std::string& name) const;
			//! 選んでいるGameObjectを、名前から引き直して返す。
			//! @return 選んでいる物。選択なし・見つからなければnullptr
			GameObject* FindSelected() const { return FindObject(m_selectedName); }
			//  名前がnameの物を選ぶ。
			//! @param [in] name              選ぶ物の名前
			//! @param [in] revealInHierarchy trueなら、次にヒエラルキーを描く時、選んだ物まで開いてスクロールする
			void Select(const std::string& name, bool revealInHierarchy);
			//  選択を外す。
			void ClearSelection();

			//  シーン窓の画像の上に、ギズモ・選んだ物の枠・地点の印を描き、ギズモとクリックでの選択を処理する。
			//! @param [in,out] selected 選んでいる物。nullptrなら選択なし
			void DrawSceneOverlays(GameObject* selected);
			//  全GameObjectの全Componentに、床の上のデバッグ描画（OnDrawGizmos）を描かせる。
			//! @param [in]     position   3Dが映っている範囲の左上（ImGuiの座標）
			//! @param [in]     size       3Dが映っている範囲の大きさ
			//! @param [in,out] drawList   描き込む先
			//! @param [in]     view       カメラのビュー行列
			//! @param [in]     projection カメラの射影行列
			void DrawGizmos(const ImVec2& position, const ImVec2& size, ImDrawList* drawList,
				const Matrix4x4& view, const Matrix4x4& projection);
			//  選んだ物の枠を描く。
			//! @param [in,out] selected 選んでいる物
			void DrawSelectionOutline(GameObject& selected);
			//  選んだ物が持つ地点の並びを、線と番号付きの印で描く。
			//! @param [in,out] selected 選んでいる物
			//! @retval true  地点の印をクリックして、その地点を選んだ
			//! @retval false 地点の印をクリックしていない（地点が無い時も）
			bool DrawWorldPoints(GameObject& selected);
			//  選んだ物（または選んだ地点）を、ImGuizmoのギズモで動かす。
			//! @param [in,out] selected 選んでいる物。nullptrなら何もしない
			void HandleGizmo(GameObject* selected);
			//  シーン窓の画像のクリックで、当たり判定を持つ物を選び直す。
			void HandlePicking();
			//  マウスがギズモの上にあるかを返す。
			//! @retval true  ギズモを描いていて、マウスがその上にある
			//! @retval false ギズモの上ではない（ギズモを描いていない時も）
			bool IsOverGizmo() const;
			//  sourceの種類ごとの調整値を、同じ種類の全ての物へ写す。
			//! @param [in] source 写す元の物
			void PropagateKindValues(GameObject& source);
			//  ワールド座標を、シーン窓の画像の上の座標へ変える。
			//! @param [in]  world     ワールド座標
			//! @param [out] outScreen 画面の座標（ImGuiの座標）。trueの時だけ入れる
			//! @retval true  変えた
			//! @retval false カメラの後ろ・描画距離の外
			bool ProjectToScene(const Vector3& world, ImVec2& outScreen) const;
			//  知らせたい事を、ログへ流してステータスバーに出す。
			//! @param [in] message 知らせる事
			void SetStatus(std::string message);

			// --- 窓（EditorPanels.cpp） ---
			//  メインメニューと、「保存した状態へ戻す」「消す」の確認を描く。
			void DrawMainMenu();
			//  上のツールバー（ツール・再生の操作・フレームレート・ギズモの表示）を描く。
			void DrawToolbar();
			//  ツールバーの、フレームレートの決め方を選ぶボタンを置く。
			//! @param [in] rightX ボタンの右端を合わせる位置（窓の中のX）
			void DrawFrameRateButton(float rightX);
			//  下のステータスバー（最後のログ・ゲームの状態・未保存の印・FPS）を描く。
			void DrawStatusBar();
			//  窓をドッキングする場所を、画面全体に置く。
			void DrawDockSpace();
			//  窓の並びを、Unityと同じ初めの並びに作り直す。
			//! @param [in] dockSpaceId ドッキングする場所のID
			//! @param [in] size        ドッキングする場所の大きさ
			void BuildDefaultLayout(ImGuiID dockSpaceId, const ImVec2& size);
			//  ヒエラルキー（種類ごとにまとめた物の一覧）の窓を描く。
			//! @param [in] selected 選んでいる物。nullptrなら選択なし
			void DrawHierarchy(GameObject* selected);
			//  シーンの窓（3Dの画像と、その上の細いツールバー）を描く。
			//! @param [in,out] selected 選んでいる物。nullptrなら選択なし
			void DrawSceneWindow(GameObject* selected);
			//  コンソール（ログの一覧）の窓を描く。
			void DrawConsole();
			//  描画設定（質の段階と、項目ごとの値）を変える窓を描く。
			void DrawGraphicsSettings();
			//  モーションの窓（今の状態と、1体だけの確かめ）を描く。
			//! @param [in,out] selected 選んでいる物。nullptrなら選択なし
			void DrawMotion(GameObject* selected);
			//  窓の中に、使える大きさいっぱいの画像を描く。
			//! @param [in,out] view      描く画像。描いた位置と大きさを書く
			//! @param [in]     available 使える大きさ
			static void DrawViewImage(View& view, const ImVec2& available);

			// --- インスペクター（EditorInspector.cpp） ---
			//  インスペクター（選んだ物の名前・種類と、各ComponentのReflectの値）の窓を描く。
			//! @param [in,out] selected 選んでいる物。nullptrなら選択なし
			void DrawInspector(GameObject* selected);
			//  「プレイ中に動いた物です」の注意書きを出すかを返す。
			//! @param [in,out] selected 選んでいる物
			//! @retval true  出す
			//! @retval false 出さない
			bool UpdatePlayDriftNotice(GameObject& selected);

			ISceneEditorHost* m_host = nullptr;	//!< 今のScene。所有権は持たない。
			bool m_isOpen = false;			//!< エディタを出しているか
			bool m_isAdvancing = false;		//!< 出したまま、ゲームを進めているか
			bool m_stepRequested = false;	//!< 次のフレームに、1フレームだけ進める
			bool m_hasProgressed = false;	//!< 今のSceneを作ってから、ゲームが1フレームでも進んだか（最初の配置のままではない）
			bool m_isBlockingInput = false;	//!< 出したまま進めている間、ゲームへの入力を止めているか
			std::string m_temporaryNoticeName;	//!< 「この場だけの変更」を最後に知らせた物（同じ物で何度も知らせない）

			//--------------------------------------------------------------
			//! @name 窓の表示
			//--------------------------------------------------------------
			//!@{

			bool m_showHierarchy = true;		//!< ヒエラルキーの窓を出すか
			bool m_showInspector = true;		//!< インスペクターの窓を出すか
			bool m_showScene = true;			//!< シーンの窓を出すか
			bool m_showConsole = true;			//!< コンソールの窓を出すか
			bool m_showMotion = true;			//!< モーションの窓を出すか
			bool m_showGraphics = false;		//!< 描画設定の窓を出すか
			bool m_shouldResetLayout = false;	//!< 次のフレームに、窓の並びを初めの並びへ作り直す
			bool m_shouldFocusScene = false;	//!< 次にシーンの窓を描く時、そのタブを前に出す

			//!@}

			//--------------------------------------------------------------
			//! @name 選択
			//--------------------------------------------------------------
			//!@{

			std::string m_selectedName;			//!< 選んでいるGameObjectの名前。空なら選択なし。
			int m_selectedPoint = -1;			//!< 選んでいる地点の番号。-1ならGameObject本体。
			bool m_shouldRevealSelection = false;	//!< 次にヒエラルキーを描く時、選んだ物まで開いてスクロールする。
			char m_hierarchyFilter[64] = "";	//!< ヒエラルキーの検索欄に打った文字（名前の絞り込み）

			//!@}

			//--------------------------------------------------------------
			//! @name ツールとギズモ
			//--------------------------------------------------------------
			//!@{

			Tool m_tool = Tool::Move;			//!< 選んでいるツール
			bool m_isGizmoLocal = false;		//!< ギズモを物の向きに合わせるか（falseなら世界の軸）
			bool m_showSceneGizmos = true;		//!< シーン窓に、Componentのギズモを描くか
			bool m_showPlayGizmos = false;		//!< プレイ中の全画面にも、Componentのギズモを描くか
			bool m_isGizmoShown = false;		//!< 最後のHandleGizmoで、操作のギズモ（ImGuizmo）を描いたか
			int m_frameRateInput = 60;			//!< ツールバーのフレームレートの一覧で、「指定」の欄に打っている数

			//!@}

			//--------------------------------------------------------------
			//! @name シーン窓の自由カメラ
			//! @detail 向きは+Zを0として+Xへ回すと正のYawと、上向きが正のPitch（ラジアン）。
			//--------------------------------------------------------------
			//!@{

			View m_sceneView;					//!< 3Dを映す窓（シーン）
			bool m_hasCameraPosition = false;	//!< 自由カメラの位置を決めたか（今は書くだけで、読む所は無い）
			Vector3 m_cameraPosition = Vector3(0.0f, 300.0f, -300.0f);	//!< 自由カメラの位置
			float m_cameraYaw = 0.0f;			//!< 自由カメラの左右の向き（ラジアン）
			float m_cameraPitch = -0.6f;		//!< 自由カメラの上下の向き（ラジアン）
			float m_cameraSpeed = 1.0f;			//!< 飛ぶ速さの倍率
			bool m_isLooking = false;			//!< 右ドラッグで見回している途中か
			bool m_isPanning = false;			//!< 中ドラッグ（手のツールでは左ドラッグ）で平行移動している途中か
			bool m_isOrbiting = false;			//!< Alt＋左ドラッグで回っている途中か
			Vector3 m_orbitPivot = Vector3::Zero;	//!< Alt＋左ドラッグで回る中心
			Matrix4x4 m_view = Matrix4x4::Identity;			//!< 自由カメラのビュー行列
			Matrix4x4 m_projection = Matrix4x4::Identity;	//!< 自由カメラの射影行列

			//!@}

			//--------------------------------------------------------------
			//! @name 元に戻す・やり直す
			//! @detail 操作が始まる前の値を毎フレーム控え、変わり始めた時に「変更前」として確定し、
			//! どの部品もギズモも使われなくなった時に「変更後」を取って積む。
			//--------------------------------------------------------------
			//!@{

			EditHistory m_history;				//!< 元に戻す・やり直すの履歴
			std::string m_snapshotName;			//!< 控えている物の名前
			Reflection::Json m_snapshot;					//!< 今のフレームの、変える前の値
			bool m_hasPendingEdit = false;		//!< 変わり始めて、まだ確定していない操作があるか
			EditRecord m_pendingEdit;			//!< まだ確定していない操作
			//! インスペクターの「プレイ中に動いた物です」の注意書きを出すか。
			//! @detail 編集の途中（値をドラッグしている間・確定する前）は、保存データの値がまだ古く、比べると「動いた」と取り違えるので、
			//! 触り始める前の答えのまま出す（出し入れで表がずれ、ドラッグ中のスライダーがマウスの下から逃げないように）。
			bool m_isPlayDriftNoticeShown = false;
			std::string m_playDriftNoticeName;	//!< m_isPlayDriftNoticeShownを求めた物の名前

			//!@}

			//--------------------------------------------------------------
			//! @name コンソール
			//--------------------------------------------------------------
			//!@{

			bool m_consoleShowInfo = true;		//!< 情報のログを出すか
			bool m_consoleShowWarning = true;	//!< 警告のログを出すか
			bool m_consoleShowError = true;		//!< エラーのログを出すか
			bool m_consoleCollapse = false;		//!< 同じ種類・内容・場所のログを1行にまとめるか
			char m_consoleFilter[64] = "";		//!< 検索欄に打った文字（ログの絞り込み）
			std::uint64_t m_consoleLastSerial = 0;	//!< 前にコンソールを描いた時のログの通し番号（新しいログが来たかを見る）

			//!@}

			//! 「保存した状態へ戻す」の確認を開く。
			//! @detail メニューの中からはポップアップを開けないので、窓の外で開く。
			bool m_shouldOpenRevert = false;
			bool m_shouldOpenRemove = false;	//!< 「消す」の確認を開く。

			//--------------------------------------------------------------
			//! @name モーションの確かめ（「モーション」の窓）
			//! @detail 確かめている物は名前で覚える。
			//--------------------------------------------------------------
			//!@{

			std::string m_previewName;			//!< 確かめている物の名前。空なら確かめていない
			bool m_isPreviewPlaying = false;	//!< 確かめのモーションを再生しているか（falseなら一時停止）
			bool m_isPreviewLooping = true;		//!< 確かめのモーションを繰り返すか
			float m_previewSpeed = 1.0f;		//!< 確かめのモーションの速さの倍率

			//!@}
		};
	} // namespace Editor
} // namespace Engine
