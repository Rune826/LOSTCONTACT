#include "SceneEditor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <utility>
#include <vector>

#include "Gizmos.h"
#include "JsonPropertyVisitor.h"
#include "../Application/Application.h"
#include "../Collision/CollisionTypes.h"
#include "../Component/Collider/BoxCollider/BoxCollider.h"
#include "../Component/Collider/Collider.h"
#include "../Component/Transform/Transform.h"
#include "../GameObject/GameObject.h"
#include "../Manager/ColliderManager/ColliderManager.h"
#include "../Manager/GameObjectManager/GameObjectManager.h"
#include "../Manager/InputManager/InputManager.h"
#include "../Renderer/Renderer.h"
#include "../../Library/Imgui/imgui.h"
#include "../../Library/ImGuizmo/ImGuizmo.h"

namespace Engine {
	namespace Editor {
		namespace {
			// 自由カメラ。画角・描画距離と、動かす速さ。
			constexpr float CameraFieldOfViewDegrees = 60.0f;
			constexpr float CameraNearPlane = 1.0f;
			constexpr float CameraFarPlane = 10000.0f;
			constexpr float CameraMoveSpeed = 300.0f;			// units/s
			constexpr float CameraFastMultiplier = 3.0f;		// Shiftを押している間
			constexpr float CameraLookDegreesPerPixel = 0.2f;
			constexpr float CameraWheelStep = 60.0f;			// ホイール1目盛りで進む距離
			constexpr float CameraPanPerPixel = 1.0f;			// 中ドラッグ1ピクセルで動く距離
			constexpr float CameraFocusDistance = 300.0f;		// Fで寄った時の、選んだ物からの距離
			constexpr float CameraPitchLimit = 1.55f;			// 真上・真下の少し手前（ラジアン）

			// ギズモのスナップ（Ctrlを押している間）。移動は区画の幅150の6分の1、回転は15度、拡縮は0.1。
			constexpr float SnapTranslation = 25.0f;
			constexpr float SnapRotationDegrees = 15.0f;
			constexpr float SnapScale = 0.1f;

			// 選んだ物の枠と、地点の印の見た目。
			constexpr ImU32 OutlineColor = IM_COL32(255, 170, 40, 255);
			constexpr ImU32 PointPathColor = IM_COL32(80, 200, 255, 200);
			constexpr ImU32 PointColor = IM_COL32(80, 200, 255, 255);
			constexpr ImU32 PointSelectedColor = IM_COL32(255, 170, 40, 255);
			constexpr float PointRadius = 9.0f;
			constexpr float PointClickRadius = 13.0f;
			constexpr float StatusSeconds = 3.0f;

			// 窓を初めて開く時の大きさ（ImGuiが動かした後の位置と大きさを覚える）。
			constexpr float HierarchyWidth = 260.0f;
			constexpr float InspectorWidth = 360.0f;
			// 上のバー（編集モードでは3行）の下から並べる。
			constexpr float PanelTop = 105.0f;
			constexpr float PanelMargin = 10.0f;

			// クォータニオンを、X・Y・Z軸の角度（度）へ。Transform::GetEulerAnglesと同じ並びと式。
			Vector3 ToEulerDegrees(const Quaternion& rotation) noexcept
			{
				const float sinPitch = std::clamp(
					2.0f * (rotation.w * rotation.x - rotation.y * rotation.z), -1.0f, 1.0f);
				const float pitch = std::asin(sinPitch);
				const float yaw = std::atan2(
					2.0f * (rotation.x * rotation.z + rotation.w * rotation.y),
					1.0f - 2.0f * (rotation.x * rotation.x + rotation.y * rotation.y));
				const float roll = std::atan2(
					2.0f * (rotation.x * rotation.y + rotation.w * rotation.z),
					1.0f - 2.0f * (rotation.x * rotation.x + rotation.z * rotation.z));
				return Vector3(
					DirectX::XMConvertToDegrees(pitch),
					DirectX::XMConvertToDegrees(yaw),
					DirectX::XMConvertToDegrees(roll));
			}

			// 回転を度で編集している間の入力値。クォータニオンへ直して読み戻すと角度が飛ぶことがあるので、
			// 触っている間は入力した度をそのまま表示し続ける。
			struct RotationEdit {
				ImGuiID Id = 0;
				Vector3 EulerDegrees = Vector3::Zero;
			};
			RotationEdit s_rotationEdit;

			// Component::Reflectの値を、ImGuiの部品として描くVisitor。
			// 編集できない層の値は、灰色で表示だけする。
			class InspectorVisitor final : public PropertyVisitor {
			public:
				InspectorVisitor(bool canEditKind, bool canEditInstance, int* selectedPoint) noexcept
					: m_canEditKind(canEditKind),
					m_canEditInstance(canEditInstance),
					m_selectedPoint(selectedPoint)
				{
				}

