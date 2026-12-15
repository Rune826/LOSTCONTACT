//! @file SceneEditor.cpp
//! @brief SceneEditorの中核（出し入れ・キー操作・物の追加と削除・元に戻す・自由カメラ・選択・シーン窓の上の描画）の実装

#include "SceneEditor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

#include "../EditorStyle/EditorStyle.h"
#include "../Gizmos/Gizmos.h"
#include "../../Application/Application.h"
#include "../../Collision/CollisionTypes.h"
#include "../../Component/Animator/Animator.h"
#include "../../Component/Collider/BoxCollider/BoxCollider.h"
#include "../../Component/Collider/Collider.h"
#include "../../Component/Transform/Transform.h"
#include "../../GameObject/GameObject.h"
#include "../../Manager/ColliderManager/ColliderManager.h"
#include "../../Manager/GameObjectManager/GameObjectManager.h"
#include "../../Manager/InputManager/InputManager.h"
#include "../../Utility/Debug/Debug.h"
#include "../../../Library/Imgui/imgui_internal.h"
#include "../../../Library/ImGuizmo/ImGuizmo.h"

namespace Engine {
	namespace Editor {
		// 値の受け渡し（PropertyVisitor・Json など）は、エディタ用ではなく Engine::Reflection にある。
		using namespace Reflection;

		namespace {
			//--------------------------------------------------------------
			//! @name 自由カメラ
			//! @detail 画角・描画距離と、動かす速さ（速さの倍率を掛ける）。
			//--------------------------------------------------------------
			//!@{

			constexpr float CameraFieldOfViewDegrees = 60.0f;	//!< 縦の画角（度）
			constexpr float CameraNearPlane = 1.0f;				//!< 描く一番近い距離
			constexpr float CameraFarPlane = 10000.0f;			//!< 描く一番遠い距離
			constexpr float CameraMoveSpeed = 300.0f;			//!< 右ドラッグ中のWASD・Q・Eで飛ぶ速さ（units/s）
			constexpr float CameraFastMultiplier = 3.0f;		//!< Shiftを押している間の速さの倍率
			constexpr float CameraLookDegreesPerPixel = 0.2f;	//!< 見回す時、マウスが1ピクセル動くと回る角度（度）
			constexpr float CameraWheelStep = 60.0f;			//!< ホイール1目盛りで進む距離
			constexpr float CameraPanPerPixel = 1.0f;			//!< 平行移動で1ピクセルに動く距離
			constexpr float CameraFocusDistance = 300.0f;		//!< 選んだ物へ寄った時の距離、回る中心が無い時の前方の距離
			constexpr float CameraPitchLimit = 1.55f;			//!< 真上・真下の少し手前（ラジアン）

			//!@}

			//--------------------------------------------------------------
			//! @name ギズモのスナップ（Ctrlを押している間）
			//! @detail 移動は区画の幅150の6分の1、回転は15度、拡縮は0.1。
			//--------------------------------------------------------------
			//!@{

			constexpr float SnapTranslation = 25.0f;		//!< 移動の刻み
			constexpr float SnapRotationDegrees = 15.0f;	//!< 回転の刻み（度）
			constexpr float SnapScale = 0.1f;				//!< 拡縮の刻み

			//!@}

			//--------------------------------------------------------------
			//! @name 選んだ物の枠と、地点の印の見た目
			//--------------------------------------------------------------
			//!@{

			constexpr ImU32 OutlineColor = IM_COL32(255, 170, 40, 255);			//!< 選んだ物の枠の色
			constexpr ImU32 PointPathColor = IM_COL32(80, 200, 255, 200);		//!< 地点をつなぐ線の色
			constexpr ImU32 PointColor = IM_COL32(80, 200, 255, 255);			//!< 地点の印の色
			constexpr ImU32 PointSelectedColor = IM_COL32(255, 170, 40, 255);	//!< 選んでいる地点の印の色
			constexpr float PointRadius = 7.0f;			//!< 地点の印の半径（ピクセル）
			constexpr float PointClickRadius = 12.0f;	//!< 地点の印をクリックしたとみなす、印の中心からの距離（ピクセル）

			//!@}

			//! Componentが持つ地点の並び（WorldPoints）だけを、読む・差し替えるVisitor。
			//! @detail 最初に出てきた1つを扱う。ほかの値は読まず、変えない。
			class WorldPointsVisitor final : public PropertyVisitor {
			public:
				//! 地点の並びを読むVisitorを作る。
				WorldPointsVisitor() noexcept = default;
				//----------------------------------------------------------------------------
				//! 地点の並びをreplacementへ差し替えるVisitorを作る。
				//! @param [in] replacement 差し替える地点の並び
				//----------------------------------------------------------------------------
				explicit WorldPointsVisitor(std::vector<Vector3> replacement) noexcept
					: m_points(std::move(replacement)),
					m_isReplacing(true)
				{
				}

				//! 地点の並びが見つかったかを返す。
				//! @retval true  見つかった
				//! @retval false 見つからなかった
				bool HasPoints() const noexcept { return m_hasPoints; }
				//! 読んだ地点の並び（差し替える時は、差し替える並び）を返す。
				//! @return 地点の並び
				const std::vector<Vector3>& GetPoints() const noexcept { return m_points; }

				//--------------------------------------------------------------
				//! @name 地点の並び以外の値
				//! @detail どれも読まず、変えずにfalseを返す。
				//--------------------------------------------------------------
				//!@{

				//! 小数の値は扱わない。
				//! @retval false いつも
				bool Float(const char*, const char*, float&, const FloatRange&) override { return false; }
				//! 角度は扱わない。
				//! @retval false いつも
				bool Angle(const char*, const char*, float&, float, float) override { return false; }
				//! 整数の値は扱わない。
				//! @retval false いつも
				bool Int(const char*, const char*, int&, int, int) override { return false; }
				//! 真偽の値は扱わない。
				//! @retval false いつも
				bool Bool(const char*, const char*, bool&) override { return false; }
				//! 3つの小数の値は扱わない。
				//! @retval false いつも
				bool Vec3(const char*, const char*, Vector3&, const FloatRange&) override { return false; }
				//! 回転は扱わない。
				//! @retval false いつも
				bool Rotation(const char*, const char*, Quaternion&) override { return false; }
				//! 色は扱わない。
				//! @retval false いつも
				bool ColorValue(const char*, const char*, Color&) override { return false; }

				//!@}

				//----------------------------------------------------------------------------
				//! 最初に出てきた地点の並びを読む。差し替えるVisitorなら、差し替える。
				//! @detail 2つ目からの並びは、読まず、変えない。
				//! @param [in,out] value 地点の並び
				//! @retval true  差し替えた
				//! @retval false 読んだだけ、または2つ目からの並び
				//----------------------------------------------------------------------------
				bool WorldPoints(const char*, const char*, std::vector<Vector3>& value) override
				{
					if (m_hasPoints) {
						return false;
					}
					m_hasPoints = true;
					if (m_isReplacing) {
						value = m_points;
						return true;
					}
					m_points = value;
					return false;
				}

			private:
				std::vector<Vector3> m_points;	//!< 読んだ地点の並び、または差し替える地点の並び
				bool m_isReplacing = false;		//!< 差し替えるVisitorか
				bool m_hasPoints = false;		//!< 地点の並びが見つかったか
			};

			//----------------------------------------------------------------------------
			//! エディタに出すComponentのうち、地点の並びを持つ最初の1つを探す。
			//! @param [in,out] object 探す物
			//! @param [out]    points 見つかった地点の並び。見つからなければ変えない
			//! @return 地点の並びを持つComponent。無ければnullptr
			//----------------------------------------------------------------------------
			Component::Component* FindWorldPoints(GameObject& object, std::vector<Vector3>& points)
			{
				for (const auto& component : object.GetComponents()) {
					if (!component->GetTypeName() || component->IsEditorHidden()) {
						continue;
					}
					WorldPointsVisitor visitor;
					component->Reflect(visitor);
					if (visitor.HasPoints()) {
						points = visitor.GetPoints();
						return component.get();
					}
				}
				return nullptr;
			}