				bool HasKindChange() const noexcept { return m_hasKindChange; }
				bool HasInstanceChange() const noexcept { return m_hasInstanceChange; }

				bool Float(const char* key, const char* label, float& value, const FloatRange& range) override
				{
					const std::string id = MakeId(label, key);
					BeginItem();
					const bool changed = range.Min != range.Max
						? ImGui::SliderFloat(id.c_str(), &value, range.Min, range.Max, range.Format)
						: ImGui::DragFloat(id.c_str(), &value, range.DragSpeed, 0.0f, 0.0f, range.Format);
					return EndItem(changed);
				}

				bool Angle(const char* key, const char* label, float& radians, float minDegrees, float maxDegrees) override
				{
					const std::string id = MakeId(label, key);
					float degrees = DirectX::XMConvertToDegrees(radians);
					BeginItem();
					const bool changed = ImGui::SliderFloat(id.c_str(), &degrees, minDegrees, maxDegrees, "%.2f°");
					if (changed) {
						radians = DirectX::XMConvertToRadians(degrees);
					}
					return EndItem(changed);
				}

				bool Int(const char* key, const char* label, int& value, int minimum, int maximum) override
				{
					const std::string id = MakeId(label, key);
					BeginItem();
					const bool changed = ImGui::SliderInt(id.c_str(), &value, minimum, maximum);
					return EndItem(changed);
				}

				bool Bool(const char* key, const char* label, bool& value) override
				{
					const std::string id = MakeId(label, key);
					BeginItem();
					const bool changed = ImGui::Checkbox(id.c_str(), &value);
					return EndItem(changed);
				}

				bool Vec3(const char* key, const char* label, Vector3& value, const FloatRange& range) override
				{
					const std::string id = MakeId(label, key);
					BeginItem();
					const bool changed = range.Min != range.Max
						? ImGui::SliderFloat3(id.c_str(), &value.x, range.Min, range.Max, range.Format)
						: ImGui::DragFloat3(id.c_str(), &value.x, range.DragSpeed, 0.0f, 0.0f, range.Format);
					return EndItem(changed);
				}

				bool Rotation(const char* key, const char* label, Quaternion& value) override
				{
					const std::string id = MakeId(label, key);
					const ImGuiID itemId = ImGui::GetID(id.c_str());
					Vector3 euler = s_rotationEdit.Id == itemId ? s_rotationEdit.EulerDegrees : ToEulerDegrees(value);
					BeginItem();
					const bool changed = ImGui::DragFloat3(id.c_str(), &euler.x, 1.0f, 0.0f, 0.0f, "%.1f°");
					const bool isActive = ImGui::IsItemActive();
					if (changed) {
						value = Quaternion::CreateFromYawPitchRoll(
							DirectX::XMConvertToRadians(euler.y),
							DirectX::XMConvertToRadians(euler.x),
							DirectX::XMConvertToRadians(euler.z));
					}
					if (isActive) {
						s_rotationEdit = { itemId, euler };
					}
					else if (s_rotationEdit.Id == itemId) {
						s_rotationEdit = {};
					}
					return EndItem(changed);
				}

				bool ColorValue(const char* key, const char* label, Color& value) override
				{
					const std::string id = MakeId(label, key);
					BeginItem();
					const bool changed = ImGui::ColorEdit3(id.c_str(), &value.x);
					return EndItem(changed);
				}

				bool WorldPoints(const char* key, const char* label, std::vector<Vector3>& value) override
				{
					bool changed = false;
					BeginItem();
					if (ImGui::TreeNodeEx(MakeId(label, key).c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
						int removeIndex = -1;
						for (int index = 0; index < static_cast<int>(value.size()); ++index) {
							ImGui::PushID(index);
							// 左の丸で、ギズモで動かす地点を選ぶ。
							if (m_selectedPoint) {
								if (ImGui::RadioButton("##pick", *m_selectedPoint == index)) {
									*m_selectedPoint = index;
								}
								ImGui::SameLine();
							}
							char pointLabel[16];
							std::snprintf(pointLabel, sizeof(pointLabel), "%d", index + 1);
							changed |= ImGui::DragFloat3(pointLabel, &value[static_cast<std::size_t>(index)].x, 1.0f, 0.0f, 0.0f, "%.1f");
							// 巡回には2地点が要るので、2地点までは消せない。
							if (value.size() > 2) {
								ImGui::SameLine();
								if (ImGui::SmallButton("消す")) {
									removeIndex = index;
								}
							}
							ImGui::PopID();
						}
						if (removeIndex >= 0) {
							value.erase(value.begin() + removeIndex);
							changed = true;
							if (m_selectedPoint) {
								*m_selectedPoint = (std::min)(*m_selectedPoint, static_cast<int>(value.size()) - 1);
							}
						}
						if (ImGui::SmallButton("地点を足す")) {
							// 最後の地点の少し横へ足す。足した地点を選んで、すぐギズモで動かせるようにする。
							value.push_back(value.empty() ? Vector3::Zero : value.back() + Vector3(50.0f, 0.0f, 0.0f));
							changed = true;
							if (m_selectedPoint) {
								*m_selectedPoint = static_cast<int>(value.size()) - 1;
							}
						}
						ImGui::TreePop();
					}
					return EndItem(changed);
				}

				bool IsDisplay() const noexcept override { return true; }

				void Text(const char* label, const std::string& value) override
				{
					// 長い値（モデルのパスなど）が切れないよう、「表示名: 値」を折り返して出す。
					ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
					ImGui::TextWrapped("%s: %s", label, value.c_str());
					ImGui::PopStyleColor();
				}

				bool BeginGroup(const char* label) override
				{
					return ImGui::TreeNode(label);
				}

				void EndGroup() override
				{
					ImGui::TreePop();
				}

			private:
				// 表示名とキーから、同じ表示名の部品があっても混ざらないIDを作る。
				static std::string MakeId(const char* label, const char* key)
				{
					return std::string(label) + "##" + key;
				}

				void BeginItem()
				{
					const bool canEdit = GetScope() == PropertyScope::Kind ? m_canEditKind : m_canEditInstance;
					m_isItemDisabled = !canEdit;
					if (m_isItemDisabled) {
						ImGui::BeginDisabled();
					}
				}

				bool EndItem(bool changed)
				{
					if (m_isItemDisabled) {
						ImGui::EndDisabled();
						return false;
					}
					if (changed) {
						(GetScope() == PropertyScope::Kind ? m_hasKindChange : m_hasInstanceChange) = true;
					}
					return changed;
				}

				bool m_canEditKind = false;
				bool m_canEditInstance = false;
				int* m_selectedPoint = nullptr;
				bool m_isItemDisabled = false;
				bool m_hasKindChange = false;
				bool m_hasInstanceChange = false;
			};

			// Componentが持つ地点の並び（WorldPoints）だけを、読む・差し替えるVisitor。最初に出てきた1つを扱う。
			class WorldPointsVisitor final : public PropertyVisitor {
			public:
				// 読むだけ。
				WorldPointsVisitor() noexcept = default;
				// replacementへ差し替える。
				explicit WorldPointsVisitor(std::vector<Vector3> replacement) noexcept
					: m_points(std::move(replacement)),
					m_isReplacing(true)
				{
				}

				bool HasPoints() const noexcept { return m_hasPoints; }
				const std::vector<Vector3>& GetPoints() const noexcept { return m_points; }

				bool Float(const char*, const char*, float&, const FloatRange&) override { return false; }
				bool Angle(const char*, const char*, float&, float, float) override { return false; }
				bool Int(const char*, const char*, int&, int, int) override { return false; }
				bool Bool(const char*, const char*, bool&) override { return false; }
				bool Vec3(const char*, const char*, Vector3&, const FloatRange&) override { return false; }
				bool Rotation(const char*, const char*, Quaternion&) override { return false; }
				bool ColorValue(const char*, const char*, Color&) override { return false; }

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
				std::vector<Vector3> m_points;
				bool m_isReplacing = false;
				bool m_hasPoints = false;
			};

			// エディタに出すComponentのうち、地点の並びを持つ最初の1つを探す。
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

			bool IsNamed(const GameObject* object) noexcept
			{
				return object && !object->GetName().empty();
			}
		}

		void SceneEditor::SetHost(ISceneEditorHost* host) noexcept
		{
			m_host = host;
		}

		void SceneEditor::ApplyCamera()
		{
			if (m_isEditMode && m_host) {
				Renderer::SetCameraOverride(m_view, m_projection);
			}
			else {
				Renderer::ClearCameraOverride();
			}
		}

		void SceneEditor::Draw()
		{
			if (!ImGui::GetCurrentContext()) {
				return;
			}
			// ギズモは毎フレーム、ImGuiのフレームを始めた後に準備する。
			ImGuizmo::BeginFrame();
			if (!m_host) {
				return;
			}

			HandleShortcuts();
			if (m_statusSeconds > 0.0f) {
				m_statusSeconds -= ImGui::GetIO().DeltaTime;
			}
			if (m_isEditMode) {
				UpdateCamera();
			}
			if (!m_isEditMode && !m_isPanelVisible) {
				return;
			}

			DrawToolbar();
			DrawHierarchy(FindSelected());
			// ヒエラルキーで選び直した結果を、同じフレームのインスペクターへ反映する。
			GameObject* selected = FindSelected();
			DrawInspector(selected);

			if (m_isEditMode) {
				DrawGizmos();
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
		}

		void SceneEditor::HandleShortcuts()
		{
			const ImGuiIO& io = ImGui::GetIO();
			if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) {
				ToggleEditMode();
			}

			// プレイ中にカーソルを捕まえている間は、CtrlやSがゲームの操作なので、エディタのキーは読まない。
			const bool isMouseLocked = Manager::InputManager::Instance().IsMouseLocked();
			if (isMouseLocked || io.WantTextInput || (!m_isEditMode && !m_isPanelVisible)) {
				return;
			}
			if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false)) {
				Save();
			}
			// 右ドラッグ中のW・Eはカメラの移動なので、ギズモの切り替えには使わない。
			if (m_isEditMode && !io.KeyCtrl && !ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
				if (ImGui::IsKeyPressed(ImGuiKey_W, false)) { m_gizmoOperation = 0; }
				if (ImGui::IsKeyPressed(ImGuiKey_E, false)) { m_gizmoOperation = 1; }
				if (ImGui::IsKeyPressed(ImGuiKey_R, false)) { m_gizmoOperation = 2; }
				if (ImGui::IsKeyPressed(ImGuiKey_F, false)) {
					if (GameObject* selected = FindSelected()) {
						if (const auto* transform = selected->GetComponent<Component::Transform>()) {
							FocusOn(transform->GetPosition());
						}
					}
				}
			}
		}