			//----------------------------------------------------------------------------
			//! 名前の付いた物かを調べる。
			//! @detail エディタは名前で物を覚えるので、名前の無い物は選ばない・ヒエラルキーに出さない。
			//! @param [in] object 調べる物
			//! @retval true  名前が付いている
			//! @retval false nullptrか、名前が空
			//----------------------------------------------------------------------------
			bool IsNamed(const GameObject* object) noexcept
			{
				return object && !object->GetName().empty();
			}

			//----------------------------------------------------------------------------
			//! WriteObjectValuesの形の2つのJSONを比べ、targetのうちotherと違う値だけを集める。
			//! @param [in] target 集める側
			//! @param [in] other  比べる相手
			//! @return targetのうちotherと違う値（同じ形）。targetがオブジェクトでなければ空
			//----------------------------------------------------------------------------
			Json MakeChangedValues(const Json& target, const Json& other)
			{
				Json changed = Json::object();
				if (!target.is_object()) {
					return changed;
				}
				for (auto component = target.begin(); component != target.end(); ++component) {
					if (!component.value().is_object()) {
						continue;
					}
					const Json* otherComponent = nullptr;
					if (other.is_object()) {
						const auto found = other.find(component.key());
						if (found != other.end() && found->is_object()) {
							otherComponent = &*found;
						}
					}
					for (auto item = component.value().begin(); item != component.value().end(); ++item) {
						const bool isSame = otherComponent && otherComponent->contains(item.key()) &&
							(*otherComponent)[item.key()] == item.value();
						if (!isSame) {
							changed[component.key()][item.key()] = item.value();
						}
					}
				}
				return changed;
			}

			//! F2を押し続けた時に、進み続け始めるまでの秒数。
			constexpr float StepRepeatDelaySeconds = 0.4f;
		}

		//----------------------------------------------------------------------------
		//! Sceneが自分を登録する。nullptrで外す。
		//! @detail 登録が無い間、エディタは何もしない。
		//! 登録し直すと、確かめていたモーションと「プレイ中に動いた物」の注意書きの答えを捨てる。
		//----------------------------------------------------------------------------
		void SceneEditor::SetHost(ISceneEditorHost* host) noexcept
		{
			// Sceneが入れ替わる時、まだ確定していない操作は物が消えるので捨てる
			// （入れ替わるのはモードの出入りと「保存した状態へ戻す」の時だけで、その前に確定している）。
			if (!host) {
				m_hasPendingEdit = false;
				m_snapshotName.clear();
			}
			else {
				// 作り直したSceneは最初の配置。
				// その場だけの変更（プレイ中に動いた物の移動）は作り直しで消えたので、履歴からも外す。
				m_hasProgressed = false;
				m_history.RemoveTemporary();
			}
			// 確かめていた物も入れ替わる（新しいAnimatorは確かめていない）。
			m_previewName.clear();
			m_isPreviewPlaying = false;
			m_temporaryNoticeName.clear();
			// 「プレイ中に動いた物」の注意書きの答えも、作り直したSceneでは比べ直す（同じ名前の物が、最初の配置へ戻っている）。
			m_playDriftNoticeName.clear();
			m_isPlayDriftNoticeShown = false;
			m_host = host;
		}

		//----------------------------------------------------------------------------
		//! 止まっている間に、1フレームだけ進めるよう頼まれていたかを返し、頼みを消す。
		//! @detail Game::Updateが、止まっている時に聞く。頼まれていたら、ゲームが進んだ（最初の配置ではない）事にする。
		//----------------------------------------------------------------------------
		bool SceneEditor::ConsumeStep() noexcept
		{
			const bool requested = m_stepRequested;
			m_stepRequested = false;
			if (requested) {
				m_hasProgressed = true;
			}
			return requested;
		}

		// =====================================================================================
		// 描画
		// =====================================================================================
		//----------------------------------------------------------------------------
		//! エディタを出している間の3Dを、シーン窓の画像へ描く。
		//! @detail Game::Drawから、Renderer::Beginの後で呼ぶ。
		//! 「シーン」の窓が見えていれば、その画像へ自由カメラでdrawSceneを描き、
		//! 最後にBackBufferへ戻してエディタの背景色で消す。
		//----------------------------------------------------------------------------
		void SceneEditor::RenderViews(const std::function<void()>& drawScene)
		{
			// シーン窓：自由カメラの行列で、窓の大きさの画像へ描く。
			if (m_sceneView.IsVisible && m_sceneView.RequestedSize.x >= 1.0f && m_sceneView.RequestedSize.y >= 1.0f) {
				m_sceneView.Target.Resize(
					static_cast<uint32_t>(m_sceneView.RequestedSize.x), static_cast<uint32_t>(m_sceneView.RequestedSize.y));
				RebuildCameraMatrices();
				if (Renderer::BeginRenderTarget(m_sceneView.Target)) {
					Renderer::SetCameraOverride(m_view, m_projection);
					drawScene();
					// HDRの画像へ描いた3Dを、明るさを画面に収めてシーン窓の画像へ写す。
					Renderer::ResolveScene();
				}
			}
			Renderer::ClearCameraOverride();

			Renderer::BeginBackBuffer(EditorStyle::ViewportBackground);
		}

		//----------------------------------------------------------------------------
		//! キー操作・窓・ギズモ・選択をまとめて処理する。
		//! @detail ImGuiのフレームの中（ImGuiSystem::RenderからDebugUI::Draw）で呼ぶ。
		//! Sceneの登録が無い時は、エディタを消してゲームへの入力の止めを解く。
		//! エディタを消している間は、ギズモの「プレイ中も表示」を選んでいる時だけ、ギズモを重ねる。
		//----------------------------------------------------------------------------
		void SceneEditor::Draw()
		{
			if (!ImGui::GetCurrentContext()) {
				return;
			}
			// ギズモは毎フレーム、ImGuiのフレームを始めた後に準備する。
			ImGuizmo::BeginFrame();
			Manager::InputManager& input = Manager::InputManager::Instance();
			if (!m_host) {
				// 編集できるSceneが無い（自己検証など）。止まったままにならないよう、エディタを消しておく。
				m_isOpen = false;
				m_isAdvancing = false;
				m_stepRequested = false;
				if (m_isBlockingInput) {
					input.SetDeviceInputBlocked(false);
					m_isBlockingInput = false;
				}
				return;
			}

			HandleShortcuts();

			// ゲームが進んでいるフレーム（プレイ中・出したまま進めている間）を覚える。最初の配置のままかどうかの表示に使う。
			if (!IsGameStopped()) {
				m_hasProgressed = true;
			}
			// 出したまま進めている間、キーボードはゲームへ届く。文字を打っている間と、右ドラッグで飛んでいる間
			// （同じWASDを使う）だけ、ゲームへの入力を止める。
			const bool shouldBlockInput = m_isOpen && m_isAdvancing && (ImGui::GetIO().WantTextInput || m_isLooking);
			if (shouldBlockInput != m_isBlockingInput) {
				input.SetDeviceInputBlocked(shouldBlockInput);
				m_isBlockingInput = shouldBlockInput;
			}
			// エディタを出している間は、マウスをゲームへ渡さない（窓とギズモの操作に使う）。
			if (m_isOpen && input.IsMouseLocked()) {
				input.SetMouseLocked(false);
			}

			if (!m_isOpen) {
				// プレイ中は、ギズモの「プレイ中も表示」を選んでいる時だけ、全画面のゲームの上へギズモを重ねる。
				if (m_showPlayGizmos) {
					const ImGuiViewport* viewport = ImGui::GetMainViewport();
					DrawGizmos(viewport->Pos, viewport->Size, ImGui::GetBackgroundDrawList(),
						Renderer::GetCurrentViewMatrix(), Renderer::GetCurrentProjectionMatrix());
				}
				return;
			}

			GameObject* selected = FindSelected();
			if (!selected) {
				m_selectedPoint = -1;
			}
			// 確かめ用の再生は、止まっている間、選んでいる物だけ。選び直したら終える。
			if (!m_previewName.empty() && (!IsGameStopped() || m_previewName != m_selectedName)) {
				EndMotionPreview();
			}
			BeginEditTracking(selected);

			DrawMainMenu();
			DrawToolbar();
			DrawStatusBar();
			DrawDockSpace();

			DrawHierarchy(selected);
			// ヒエラルキーで選び直した結果を、同じフレームの他の窓へ反映する。
			selected = FindSelected();
			DrawSceneWindow(selected);
			selected = FindSelected();
			DrawInspector(selected);
			DrawMotion(selected);
			DrawConsole();
			DrawGraphicsSettings();

			EndEditTracking();
		}