		void SceneEditor::ToggleEditMode()
		{
			if (!m_host->CanEdit()) {
				SetStatus("このシーンは編集できません");
				m_isPanelVisible = true;
				return;
			}
			if (!m_isEditMode) {
				// プレイ中に変えた調整値を保存データへ写してから、置いた時の状態へ作り直して止める。
				m_host->CaptureScene(false);
				m_isEditMode = true;
				m_isPanelVisible = true;
				Manager::InputManager::Instance().SetMouseLocked(false);
				InitializeCameraFromCurrentView();
				m_host->RequestRebuild();
			}
			else {
				// 編集した置き方と調整値を保存データへ写し、その内容で最初から遊ぶ。
				m_host->CaptureScene(true);
				m_isEditMode = false;
				m_isLooking = false;
				m_isPanning = false;
				m_host->RequestRebuild();
			}
		}

		void SceneEditor::Save()
		{
			// 置き方を写すのは編集モードの時だけ。プレイ中の位置は実行中の状態なので保存しない。
			m_host->CaptureScene(m_isEditMode);
			SetStatus(m_host->SaveScene() ? "保存しました" : "保存に失敗しました");
		}

		void SceneEditor::InitializeCameraFromCurrentView()
		{
			// 直前まで描いていたカメラ（主人公を追うカメラ）の位置と向きから始める。
			const Matrix4x4 inverse = Renderer::GetCurrentViewMatrix().Invert();
			Vector3 forward(inverse._31, inverse._32, inverse._33);
			if (std::isfinite(forward.x) && std::isfinite(forward.y) && std::isfinite(forward.z) &&
				forward.LengthSquared() > 1.0e-6f) {
				forward.Normalize();
				m_cameraPosition = inverse.Translation();
				m_cameraYaw = std::atan2(forward.x, forward.z);
				m_cameraPitch = std::clamp(std::asin(std::clamp(forward.y, -1.0f, 1.0f)), -CameraPitchLimit, CameraPitchLimit);
			}
			RebuildCameraMatrices();
		}