		// =====================================================================================
		// 操作
		// =====================================================================================
		//----------------------------------------------------------------------------
		//! F1〜F5・Ctrlとの組み合わせ・Q・W・E・R・F・Deleteのキー操作を処理する。
		//! @detail F1はエディタを消している間も受ける。ほかはエディタを出している間だけ。
		//----------------------------------------------------------------------------
		void SceneEditor::HandleShortcuts()
		{
			const ImGuiIO& io = ImGui::GetIO();
			// ギズモをドラッグしている間にツールを替えたり出入りしたりすると、ImGuizmoの「使用中」が解けなくなる。
			// 確認ダイアログや色選択が開いている間も、その窓の操作を優先する（確認中に保存・元に戻すをさせない）。
			if (ImGuizmo::IsUsing() || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
				return;
			}
			if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) {
				ToggleOpen();
			}
			if (!m_isOpen) {
				return;
			}
			// F2：押すと1フレーム進む。押し続けると進み続ける。
			if (ImGui::IsKeyPressed(ImGuiKey_F2, false) ||
				(ImGui::IsKeyDown(ImGuiKey_F2) && ImGui::GetKeyData(ImGuiKey_F2)->DownDuration > StepRepeatDelaySeconds)) {
				RequestStep();
			}
			if (ImGui::IsKeyPressed(ImGuiKey_F3, false)) {
				ToggleAdvance();
			}
			if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) {
				RestartStopped();
			}
			// 入力欄に文字を打っている間は、その入力欄の取り消しやカーソル移動に任せる。
			if (io.WantTextInput) {
				return;
			}
			if (io.KeyCtrl) {
				if (ImGui::IsKeyPressed(ImGuiKey_S, false)) {
					Save();
				}
				// Ctrl+D：選んだ物を複製する。出したまま進めている間は、Dがゲームの操作なので受けない。
				if (!m_isAdvancing && ImGui::IsKeyPressed(ImGuiKey_D, false)) {
					DuplicateSelected();
				}
				if (ImGui::IsKeyPressed(ImGuiKey_Z, true)) {
					if (io.KeyShift) {
						Redo();
					}
					else {
						Undo();
					}
				}
				if (ImGui::IsKeyPressed(ImGuiKey_Y, true)) {
					Redo();
				}
				return;
			}
			// 右ドラッグで飛んでいる間のQ・W・E・Rはカメラの移動なので、ツールの切り替えには使わない。
			// 出したまま進めている間は、同じキーがゲームの操作（WASDなど）なので、ツールはツールバーで選ぶ。
			if (m_isLooking || m_isAdvancing) {
				return;
			}
			// Delete：選んだ物を消す（確認を出す）。
			if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
				GameObject* selected = FindSelected();
				if (selected && m_host->CanRemoveObject(*selected)) {
					m_shouldOpenRemove = true;
				}
			}
			if (ImGui::IsKeyPressed(ImGuiKey_Q, false)) { m_tool = Tool::View; }
			if (ImGui::IsKeyPressed(ImGuiKey_W, false)) { m_tool = Tool::Move; }
			if (ImGui::IsKeyPressed(ImGuiKey_E, false)) { m_tool = Tool::Rotate; }
			if (ImGui::IsKeyPressed(ImGuiKey_R, false)) { m_tool = Tool::Scale; }
			if (ImGui::IsKeyPressed(ImGuiKey_F, false)) {
				if (GameObject* selected = FindSelected()) {
					if (const auto* transform = selected->GetComponent<Component::Transform>()) {
						FocusOn(transform->GetPosition());
					}
				}
			}
		}

		//----------------------------------------------------------------------------
		//! F1：止めてエディタを出す ⇄ エディタを消して続きから再開する。
		//! @detail どちらもSceneを作り直さない。読み取り専用のマップでは、エディタを出さない。
		//----------------------------------------------------------------------------
		void SceneEditor::ToggleOpen()
		{
			if (!m_isOpen) {
				if (!m_host->CanEdit()) {
					SetStatus("このシーンのマップは読み取り専用なので、編集できません。");
					return;
				}
				// 進んだ所のまま止める（Sceneは作り直さない）。止めた瞬間のゲームの視点から、シーン窓の自由カメラを始める。
				m_isOpen = true;
				m_isAdvancing = false;
				m_stepRequested = false;
				m_temporaryNoticeName.clear();
				Manager::InputManager::Instance().SetMouseLocked(false);
				InitializeCameraFromCurrentView();
				return;
			}
			// 続きから再開する（作り直さない）。動かした物・変えた値は、そのまま続きのゲームに使われる。
			PrepareToAdvance();
			m_isOpen = false;
			m_isAdvancing = false;
			m_stepRequested = false;
			m_isLooking = false;
			m_isPanning = false;
			m_isOrbiting = false;
		}

		//----------------------------------------------------------------------------
		//! F2：止まっている間に、1フレームだけ進める。
		//! @detail 進めるのは次のGame::Update（ConsumeStepで頼みを受け取る）。止まっていない時は何もしない。
		//----------------------------------------------------------------------------
		void SceneEditor::RequestStep()
		{
			if (!IsGameStopped()) {
				return;
			}
			PrepareToAdvance();
			m_stepRequested = true;
		}

		//----------------------------------------------------------------------------
		//! F3：エディタを出したまま進める ⇄ 止める。
		//! @detail 進め始める前は、確定していない操作を確定し、その場だけの変更を履歴から外す（PrepareToAdvance）。
		//----------------------------------------------------------------------------
		void SceneEditor::ToggleAdvance()
		{
			if (!m_isOpen) {
				return;
			}
			if (!m_isAdvancing) {
				PrepareToAdvance();
			}
			else {
				CommitPendingEdit();
			}
			m_isAdvancing = !m_isAdvancing;
			m_stepRequested = false;
		}

		//----------------------------------------------------------------------------
		//! F5：保存データからSceneを作り直して、最初の配置で止まる。
		//! @detail 作り直すのは次のフレームの冒頭（ISceneEditorHost::RequestRebuild）。
		//----------------------------------------------------------------------------
		void SceneEditor::RestartStopped()
		{
			if (!m_isOpen) {
				return;
			}
			CommitPendingEdit();
			EndMotionPreview();
			// 変えた調整値を保存データへ写してから作り直す（置き方は、変えた時にもう写してある）。
			m_host->CaptureKindValues();
			m_isAdvancing = false;
			m_stepRequested = false;
			m_host->RequestRebuild();
			SetStatus("最初の配置へ戻しました。");
		}

		// =====================================================================================
		// 物を足す・複製する・消す
		// =====================================================================================
		//----------------------------------------------------------------------------
		//! 物を足す位置を求める。
		//! @detail 位置は床の高さ（Y=0）の、切りのよい値にする。
		//! 見ている先が、動かない物に当たればその近くの床、当たらなければ床の高さの面との交点、それも無ければカメラの前方。
		//----------------------------------------------------------------------------
		Vector3 SceneEditor::GetAddPosition() const
		{
			// シーン窓のカメラの中心が見ている点へ置く。足した物が壁の向こうへ隠れないよう、まず動かない物（床・壁・柱・箱）へ
			// レイを当てる。床や箱の上面に当たればその真下の床、壁の横の面に当たれば、面から手前へ離した床にする。
			constexpr float MaximumDistance = 800.0f;
			constexpr float WallClearance = 40.0f;		// 壁に当たった時、面から手前へ離す距離
			constexpr float FloorNormalMinimumY = 0.7f;	// 当たった面を「上を向いた面」とみなす、法線のYの下限
			// 位置は床の上の、切りのよい値にする（計算の端数を保存データへ残さない）。0を足して、-0を0にそろえる。
			const auto RoundToFloor = [](const Vector3& point) {
				return Vector3(std::round(point.x) + 0.0f, 0.0f, std::round(point.z) + 0.0f);
			};
			const Vector3 forward = GetCameraForward();
			{
				Collision::RaycastHit hit;
				const auto isStatic = [](const Component::Collider& collider) { return collider.IsStatic(); };
				if (Manager::ColliderManager::Instance().Raycast(
					m_cameraPosition, forward, MaximumDistance, LayerMask::Everything(), hit, nullptr, isStatic)) {
					Vector3 point = hit.Point;
					if (hit.Normal.y < FloorNormalMinimumY) {
						Vector3 away(hit.Normal.x, 0.0f, hit.Normal.z);
						if (away.LengthSquared() > 1.0e-6f) {
							away.Normalize();
							point += away * WallClearance;
						}
					}
					return RoundToFloor(point);
				}
			}
			// 何にも当たらない時（床の無い所を見ている）は、床の高さ（Y=0）の面との交点。それも無い・遠すぎる時は、カメラの前方。
			if (forward.y < -0.05f && m_cameraPosition.y > 0.0f) {
				const float distance = -m_cameraPosition.y / forward.y;
				if (distance <= MaximumDistance) {
					return RoundToFloor(m_cameraPosition + forward * distance);
				}
			}
			const Vector3 ahead = m_cameraPosition + forward * CameraFocusDistance;
			return RoundToFloor(ahead);
		}

		//----------------------------------------------------------------------------
		//! 種類kindの物を、シーン窓のカメラが見ている所へ足し、選ぶ。
		//! @detail Sceneは作り直さないので、止めた所の状態はそのまま。読み取り専用のマップでは足さない。
		//----------------------------------------------------------------------------
		void SceneEditor::AddObject(const std::string& kind)
		{
			if (!m_host->CanEdit()) {
				return;
			}
			CommitPendingEdit();
			EndMotionPreview();
			const std::string name = m_host->AddObject(kind, GetAddPosition());
			if (name.empty()) {
				return;
			}
			Select(name, true);
			SetStatus("「" + name + "」を足しました。");
		}

		//----------------------------------------------------------------------------
		//! 選んだ物を複製し、複製を選ぶ。
		//! @detail 消せる種類（足せる種類）の物だけを複製する。
		//----------------------------------------------------------------------------
		void SceneEditor::DuplicateSelected()
		{
			GameObject* selected = FindSelected();
			if (!selected || !m_host->CanRemoveObject(*selected)) {
				return;
			}
			CommitPendingEdit();
			EndMotionPreview();
			const std::string source = selected->GetName();
			const std::string name = m_host->DuplicateObject(source);
			if (name.empty()) {
				return;
			}
			Select(name, true);
			SetStatus("「" + source + "」を複製して「" + name + "」を作りました。");
		}

		//----------------------------------------------------------------------------
		//! 選んだ物を消し、Sceneを作り直す。
		//! @detail 作り直すので、止めた所の状態は最初の配置へ戻る。消した物の操作は、元に戻せない。
		//----------------------------------------------------------------------------
		void SceneEditor::RemoveSelected()
		{
			GameObject* selected = FindSelected();
			if (!selected || !m_host->CanRemoveObject(*selected)) {
				return;
			}
			CommitPendingEdit();
			EndMotionPreview();
			const std::string name = selected->GetName();
			if (!m_host->RemoveObject(name)) {
				return;
			}
			// 消した物の操作は、元に戻せない。同じ名前で足し直した別の物へ当たらないよう、履歴から外す。
			m_history.RemoveObject(name);
			// 動いている物をその場で壊さず、保存データからSceneを作り直す（止まったまま、最初の配置になる）。
			ClearSelection();
			m_host->CaptureKindValues();
			m_isAdvancing = false;
			m_stepRequested = false;
			m_host->RequestRebuild();
			SetStatus("「" + name + "」を消しました（Sceneを作り直したので、最初の配置へ戻りました）。");
		}

		//----------------------------------------------------------------------------
		//! ゲームが進む前に呼ぶ。確かめ用の再生を終え、その場だけの変更を元に戻す履歴から外す。
		//! @detail 確定していない操作も、ここで確定する。
		//----------------------------------------------------------------------------
		void SceneEditor::PrepareToAdvance()
		{
			CommitPendingEdit();
			EndMotionPreview();
			// その場だけの変更（プレイ中に動いた物の移動）は、ゲームが進むと「変える前」が意味を失うので、元に戻せなくする。
			m_history.RemoveTemporary();
		}

		//----------------------------------------------------------------------------
		//! 種類ごとの調整値を保存データへ写し、ファイルへ書く。
		//! @detail 読み取り専用のマップでは何もしない。書けなかった時はエラーのログを出す。
		//----------------------------------------------------------------------------
		void SceneEditor::Save()
		{
			if (!m_host->CanEdit()) {
				return;
			}
			CommitPendingEdit();
			// 置き方は、エディタで変えた時にもう保存データへ写してある。ここでは種類ごとの調整値だけを写す
			// （プレイ中に動いた位置を、最初の配置として保存しない）。
			m_host->CaptureKindValues();
			if (!m_host->SaveScene()) {
				Engine::LogError("シーンを保存できませんでした。");
			}
		}

		//----------------------------------------------------------------------------
		//! 窓を閉じてよいかを調べ、保存していない変更があれば、保存するか尋ねる。
		//! @detail はい：保存して閉じる / いいえ：捨てて閉じる / キャンセル・保存の失敗：閉じない。
		//! Sceneの登録が無い時と、読み取り専用のマップでは、尋ねずに閉じてよいとする。
		//----------------------------------------------------------------------------
		bool SceneEditor::ConfirmClose()
		{
			if (!m_host || !m_host->CanEdit()) {
				return true;
			}
			CommitPendingEdit();
			m_host->CaptureKindValues();
			if (!m_host->HasUnsavedChanges()) {
				return true;
			}
			// 確認の窓を押せるよう、ゲームがマウスを取り込んでいれば放す
			// （取り込んだままだと、カーソルが見えず窓の中に閉じ込められている）。
			Manager::InputManager::Instance().SetMouseLocked(false);
			const int answer = MessageBoxW(Application::GetWindowHandle(),
				L"保存していない変更があります。保存してから閉じますか？",
				L"シーンエディタ", MB_YESNOCANCEL | MB_ICONWARNING);
			if (answer == IDCANCEL) {
				return false;
			}
			if (answer == IDYES && !m_host->SaveScene()) {
				Engine::LogError("シーンを保存できなかったので、閉じるのをやめました。");
				return false;
			}
			return true;
		}

		//----------------------------------------------------------------------------
		//! 保存していない変更を捨てて、保存した状態へ戻す。
		//! @detail ファイルから読み直し、Sceneを作り直す。元に戻す履歴も消える。
		//----------------------------------------------------------------------------
		void SceneEditor::Revert()
		{
			CommitPendingEdit();
			EndMotionPreview();
			if (m_host->RevertScene()) {
				// 戻した後の値は履歴の値と合わないので、履歴を空にする。
				m_history.Clear();
				m_isAdvancing = false;
				m_stepRequested = false;
				m_host->RequestRebuild();
				SetStatus("保存した状態へ戻しました。");
			}
			else {
				Engine::LogError("保存データを読み直せませんでした。");
			}
		}

		//----------------------------------------------------------------------------
		//! 直前の操作を元に戻す。
		//! @detail 確定していない操作があれば、先に確定してから、それを戻す。
		//----------------------------------------------------------------------------
		void SceneEditor::Undo()
		{
			CommitPendingEdit();
			if (!m_history.CanUndo()) {
				return;
			}
			const EditRecord record = m_history.Undo();
			ApplyRecord(record, record.After, record.Before, "元に戻す");
		}

		//----------------------------------------------------------------------------
		//! 元に戻した操作をやり直す。
		//----------------------------------------------------------------------------
		void SceneEditor::Redo()
		{
			CommitPendingEdit();
			if (!m_history.CanRedo()) {
				return;
			}
			const EditRecord record = m_history.Redo();
			ApplyRecord(record, record.Before, record.After, "やり直す");
		}

		//----------------------------------------------------------------------------
		//! 記録のfromからtoへ、違う値だけを読み込む。
		//! @detail 物が見つからなければ警告のログを出して何もしない。
		//! 読み込んだ後は、同じ種類の物へ調整値を写し、保存データへも写して、その物を選ぶ。
		//----------------------------------------------------------------------------
		void SceneEditor::ApplyRecord(const EditRecord& record, const Json& from, const Json& to, const char* verb)
		{
			GameObject* object = FindObject(record.ObjectName);
			if (!object) {
				Engine::LogWarning(std::string(verb) + "：" + record.ObjectName + " が見つかりません。");
				return;
			}
			EndMotionPreview();
			// その操作で変わった値だけを読み戻す。ゲームが進んだ後でも、操作と関係ない値（進んだ位置など）は今のまま残る。
			ReadObjectValues(*object, MakeChangedValues(to, from), PropertyScopeFilter::All);
			// 種類ごとの調整値も戻したので、同じ種類の他の物へも写す。
			PropagateKindValues(*object);
			NotifyValuesChanged(*object);
			// 保存データも同じ規則で戻す（今の値が保存データと同じだった値だけ）。
			m_host->CaptureEdit(*object, from, to);
			Select(record.ObjectName, true);
			// 戻した直後の値を、次の操作の「変更前」にする（同じフレームに値が変わっても、戻す前の値を記録しない）。
			TakeSnapshot(*object);
		}

		// =====================================================================================
		// 元に戻すための記録
		// =====================================================================================
		//----------------------------------------------------------------------------
		//! まだ何も触っていない間、選んでいる物の値を毎フレーム控える。
		//! @detail 確定していない操作がある間は、控えを変えない。
		//----------------------------------------------------------------------------
		void SceneEditor::BeginEditTracking(GameObject* selected)
		{
			if (m_hasPendingEdit) {
				return;
			}
			// まだ何も触っていない間は、毎フレーム選んでいる物の値を控えておく
			// （触り始めたフレームの値は、もう変わっているため）。
			if (selected) {
				TakeSnapshot(*selected);
			}
			else {
				m_snapshotName.clear();
			}
		}

		//----------------------------------------------------------------------------
		//! 物の今の値を「変更前」として控える。
		//! @detail 値はWriteObjectValues（全ての層）の形で控える。
		//----------------------------------------------------------------------------
		void SceneEditor::TakeSnapshot(GameObject& object)
		{
			m_snapshotName = object.GetName();
			m_snapshot = WriteObjectValues(object, PropertyScopeFilter::All);
		}

		//----------------------------------------------------------------------------
		//! 選んでいる物の値を変えた事を記録する。
		//! @detail 操作の最初のフレームで、控えていた値を「変更前」にした、確定していない操作を作る。
		//! 控えが選んでいる物の物でない時は、記録しない。
		//----------------------------------------------------------------------------
		void SceneEditor::MarkEdited(const char* label)
		{
			// 止まったままの画面へ、変えた結果を出させる。保存データへは、操作が終わった時（CommitPendingEdit）に写す。
			if (GameObject* selected = FindSelected()) {
				NotifyValuesChanged(*selected);
			}
			if (m_hasPendingEdit || m_snapshotName.empty() || m_snapshotName != m_selectedName) {
				return;
			}
			m_hasPendingEdit = true;
			m_pendingEdit = {};
			m_pendingEdit.ObjectName = m_snapshotName;
			m_pendingEdit.Label = label;
			m_pendingEdit.Before = m_snapshot;
		}

		//----------------------------------------------------------------------------
		//! どの部品もギズモも使われなくなったら、1回の操作として確定する。
		//----------------------------------------------------------------------------
		void SceneEditor::EndEditTracking()
		{
			// どの部品もギズモも使われなくなったら、1回の操作として確定する。
			if (m_hasPendingEdit && !ImGui::IsAnyItemActive() && !ImGuizmo::IsUsing()) {
				CommitPendingEdit();
			}
		}

		//----------------------------------------------------------------------------
		//! 確定していない操作の「変更後」を取り、保存データへ写して履歴へ積む。
		//! @detail 値が変わっていなければ積まない。保存データを変えなかった操作は、その場だけの操作（IsTemporary）として積む。
		//! 物が見つからない時は、操作を捨てる。
		//----------------------------------------------------------------------------
		void SceneEditor::CommitPendingEdit()
		{
			if (!m_hasPendingEdit) {
				return;
			}
			m_hasPendingEdit = false;
			GameObject* object = FindObject(m_pendingEdit.ObjectName);
			if (object) {
				m_pendingEdit.After = WriteObjectValues(*object, PropertyScopeFilter::All);
				if (m_pendingEdit.After != m_pendingEdit.Before) {
					// エディタで変えた値を保存データへ写す。プレイ中に動いた値（進んだ後のPlayerの位置など）は写されず、
					// その場だけの変更になる。
					const ISceneEditorHost::EditCapture capture =
						m_host->CaptureEdit(*object, m_pendingEdit.Before, m_pendingEdit.After);
					m_pendingEdit.IsTemporary = !capture.HasChanged;
					if (capture.HasSkipped && m_temporaryNoticeName != m_pendingEdit.ObjectName) {
						m_temporaryNoticeName = m_pendingEdit.ObjectName;
						Engine::LogInfo("「" + m_pendingEdit.ObjectName +
							"」はプレイ中に動いた物なので、その値の変更はこの場だけです（最初の配置には入りません）。"
							"最初の配置を変えるには、F5で最初の配置へ戻してから動かしてください。");
					}
					m_history.Push(std::move(m_pendingEdit));
				}
			}
			m_pendingEdit = {};
			m_snapshotName.clear();
		}

		// =====================================================================================
		// カメラ
		// =====================================================================================
		//----------------------------------------------------------------------------
		//! 直前まで描いていたカメラの位置と向きから、自由カメラを始める。
		//! @detail ビュー行列から向きを取り出せない時は、自由カメラの位置と向きを変えない。
		//----------------------------------------------------------------------------
		void SceneEditor::InitializeCameraFromCurrentView()
		{
			// 直前まで描いていたカメラ（Playerを追うカメラ）の位置と向きから始める。
			const Matrix4x4 inverse = Renderer::GetCurrentViewMatrix().Invert();
			Vector3 forward(inverse._31, inverse._32, inverse._33);
			if (std::isfinite(forward.x) && std::isfinite(forward.y) && std::isfinite(forward.z) &&
				forward.LengthSquared() > 1.0e-6f) {
				forward.Normalize();
				m_cameraPosition = inverse.Translation();
				m_cameraYaw = std::atan2(forward.x, forward.z);
				m_cameraPitch = std::clamp(std::asin(std::clamp(forward.y, -1.0f, 1.0f)), -CameraPitchLimit, CameraPitchLimit);
				m_hasCameraPosition = true;
			}
			RebuildCameraMatrices();
		}

		//----------------------------------------------------------------------------
		//! 自由カメラの前方の向きを返す。
		//! @detail 向きは+Zを0として+Xへ回すと正のYawと、上向きが正のPitchから求める。
		//----------------------------------------------------------------------------
		Vector3 SceneEditor::GetCameraForward() const noexcept
		{
			const float cosPitch = std::cos(m_cameraPitch);
			return Vector3(cosPitch * std::sin(m_cameraYaw), std::sin(m_cameraPitch), cosPitch * std::cos(m_cameraYaw));
		}

		//----------------------------------------------------------------------------
		//! シーン窓でのマウスとキーの操作で、自由カメラを動かす。
		//! @detail 右ドラッグ：見回す（WASD・Q・Eで飛ぶ）。中ドラッグ（手のツールでは左ドラッグ）：平行移動。
		//! Alt＋左ドラッグ：選んだ物（無ければ前方）を中心に回る。ホイール：前後。Shiftで速くなる。
		//----------------------------------------------------------------------------
		void SceneEditor::UpdateSceneCamera()
		{
			const ImGuiIO& io = ImGui::GetIO();
			const bool hovered = m_sceneView.IsHovered;

			// ドラッグはシーン窓の画像の上で始めた時だけ受け付け、始めた後は窓の外へ出ても続ける。
			if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
				m_isLooking = true;
			}
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
				m_isLooking = false;
			}
			if (hovered && io.KeyAlt && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
				// Alt＋左ドラッグ：選んだ物（無ければ前方）を中心に回る。
				m_isOrbiting = true;
				m_orbitPivot = m_cameraPosition + GetCameraForward() * CameraFocusDistance;
				if (GameObject* selected = FindSelected()) {
					if (const auto* transform = selected->GetComponent<Component::Transform>()) {
						m_orbitPivot = transform->GetPosition();
					}
				}
			}
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
				m_isOrbiting = false;
			}
			const bool startsPan = hovered && !io.KeyAlt &&
				(ImGui::IsMouseClicked(ImGuiMouseButton_Middle) ||
					(m_tool == Tool::View && ImGui::IsMouseClicked(ImGuiMouseButton_Left)));
			if (startsPan) {
				m_isPanning = true;
			}
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle) && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
				m_isPanning = false;
			}

			const float speed = m_cameraSpeed * (io.KeyShift ? CameraFastMultiplier : 1.0f);
			if (m_isLooking || m_isOrbiting) {
				const float distance = (m_orbitPivot - m_cameraPosition).Length();
				m_cameraYaw += DirectX::XMConvertToRadians(io.MouseDelta.x * CameraLookDegreesPerPixel);
				m_cameraPitch = std::clamp(
					m_cameraPitch - DirectX::XMConvertToRadians(io.MouseDelta.y * CameraLookDegreesPerPixel),
					-CameraPitchLimit, CameraPitchLimit);
				if (m_isOrbiting) {
					// 中心からの距離を保ったまま、向きに合わせて位置を回す。
					m_cameraPosition = m_orbitPivot - GetCameraForward() * distance;
				}
			}

			const Vector3 forward = GetCameraForward();
			const Vector3 right(std::cos(m_cameraYaw), 0.0f, -std::sin(m_cameraYaw));
			const Vector3 up = forward.Cross(right);

			// Unityのシーンビューと同じく、右ドラッグ中だけWASDとQ・Eで飛ぶ。
			if (m_isLooking) {
				Vector3 move = Vector3::Zero;
				if (ImGui::IsKeyDown(ImGuiKey_W)) { move += forward; }
				if (ImGui::IsKeyDown(ImGuiKey_S)) { move -= forward; }
				if (ImGui::IsKeyDown(ImGuiKey_D)) { move += right; }
				if (ImGui::IsKeyDown(ImGuiKey_A)) { move -= right; }
				if (ImGui::IsKeyDown(ImGuiKey_E)) { move += Vector3::UnitY; }
				if (ImGui::IsKeyDown(ImGuiKey_Q)) { move -= Vector3::UnitY; }
				if (move.LengthSquared() > 0.0f) {
					move.Normalize();
					m_cameraPosition += move * CameraMoveSpeed * speed * io.DeltaTime;
				}
			}
			if (m_isPanning) {
				m_cameraPosition += (-right * io.MouseDelta.x + up * io.MouseDelta.y) * CameraPanPerPixel * speed;
			}
			if (hovered && io.MouseWheel != 0.0f) {
				m_cameraPosition += forward * io.MouseWheel * CameraWheelStep * speed;
			}
			RebuildCameraMatrices();
		}

		//----------------------------------------------------------------------------
		//! 自由カメラの位置と向き・シーン窓の大きさから、ビュー行列と射影行列を作り直す。
		//! @detail シーン窓の大きさがまだ決まっていない時は、画面の大きさで縦横比を決める。
		//----------------------------------------------------------------------------
		void SceneEditor::RebuildCameraMatrices()
		{
			m_view = DirectX::XMMatrixLookToLH(m_cameraPosition, GetCameraForward(), Vector3::UnitY);
			float width = m_sceneView.RequestedSize.x;
			float height = m_sceneView.RequestedSize.y;
			if (width < 1.0f || height < 1.0f) {
				width = static_cast<float>(Application::GetScreenWidth());
				height = static_cast<float>(Application::GetScreenHeight());
			}
			m_projection = DirectX::XMMatrixPerspectiveFovLH(
				DirectX::XMConvertToRadians(CameraFieldOfViewDegrees), height > 0.0f ? width / height : 1.0f,
				CameraNearPlane, CameraFarPlane);
		}

		//----------------------------------------------------------------------------
		//! 自由カメラを、向きはそのままでtargetへ寄せる。
		//! @detail targetから、前方の逆へCameraFocusDistanceだけ離れた所に置く。
		//----------------------------------------------------------------------------
		void SceneEditor::FocusOn(const Vector3& target)
		{
			m_cameraPosition = target - GetCameraForward() * CameraFocusDistance;
			m_hasCameraPosition = true;
			RebuildCameraMatrices();
		}

		// =====================================================================================
		// 選択
		// =====================================================================================
		//----------------------------------------------------------------------------
		//! 名前がnameのGameObjectを探す。
		//! @detail 同じ名前の物が何個かある時は、GameObjectManagerの並びで最初の物を返す。
		//----------------------------------------------------------------------------
		GameObject* SceneEditor::FindObject(const std::string& name) const
		{
			if (name.empty()) {
				return nullptr;
			}
			for (GameObject* object : Manager::GameObjectManager::Instance().GetGameObjects()) {
				if (object && object->GetName() == name) {
					return object;
				}
			}
			return nullptr;
		}

		//----------------------------------------------------------------------------
		//! 名前がnameの物を選ぶ。
		//! @detail 選び直す時は、確定していない操作を先に確定する。
		//! 地点の並びを持つ物は、最初の配置の間だけ、最初の地点をギズモの対象にする。
		//----------------------------------------------------------------------------
		void SceneEditor::Select(const std::string& name, bool revealInHierarchy)
		{
			if (m_selectedName == name) {
				m_shouldRevealSelection = m_shouldRevealSelection || revealInHierarchy;
				return;
			}
			CommitPendingEdit();
			m_selectedName = name;
			m_selectedPoint = -1;
			m_shouldRevealSelection = revealInHierarchy;
			m_snapshotName.clear();
			// 地点の並びを持つ物（Enemy）は、最初の地点をギズモの対象にする。
			if (GameObject* selected = FindSelected()) {
				// 選んだフレームのうちに値が変わっても記録できるよう、今の値を控える。
				TakeSnapshot(*selected);
				// プレイの途中で止めた時は、物は最初の地点から離れているので、本体（その場で動かせる）を対象にする。
				std::vector<Vector3> points;
				if (!m_hasProgressed && FindWorldPoints(*selected, points) && !points.empty()) {
					m_selectedPoint = 0;
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 選択を外す。
		//! @detail 確定していない操作を先に確定する。
		//----------------------------------------------------------------------------
		void SceneEditor::ClearSelection()
		{
			CommitPendingEdit();
			m_selectedName.clear();
			m_selectedPoint = -1;
			m_snapshotName.clear();
		}

		//----------------------------------------------------------------------------
		//! sourceの種類ごとの調整値を、同じ種類の全ての物へ写す。
		//! @detail 種類ごとの調整値は、同じ種類の全ての物で同じにする。写した物の全Componentへ知らせる。
		//----------------------------------------------------------------------------
		void SceneEditor::PropagateKindValues(GameObject& source)
		{
			// JSONを通すと角度などが丸まるので、触った1体も含めて同じ値を読み込み、全個体を揃える。
			const Json values = WriteObjectValues(source, PropertyScopeFilter::KindOnly);
			for (GameObject* object : Manager::GameObjectManager::Instance().GetGameObjects()) {
				if (IsNamed(object) && object->GetKind() == source.GetKind()) {
					ReadObjectValues(*object, values, PropertyScopeFilter::KindOnly);
					NotifyValuesChanged(*object);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! エディタが値を変えた物の全Componentへ知らせる。
		//! @detail 止まったままの画面へ、変えた結果を出させる。動いているComponentのOnEditorValuesChangedを呼ぶ。
		//----------------------------------------------------------------------------
		void SceneEditor::NotifyValuesChanged(GameObject& object)
		{
			for (const auto& component : object.GetComponents()) {
				if (component->IsActive()) {
					component->OnEditorValuesChanged();
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 確かめ用のモーションの再生を終える。
		//! @detail 確かめていた物のAnimatorを、ゲームのモーションへ戻す。確かめていなければ何もしない。
		//----------------------------------------------------------------------------
		void SceneEditor::EndMotionPreview()
		{
			if (m_previewName.empty()) {
				return;
			}
			if (GameObject* object = FindObject(m_previewName)) {
				if (auto* animator = object->GetComponent<Component::Animator>()) {
					animator->EndPreview();
				}
				NotifyValuesChanged(*object);
			}
			m_previewName.clear();
			m_isPreviewPlaying = false;
		}

		//----------------------------------------------------------------------------
		//! 知らせたい事を、ログへ流してステータスバーに出す。
		//----------------------------------------------------------------------------
		void SceneEditor::SetStatus(std::string message)
		{
			// ステータスバーは最後のログを出すので、知らせたいことはログへ流す（コンソールにも残る）。
			Engine::LogInfo(message);
		}

		// =====================================================================================
		// シーン窓の上に描く物
		// =====================================================================================
		//----------------------------------------------------------------------------
		//! ワールド座標を、シーン窓の画像の上の座標へ変える。
		//! @detail 自由カメラの行列を使う。奥行きが0～1の外側（カメラの後ろ・描画距離の外）ならfalse。
		//----------------------------------------------------------------------------
		bool SceneEditor::ProjectToScene(const Vector3& world, ImVec2& outScreen) const
		{
			const DirectX::SimpleMath::Viewport viewport(
				m_sceneView.ImagePosition.x, m_sceneView.ImagePosition.y, m_sceneView.ImageSize.x, m_sceneView.ImageSize.y);
			const Vector3 projected = viewport.Project(world, m_projection, m_view, Matrix4x4::Identity);
			if (!std::isfinite(projected.x) || !std::isfinite(projected.y) || !std::isfinite(projected.z) ||
				projected.z < 0.0f || projected.z > 1.0f) {
				return false;
			}
			outScreen = ImVec2(projected.x, projected.y);
			return true;
		}

		//----------------------------------------------------------------------------
		//! シーン窓の画像の上に、ギズモ・選んだ物の枠・地点の印を描き、ギズモとクリックでの選択を処理する。
		//! @detail 地点の印をクリックしたフレームは、物を選び直さない。
		//----------------------------------------------------------------------------
		void SceneEditor::DrawSceneOverlays(GameObject* selected)
		{
			ImDrawList* drawList = ImGui::GetWindowDrawList();
			if (m_showSceneGizmos) {
				DrawGizmos(m_sceneView.ImagePosition, m_sceneView.ImageSize, drawList, m_view, m_projection);
			}
			bool isPointClicked = false;
			if (selected) {
				DrawSelectionOutline(*selected);
				isPointClicked = DrawWorldPoints(*selected);
			}
			HandleGizmo(selected);
			if (!isPointClicked) {
				HandlePicking();
			}
		}

		//----------------------------------------------------------------------------
		//! 全GameObjectの全Componentに、床の上のデバッグ描画（OnDrawGizmos）を描かせる。
		//! @detail シーン窓と、プレイ中の全画面の両方で使う。動いていないComponentには描かせない。
		//----------------------------------------------------------------------------
		void SceneEditor::DrawGizmos(const ImVec2& position, const ImVec2& size, ImDrawList* drawList,
			const Matrix4x4& view, const Matrix4x4& projection)
		{
			// 全GameObjectの全Componentに、床の上のデバッグ描画（OnDrawGizmos）を描かせる。
			Gizmos::Target target;
			target.DrawList = drawList;
			target.View = view;
			target.Projection = projection;
			target.Position = position;
			target.Size = size;
			Gizmos::Begin(target);
			for (GameObject* object : Manager::GameObjectManager::Instance().GetGameObjects()) {
				if (!object) {
					continue;
				}
				for (const auto& component : object->GetComponents()) {
					if (component->IsActive()) {
						component->OnDrawGizmos();
					}
				}
			}
			Gizmos::End();
		}

		//----------------------------------------------------------------------------
		//! 選んだ物の枠を描く。
		//! @detail 当たり判定があれば、その形の箱（BoxColliderは向きのある箱、ほかは軸に沿った箱）を描く。
		//! 当たり判定の無い物は、位置に十字を描く。
		//----------------------------------------------------------------------------
		void SceneEditor::DrawSelectionOutline(GameObject& selected)
		{
			ImDrawList* drawList = ImGui::GetWindowDrawList();
			const auto drawLine = [&](const Vector3& from, const Vector3& to) {
				ImVec2 screenFrom;
				ImVec2 screenTo;
				// 片方でもカメラの後ろなら描かない（裏返った線を出さない）。
				if (ProjectToScene(from, screenFrom) && ProjectToScene(to, screenTo)) {
					drawList->AddLine(screenFrom, screenTo, OutlineColor, 2.0f);
				}
			};
			// 箱の8つの角を辺でつなぐ。角は「X・Y・Zそれぞれの－側か＋側か」を下位3ビットに持つ番号で並べる。
			const auto drawBox = [&](const std::array<Vector3, 8>& corners) {
				for (int corner = 0; corner < 8; ++corner) {
					for (int axis = 0; axis < 3; ++axis) {
						const int other = corner | (1 << axis);
						if (other != corner) {
							drawLine(corners[static_cast<std::size_t>(corner)], corners[static_cast<std::size_t>(other)]);
						}
					}
				}
			};

			// 当たり判定があれば、今のTransformに合わせた形の枠を描く。
			auto* collider = selected.GetComponent<Component::Collider>();
			if (collider && collider->SyncBounds()) {
				std::array<Vector3, 8> corners{};
				if (const auto* box = dynamic_cast<Component::BoxCollider*>(collider)) {
					const Component::OrientedBoundingBox& bounds = box->GetWorldBounds();
					for (int corner = 0; corner < 8; ++corner) {
						Vector3 point = bounds.Center;
						for (int axis = 0; axis < 3; ++axis) {
							const float sign = (corner & (1 << axis)) ? 1.0f : -1.0f;
							const float extent = axis == 0 ? bounds.HalfExtents.x : (axis == 1 ? bounds.HalfExtents.y : bounds.HalfExtents.z);
							point += bounds.Axis[axis] * (extent * sign);
						}
						corners[static_cast<std::size_t>(corner)] = point;
					}
				}
				else {
					const Component::AxisAlignedBoundingBox& bounds = collider->GetBroadPhaseBounds();
					for (int corner = 0; corner < 8; ++corner) {
						corners[static_cast<std::size_t>(corner)] = Vector3(
							(corner & 1) ? bounds.Max.x : bounds.Min.x,
							(corner & 2) ? bounds.Max.y : bounds.Min.y,
							(corner & 4) ? bounds.Max.z : bounds.Min.z);
					}
				}
				drawBox(corners);
				return;
			}

			// 当たり判定の無い物（目標地点など）は、位置に十字を描く。
			if (const auto* transform = selected.GetComponent<Component::Transform>()) {
				const Vector3 position = transform->GetPosition();
				constexpr float CrossSize = 20.0f;
				drawLine(position - Vector3(CrossSize, 0.0f, 0.0f), position + Vector3(CrossSize, 0.0f, 0.0f));
				drawLine(position - Vector3(0.0f, 0.0f, CrossSize), position + Vector3(0.0f, 0.0f, CrossSize));
				drawLine(position, position + Vector3(0.0f, CrossSize * 2.0f, 0.0f));
			}
		}

		//----------------------------------------------------------------------------
		//! 選んだ物が持つ地点の並びを、線と番号付きの印で描く。
		//! @detail 印をクリックすると、その地点がギズモの対象になる。
		//! 手のツール・Alt・ギズモの上のクリックでは選ばない。
		//----------------------------------------------------------------------------
		bool SceneEditor::DrawWorldPoints(GameObject& selected)
		{
			std::vector<Vector3> points;
			if (!FindWorldPoints(selected, points) || points.empty()) {
				return false;
			}
			ImDrawList* drawList = ImGui::GetWindowDrawList();
			const ImGuiIO& io = ImGui::GetIO();
			// 地点を順につなぐ（最後の地点からは最初の地点へ戻る）。
			for (std::size_t index = 0; index < points.size() && points.size() >= 2; ++index) {
				ImVec2 from;
				ImVec2 to;
				if (ProjectToScene(points[index], from) && ProjectToScene(points[(index + 1) % points.size()], to)) {
					drawList->AddLine(from, to, PointPathColor, 2.0f);
				}
			}
			// 地点の印と番号。印をクリックすると、その地点がギズモの対象になる。
			bool isClicked = false;
			const bool canClick = m_sceneView.IsHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
				!io.KeyAlt && m_tool != Tool::View && !IsOverGizmo();
			for (std::size_t index = 0; index < points.size(); ++index) {
				ImVec2 screen;
				if (!ProjectToScene(points[index], screen)) {
					continue;
				}
				const bool isSelected = static_cast<int>(index) == m_selectedPoint;
				drawList->AddCircleFilled(screen, PointRadius, isSelected ? PointSelectedColor : PointColor);
				char label[16];
				std::snprintf(label, sizeof(label), "%d", static_cast<int>(index) + 1);
				drawList->AddText(ImVec2(screen.x + PointRadius + 2.0f, screen.y - PointRadius), IM_COL32_WHITE, label);
				const float dx = io.MousePos.x - screen.x;
				const float dy = io.MousePos.y - screen.y;
				if (canClick && !isClicked && dx * dx + dy * dy <= PointClickRadius * PointClickRadius) {
					m_selectedPoint = static_cast<int>(index);
					isClicked = true;
				}
			}
			return isClicked;
		}

		//----------------------------------------------------------------------------
		//! 選んだ物（または選んだ地点）を、ImGuizmoのギズモで動かす。
		//! @detail 地点を選んでいる時は、その地点だけを移動のギズモで動かす。
		//! それ以外は、選んでいるツールで物のTransformを動かす。Ctrlを押している間はスナップする。
		//! 読み取り専用のマップと、手のツールの時は描かない。
		//----------------------------------------------------------------------------
		void SceneEditor::HandleGizmo(GameObject* selected)
		{
			m_isGizmoShown = false;
			if (!selected || !m_host->CanEdit() || m_tool == Tool::View) {
				return;
			}
			const ImGuiIO& io = ImGui::GetIO();
			ImGuizmo::SetOrthographic(false);
			ImGuizmo::SetDrawlist();
			ImGuizmo::SetRect(m_sceneView.ImagePosition.x, m_sceneView.ImagePosition.y, m_sceneView.ImageSize.x, m_sceneView.ImageSize.y);

			// 地点を選んでいる時は、その地点だけを移動のギズモで動かす。
			std::vector<Vector3> points;
			Component::Component* pointsOwner = FindWorldPoints(*selected, points);
			if (pointsOwner && m_selectedPoint >= 0 && m_selectedPoint < static_cast<int>(points.size())) {
				Vector3& point = points[static_cast<std::size_t>(m_selectedPoint)];
				Matrix4x4 matrix = Matrix4x4::CreateTranslation(point);
				const float snap[3] = { SnapTranslation, SnapTranslation, SnapTranslation };
				m_isGizmoShown = true;
				if (ImGuizmo::Manipulate(
					&m_view.m[0][0], &m_projection.m[0][0], ImGuizmo::TRANSLATE, ImGuizmo::WORLD,
					&matrix.m[0][0], nullptr, io.KeyCtrl ? snap : nullptr)) {
					point = matrix.Translation();
					WorldPointsVisitor replace(points);
					pointsOwner->Reflect(replace);
					MarkEdited("地点の移動");
				}
				return;
			}

			auto* transform = selected->GetComponent<Component::Transform>();
			if (!transform) {
				return;
			}
			// 位置が他の値から決まる物（Enemy・カメラ）は、プレイの途中で止めた時だけ、その場で動かせる
			// （移動と回転。保存されない）。
			// 最初の配置では巡回路の最初の地点に立つので、地点の方を動かす。
			if (selected->IsTransformDerived() && (!m_hasProgressed || m_tool == Tool::Scale)) {
				return;
			}
			ImGuizmo::OPERATION operation = ImGuizmo::TRANSLATE;
			float snapValue = SnapTranslation;
			const char* label = "移動";
			if (m_tool == Tool::Rotate) {
				operation = ImGuizmo::ROTATE;
				snapValue = SnapRotationDegrees;
				label = "回転";
			}
			else if (m_tool == Tool::Scale) {
				operation = ImGuizmo::SCALE;
				snapValue = SnapScale;
				label = "拡縮";
			}
			// 拡縮は物の軸に沿ってしか掛けられないので、いつも物の向きに合わせる。
			const ImGuizmo::MODE mode =
				(m_isGizmoLocal || operation == ImGuizmo::SCALE) ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
			const float snap[3] = { snapValue, snapValue, snapValue };
			Matrix4x4 matrix = transform->GetMatrix();
			m_isGizmoShown = true;
			if (ImGuizmo::Manipulate(
				&m_view.m[0][0], &m_projection.m[0][0], operation, mode,
				&matrix.m[0][0], nullptr, io.KeyCtrl ? snap : nullptr)) {
				// 動かした種類の値だけを書く（行列を分解した時の誤差を、触っていない値へ入れない）。
				// 分解できない行列（拡大率0など）の時は、今の値を残す。
				Vector3 scale;
				Quaternion rotation;
				Vector3 position;
				if (matrix.Decompose(scale, rotation, position)) {
					if (operation == ImGuizmo::TRANSLATE) {
						transform->SetPosition(position);
					}
					else if (operation == ImGuizmo::ROTATE) {
						transform->SetRotation(rotation);
					}
					else {
						transform->SetScale(scale);
					}
					MarkEdited(label);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! マウスがギズモの上にあるかを返す。
		//----------------------------------------------------------------------------
		bool SceneEditor::IsOverGizmo() const
		{
			// ImGuizmo::IsOverは最後にManipulateを呼んだ時のギズモで判定するので、描いていない時は見ない。
			return m_isGizmoShown && ImGuizmo::IsOver();
		}

		//----------------------------------------------------------------------------
		//! シーン窓の画像のクリックで、当たり判定を持つ物を選び直す。
		//! @detail 当たり判定を持つ、名前の付いた物のうち、一番手前の物を選ぶ。何にも当たらなければ選択を外す。
		//----------------------------------------------------------------------------
		void SceneEditor::HandlePicking()
		{
			const ImGuiIO& io = ImGui::GetIO();
			// 画像の外のクリック、ギズモをつかむクリック、手のツール・Alt（視点の操作）のクリックでは選び直さない。
			if (!m_sceneView.IsHovered || !ImGui::IsMouseClicked(ImGuiMouseButton_Left) || io.KeyAlt ||
				m_tool == Tool::View || IsOverGizmo() || ImGuizmo::IsUsing()) {
				return;
			}
			// カーソルの位置を通る、手前の面から奥の面までの直線を作る。
			const DirectX::SimpleMath::Viewport viewport(
				m_sceneView.ImagePosition.x, m_sceneView.ImagePosition.y, m_sceneView.ImageSize.x, m_sceneView.ImageSize.y);
			const Vector3 nearPoint = viewport.Unproject(
				Vector3(io.MousePos.x, io.MousePos.y, 0.0f), m_projection, m_view, Matrix4x4::Identity);
			const Vector3 farPoint = viewport.Unproject(
				Vector3(io.MousePos.x, io.MousePos.y, 1.0f), m_projection, m_view, Matrix4x4::Identity);
			Vector3 direction = farPoint - nearPoint;
			const float length = direction.Length();
			if (!std::isfinite(length) || length <= 0.0f) {
				return;
			}
			direction /= length;

			// 当たり判定を持つ、名前の付いた物のうち、一番手前の物を選ぶ。何にも当たらなければ選択を外す。
			Collision::RaycastHit hit;
			const auto isSelectable = [](const Component::Collider& collider) {
				return IsNamed(collider.GetOwner());
			};
			if (Manager::ColliderManager::Instance().Raycast(
				nearPoint, direction, length, LayerMask::Everything(), hit, nullptr, isSelectable, true) &&
				hit.HitCollider && hit.HitCollider->GetOwner()) {
				const std::string& name = hit.HitCollider->GetOwner()->GetName();
				// 地点を選んでいる物の体をクリックしたら、ギズモの対象を本体へ戻す（プレイの途中で、その場で動かせる時）。
				if (name == m_selectedName && m_hasProgressed) {
					m_selectedPoint = -1;
				}
				Select(name, true);
			}
			else {
				ClearSelection();
			}
		}
	} // namespace Editor
} // namespace Engine