		void SceneEditor::UpdateCamera()
		{
			const ImGuiIO& io = ImGui::GetIO();
			// ドラッグは窓の外で始めた時だけ受け付け、始めた後は窓の上へ出ても続ける。
			if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && !io.WantCaptureMouse) {
				m_isLooking = true;
			}
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
				m_isLooking = false;
			}
			if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) && !io.WantCaptureMouse) {
				m_isPanning = true;
			}
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
				m_isPanning = false;
			}

			if (m_isLooking) {
				m_cameraYaw += DirectX::XMConvertToRadians(io.MouseDelta.x * CameraLookDegreesPerPixel);
				m_cameraPitch = std::clamp(
					m_cameraPitch - DirectX::XMConvertToRadians(io.MouseDelta.y * CameraLookDegreesPerPixel),
					-CameraPitchLimit, CameraPitchLimit);
			}

			const float cosPitch = std::cos(m_cameraPitch);
			const Vector3 forward(cosPitch * std::sin(m_cameraYaw), std::sin(m_cameraPitch), cosPitch * std::cos(m_cameraYaw));
			const Vector3 right(std::cos(m_cameraYaw), 0.0f, -std::sin(m_cameraYaw));
			const Vector3 up = forward.Cross(right);

			// Unityのシーンビューと同じく、右ドラッグ中だけWASDとQ・Eで飛ぶ。
			if (m_isLooking && !io.WantTextInput) {
				Vector3 move = Vector3::Zero;
				if (ImGui::IsKeyDown(ImGuiKey_W)) { move += forward; }
				if (ImGui::IsKeyDown(ImGuiKey_S)) { move -= forward; }
				if (ImGui::IsKeyDown(ImGuiKey_D)) { move += right; }
				if (ImGui::IsKeyDown(ImGuiKey_A)) { move -= right; }
				if (ImGui::IsKeyDown(ImGuiKey_E)) { move += Vector3::UnitY; }
				if (ImGui::IsKeyDown(ImGuiKey_Q)) { move -= Vector3::UnitY; }
				if (move.LengthSquared() > 0.0f) {
					move.Normalize();
					const float speed = CameraMoveSpeed * (io.KeyShift ? CameraFastMultiplier : 1.0f);
					m_cameraPosition += move * speed * io.DeltaTime;
				}
			}
			if (m_isPanning) {
				m_cameraPosition += (-right * io.MouseDelta.x + up * io.MouseDelta.y) * CameraPanPerPixel;
			}
			if (io.MouseWheel != 0.0f && !io.WantCaptureMouse) {
				m_cameraPosition += forward * io.MouseWheel * CameraWheelStep;
			}
			RebuildCameraMatrices();
		}

		void SceneEditor::RebuildCameraMatrices()
		{
			const float cosPitch = std::cos(m_cameraPitch);
			const Vector3 forward(cosPitch * std::sin(m_cameraYaw), std::sin(m_cameraPitch), cosPitch * std::cos(m_cameraYaw));
			m_view = DirectX::XMMatrixLookToLH(m_cameraPosition, forward, Vector3::UnitY);
			const float width = static_cast<float>(Application::GetScreenWidth());
			const float height = static_cast<float>(Application::GetScreenHeight());
			const float aspect = height > 0.0f ? width / height : 1.0f;
			m_projection = DirectX::XMMatrixPerspectiveFovLH(
				DirectX::XMConvertToRadians(CameraFieldOfViewDegrees), aspect, CameraNearPlane, CameraFarPlane);
		}

		void SceneEditor::FocusOn(const Vector3& target)
		{
			const float cosPitch = std::cos(m_cameraPitch);
			const Vector3 forward(cosPitch * std::sin(m_cameraYaw), std::sin(m_cameraPitch), cosPitch * std::cos(m_cameraYaw));
			m_cameraPosition = target - forward * CameraFocusDistance;
			RebuildCameraMatrices();
		}

		GameObject* SceneEditor::FindSelected() const
		{
			if (m_selectedName.empty()) {
				return nullptr;
			}
			for (GameObject* object : Manager::GameObjectManager::Instance().GetGameObjects()) {
				if (object && object->GetName() == m_selectedName) {
					return object;
				}
			}
			return nullptr;
		}

		void SceneEditor::Select(const std::string& name, bool revealInHierarchy)
		{
			if (m_selectedName == name) {
				return;
			}
			m_selectedName = name;
			m_selectedPoint = -1;
			m_shouldRevealSelection = revealInHierarchy;
			// 地点の並びを持つ物（鬼）は、最初の地点をギズモの対象にする。
			if (GameObject* selected = FindSelected()) {
				std::vector<Vector3> points;
				if (FindWorldPoints(*selected, points) && !points.empty()) {
					m_selectedPoint = 0;
				}
			}
		}

		void SceneEditor::DrawToolbar()
		{
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			ImGui::SetNextWindowPos(
				ImVec2(viewport->Pos.x + viewport->Size.x * 0.5f, viewport->Pos.y + PanelMargin),
				ImGuiCond_Always, ImVec2(0.5f, 0.0f));
			ImGui::SetNextWindowBgAlpha(0.85f);
			const ImGuiWindowFlags flags =
				ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
				ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
			if (ImGui::Begin("##SceneEditorToolbar", nullptr, flags)) {
				if (m_isEditMode) {
					ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "編集中");
				}
				else {
					ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.5f, 1.0f), "プレイ中");
				}
				ImGui::SameLine();
				if (ImGui::Button(m_isEditMode ? "プレイする (F1)" : "編集する (F1)")) {
					ToggleEditMode();
				}
				ImGui::SameLine();
				if (ImGui::Button("保存 (Ctrl+S)")) {
					Save();
				}
				ImGui::SameLine();
				if (ImGui::Button("保存した状態へ戻す")) {
					ImGui::OpenPopup("##RevertScene");
				}
				if (ImGui::BeginPopup("##RevertScene")) {
					ImGui::TextUnformatted("保存していない変更を捨てて、ファイルから読み直します。");
					if (ImGui::Button("戻す")) {
						if (m_host->RevertScene()) {
							m_host->RequestRebuild();
							SetStatus("保存した状態へ戻しました");
						}
						else {
							SetStatus("読み直せませんでした");
						}
						ImGui::CloseCurrentPopup();
					}
					ImGui::SameLine();
					if (ImGui::Button("やめる")) {
						ImGui::CloseCurrentPopup();
					}
					ImGui::EndPopup();
				}
				if (m_host->HasUnsavedChanges()) {
					ImGui::SameLine();
					ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.2f, 1.0f), "● 未保存");
				}
				if (m_statusSeconds > 0.0f) {
					ImGui::SameLine();
					ImGui::TextUnformatted(m_status.c_str());
				}

				if (m_isEditMode) {
					ImGui::RadioButton("移動 (W)", &m_gizmoOperation, 0);
					ImGui::SameLine();
					ImGui::RadioButton("回転 (E)", &m_gizmoOperation, 1);
					ImGui::SameLine();
					ImGui::RadioButton("拡縮 (R)", &m_gizmoOperation, 2);
					ImGui::SameLine();
					ImGui::Checkbox("物の向きに合わせる", &m_isGizmoLocal);
					ImGui::TextDisabled("右ドラッグ＋WASD・Q・E: 飛ぶ ／ 中ドラッグ: 平行移動 ／ ホイール: 前後 ／ F: 選んだ物へ寄る ／ Ctrl: スナップ");
				}
				else {
					ImGui::TextDisabled("F1で編集モードに入ります。");
				}
				if (!m_host->CanEdit()) {
					ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.2f, 1.0f), "このシーンは保存データから作っていないので、変えても保存されません。");
				}
			}
			ImGui::End();
		}

		void SceneEditor::DrawHierarchy(GameObject* selected)
		{
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			ImGui::SetNextWindowPos(
				ImVec2(viewport->Pos.x + PanelMargin, viewport->Pos.y + PanelTop), ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowSize(
				ImVec2(HierarchyWidth, viewport->Size.y - PanelTop - PanelMargin), ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowBgAlpha(0.85f);
			if (!ImGui::Begin("ヒエラルキー###SceneHierarchy")) {
				ImGui::End();
				return;
			}

			ImGui::SetNextItemWidth(-1.0f);
			ImGui::InputTextWithHint("##filter", "名前で絞り込む", m_filter, sizeof(m_filter));
			const std::string filter = m_filter;

			// 種類ごとにまとめる。見出しの順は、その種類が最初に作られた順。
			std::vector<std::string> kinds;
			std::map<std::string, std::vector<GameObject*>> objectsByKind;
			for (GameObject* object : Manager::GameObjectManager::Instance().GetGameObjects()) {
				if (!IsNamed(object)) {
					continue;
				}
				if (!filter.empty() && object->GetName().find(filter) == std::string::npos) {
					continue;
				}
				std::vector<GameObject*>& list = objectsByKind[object->GetKind()];
				if (list.empty()) {
					kinds.push_back(object->GetKind());
				}
				list.push_back(object);
			}

			std::string nextSelection;
			for (const std::string& kind : kinds) {
				const std::vector<GameObject*>& objects = objectsByKind[kind];
				const bool containsSelection = selected && selected->GetKind() == kind;
				// 画面上で選んだ時と絞り込み中は、その種類の見出しを開く。
				if ((m_shouldRevealSelection && containsSelection) || !filter.empty()) {
					ImGui::SetNextItemOpen(true);
				}
				// 1つしか無い種類（主人公・カメラなど）は、最初から開いておく。
				const ImGuiTreeNodeFlags flags = objects.size() == 1 ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None;
				char header[128];
				std::snprintf(header, sizeof(header), "%s（%d）###kind_%s",
					m_host->GetKindLabel(kind), static_cast<int>(objects.size()), kind.c_str());
				if (!ImGui::TreeNodeEx(header, flags)) {
					continue;
				}
				for (GameObject* object : objects) {
					const bool isSelected = object == selected;
					if (ImGui::Selectable(object->GetName().c_str(), isSelected)) {
						nextSelection = object->GetName();
					}
					if (isSelected && m_shouldRevealSelection) {
						ImGui::SetScrollHereY();
					}
				}
				ImGui::TreePop();
			}
			m_shouldRevealSelection = false;
			ImGui::End();

			if (!nextSelection.empty()) {
				Select(nextSelection, false);
			}
		}

		void SceneEditor::DrawInspector(GameObject* selected)
		{
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			ImGui::SetNextWindowPos(
				ImVec2(viewport->Pos.x + viewport->Size.x - InspectorWidth - PanelMargin, viewport->Pos.y + PanelTop),
				ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowSize(
				ImVec2(InspectorWidth, viewport->Size.y - PanelTop - PanelMargin), ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowBgAlpha(0.85f);
			if (!ImGui::Begin("インスペクター###SceneInspector")) {
				ImGui::End();
				return;
			}
			if (!selected) {
				ImGui::TextDisabled("ヒエラルキーか、編集モードの画面上で物を選んでください。");
				ImGui::End();
				return;
			}

			ImGui::Text("%s", selected->GetName().c_str());
			ImGui::SameLine();
			ImGui::TextDisabled("（%s）", m_host->GetKindLabel(selected->GetKind()));
			ImGui::Separator();

			// 種類ごとの調整値はいつでも、1体ごとの置き方は編集モードの時だけ変えられる。
			const bool canEdit = m_host->CanEdit();
			bool hasKindChange = false;
			bool hasInstanceChange = false;
			std::map<std::string, int> counts;
			// 表示名が長いので、値の欄を窓の半分より少し狭くして表示名の幅を確保する。
			ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.45f);
			for (const auto& component : selected->GetComponents()) {
				const char* typeName = component->GetTypeName();
				if (!typeName || component->IsEditorHidden()) {
					continue;
				}
				const int index = counts[typeName]++;
				char header[96];
				std::snprintf(header, sizeof(header), "%s###%s_%d", typeName, typeName, index);
				if (!ImGui::CollapsingHeader(header, ImGuiTreeNodeFlags_DefaultOpen)) {
					continue;
				}
				ImGui::PushID(header);
				// 他の値から決まるTransform（鬼・カメラ）は、表示だけにする。
				const bool isDerivedTransform =
					selected->IsTransformDerived() && std::string_view(typeName) == "Transform";
				if (isDerivedTransform) {
					ImGui::TextDisabled("他の値（巡回路の最初の地点・主人公への追従）から決まります。");
				}
				InspectorVisitor visitor(canEdit, canEdit && m_isEditMode && !isDerivedTransform, &m_selectedPoint);
				component->Reflect(visitor);
				hasKindChange |= visitor.HasKindChange();
				hasInstanceChange |= visitor.HasInstanceChange();
				ImGui::PopID();
			}
			ImGui::PopItemWidth();
			ImGui::End();

			if (hasKindChange) {
				PropagateKindValues(*selected);
				// プレイ中に変えた調整値は、リトライの作り直しで消えないよう、すぐ保存データへ写す。
				if (!m_isEditMode) {
					m_host->CaptureScene(false);
				}
			}
			if (hasKindChange || hasInstanceChange) {
				m_host->MarkChanged();
			}
		}

		void SceneEditor::PropagateKindValues(GameObject& source)
		{
			const Json values = WriteObjectValues(source, PropertyScopeFilter::KindOnly);
			for (GameObject* object : Manager::GameObjectManager::Instance().GetGameObjects()) {
				if (IsNamed(object) && object->GetKind() == source.GetKind()) {
					ReadObjectValues(*object, values, PropertyScopeFilter::KindOnly);
				}
			}
		}

		bool SceneEditor::ProjectToScreen(const Vector3& world, float& outX, float& outY) const
		{
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			const DirectX::SimpleMath::Viewport projectionViewport(
				viewport->Pos.x, viewport->Pos.y, viewport->Size.x, viewport->Size.y);
			const Vector3 projected = projectionViewport.Project(world, m_projection, m_view, Matrix4x4::Identity);
			if (!std::isfinite(projected.x) || !std::isfinite(projected.y) || !std::isfinite(projected.z) ||
				projected.z < 0.0f || projected.z > 1.0f) {
				return false;
			}
			outX = projected.x;
			outY = projected.y;
			return true;
		}

		void SceneEditor::DrawGizmos()
		{
			// 全GameObjectの全Componentに、床の上のデバッグ描画（OnDrawGizmos）を描かせる。
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			Gizmos::Target target;
			target.DrawList = ImGui::GetBackgroundDrawList();
			target.View = m_view;
			target.Projection = m_projection;
			target.Position = viewport->Pos;
			target.Size = viewport->Size;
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

		void SceneEditor::DrawSelectionOutline(GameObject& selected)
		{
			ImDrawList* drawList = ImGui::GetBackgroundDrawList();
			const auto drawLine = [&](const Vector3& from, const Vector3& to) {
				float fromX = 0.0f, fromY = 0.0f, toX = 0.0f, toY = 0.0f;
				// 片方でもカメラの後ろなら描かない（裏返った線を出さない）。
				if (ProjectToScreen(from, fromX, fromY) && ProjectToScreen(to, toX, toY)) {
					drawList->AddLine(ImVec2(fromX, fromY), ImVec2(toX, toY), OutlineColor, 2.0f);
				}
			};
			// 箱の8つの角を、辺でつなぐ。cornersは「X・Y・Zそれぞれの−側か＋側か」を下位3ビットに持つ番号で並べる。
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

		bool SceneEditor::DrawWorldPoints(GameObject& selected)
		{
			std::vector<Vector3> points;
			if (!FindWorldPoints(selected, points) || points.empty()) {
				return false;
			}
			ImDrawList* drawList = ImGui::GetBackgroundDrawList();
			const ImGuiIO& io = ImGui::GetIO();
			// 地点を順につなぐ（最後の地点からは最初の地点へ戻る）。
			for (std::size_t index = 0; index < points.size() && points.size() >= 2; ++index) {
				float fromX = 0.0f, fromY = 0.0f, toX = 0.0f, toY = 0.0f;
				if (ProjectToScreen(points[index], fromX, fromY) &&
					ProjectToScreen(points[(index + 1) % points.size()], toX, toY)) {
					drawList->AddLine(ImVec2(fromX, fromY), ImVec2(toX, toY), PointPathColor, 2.0f);
				}
			}
			// 地点の印と番号。印をクリックすると、その地点がギズモの対象になる。
			bool isClicked = false;
			const bool canClick = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.WantCaptureMouse &&
				!ImGuizmo::IsOver();
			for (std::size_t index = 0; index < points.size(); ++index) {
				float x = 0.0f, y = 0.0f;
				if (!ProjectToScreen(points[index], x, y)) {
					continue;
				}
				const bool isSelected = static_cast<int>(index) == m_selectedPoint;
				drawList->AddCircleFilled(ImVec2(x, y), PointRadius, isSelected ? PointSelectedColor : PointColor);
				char label[16];
				std::snprintf(label, sizeof(label), "%d", static_cast<int>(index) + 1);
				drawList->AddText(ImVec2(x + PointRadius + 2.0f, y - PointRadius), IM_COL32_WHITE, label);
				const float dx = io.MousePos.x - x;
				const float dy = io.MousePos.y - y;
				if (canClick && !isClicked && dx * dx + dy * dy <= PointClickRadius * PointClickRadius) {
					m_selectedPoint = static_cast<int>(index);
					isClicked = true;
				}
			}
			return isClicked;
		}

		void SceneEditor::HandleGizmo(GameObject* selected)
		{
			if (!selected || !m_host->CanEdit()) {
				return;
			}
			const ImGuiIO& io = ImGui::GetIO();
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			ImGuizmo::SetOrthographic(false);
			ImGuizmo::SetRect(viewport->Pos.x, viewport->Pos.y, viewport->Size.x, viewport->Size.y);

			// 地点を選んでいる時は、その地点だけを移動のギズモで動かす。
			std::vector<Vector3> points;
			Component::Component* pointsOwner = FindWorldPoints(*selected, points);
			if (pointsOwner && m_selectedPoint >= 0 && m_selectedPoint < static_cast<int>(points.size())) {
				Vector3& point = points[static_cast<std::size_t>(m_selectedPoint)];
				Matrix4x4 matrix = Matrix4x4::CreateTranslation(point);
				const float snap[3] = { SnapTranslation, SnapTranslation, SnapTranslation };
				if (ImGuizmo::Manipulate(
					&m_view.m[0][0], &m_projection.m[0][0], ImGuizmo::TRANSLATE, ImGuizmo::WORLD,
					&matrix.m[0][0], nullptr, io.KeyCtrl ? snap : nullptr)) {
					point = matrix.Translation();
					WorldPointsVisitor replace(points);
					pointsOwner->Reflect(replace);
					m_host->MarkChanged();
				}
				return;
			}

			auto* transform = selected->GetComponent<Component::Transform>();
			if (!transform || selected->IsTransformDerived()) {
				return;
			}
			ImGuizmo::OPERATION operation = ImGuizmo::TRANSLATE;
			float snapValue = SnapTranslation;
			if (m_gizmoOperation == 1) {
				operation = ImGuizmo::ROTATE;
				snapValue = SnapRotationDegrees;
			}
			else if (m_gizmoOperation == 2) {
				operation = ImGuizmo::SCALE;
				snapValue = SnapScale;
			}
			// 拡縮は物の軸に沿ってしか掛けられないので、いつも物の向きに合わせる。
			const ImGuizmo::MODE mode =
				(m_isGizmoLocal || operation == ImGuizmo::SCALE) ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
			const float snap[3] = { snapValue, snapValue, snapValue };
			Matrix4x4 matrix = transform->GetMatrix();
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
					m_host->MarkChanged();
				}
			}
		}

		void SceneEditor::HandlePicking()
		{
			const ImGuiIO& io = ImGui::GetIO();
			// 窓の上のクリックと、ギズモをつかむクリックでは選び直さない。
			if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left) || io.WantCaptureMouse ||
				ImGuizmo::IsOver() || ImGuizmo::IsUsing()) {
				return;
			}
			// カーソルの位置を通る、手前の面から奥の面までの直線を作る。
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			const DirectX::SimpleMath::Viewport projectionViewport(
				viewport->Pos.x, viewport->Pos.y, viewport->Size.x, viewport->Size.y);
			const Vector3 nearPoint = projectionViewport.Unproject(
				Vector3(io.MousePos.x, io.MousePos.y, 0.0f), m_projection, m_view, Matrix4x4::Identity);
			const Vector3 farPoint = projectionViewport.Unproject(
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
				nearPoint, direction, length, LayerMask::Everything(), hit, nullptr, isSelectable) &&
				hit.HitCollider && hit.HitCollider->GetOwner()) {
				Select(hit.HitCollider->GetOwner()->GetName(), true);
			}
			else {
				m_selectedName.clear();
				m_selectedPoint = -1;
			}
		}

		void SceneEditor::SetStatus(std::string message)
		{
			m_status = std::move(message);
			m_statusSeconds = StatusSeconds;
		}
	} // namespace Editor
} // namespace Engine
