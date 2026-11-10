// シーンエディタの窓（メインメニュー・ツールバー・ステータスバー・ドッキング・ヒエラルキー・シーン・ゲーム・コンソール）。
#include "SceneEditor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "EditorStyle.h"
#include "../Component/CameraController/CameraController.h"
#include "../Component/DirectionalLight/DirectionalLight.h"
#include "../Component/Transform/Transform.h"
#include "../GameObject/GameObject.h"
#include "../Manager/GameObjectManager/GameObjectManager.h"
#include "../Utility/Debug.h"
#include "../../Library/Imgui/imgui_internal.h"

namespace Engine {
	namespace Editor {
		namespace {
			// 窓の名前。「###」から後ろがImGuiの内部の名前で、imgui.iniにドッキングの配置として残る。
			constexpr const char* HierarchyWindow = "ヒエラルキー###Hierarchy";
			constexpr const char* InspectorWindow = "インスペクター###Inspector";
			constexpr const char* SceneWindow = "シーン###Scene";
			constexpr const char* GameWindow = "ゲーム###Game";
			constexpr const char* ConsoleWindow = "コンソール###Console";
			constexpr const char* RevertPopup = "保存した状態へ戻す###RevertScene";

			constexpr float ToolbarHeight = 36.0f;
			constexpr float ToolButtonSize = 28.0f;

			// ヒエラルキーの行の先頭に置く、アイコンのための空き（全角の空白1つと半角の空白2つ）。
			constexpr const char* IconSpace = "\xE3\x80\x80  ";

			EditorStyle::Icon GetObjectIcon(const GameObject& object)
			{
				if (object.GetComponent<Component::CameraController>()) {
					return EditorStyle::Icon::Camera;
				}
				if (object.GetComponent<Component::DirectionalLight>()) {
					return EditorStyle::Icon::Light;
				}
				return EditorStyle::Icon::Cube;
			}

			// 直前に描いた木の行の、文字の位置へアイコンを描く。
			void DrawRowIcon(EditorStyle::Icon icon, ImU32 color)
			{
				const ImVec2 rectMin = ImGui::GetItemRectMin();
				const ImVec2 rectMax = ImGui::GetItemRectMax();
				const float size = ImGui::GetFontSize() - 2.0f;
				const float x = rectMin.x + ImGui::GetTreeNodeToLabelSpacing() + 1.0f;
				const float y = (rectMin.y + rectMax.y - size) * 0.5f;
				EditorStyle::DrawIcon(ImGui::GetWindowDrawList(), icon, ImVec2(x, y), ImVec2(x + size, y + size), color);
			}

			EditorStyle::Icon GetLogIcon(Debug::LogLevel level)
			{
				switch (level) {
				case Debug::LogLevel::Warning: return EditorStyle::Icon::Warning;
				case Debug::LogLevel::Error: return EditorStyle::Icon::Error;
				default: return EditorStyle::Icon::Info;
				}
			}

			ImU32 GetLogColor(Debug::LogLevel level)
			{
				switch (level) {
				case Debug::LogLevel::Warning: return EditorStyle::Warning;
				case Debug::LogLevel::Error: return EditorStyle::Error;
				default: return EditorStyle::Text;
				}
			}

			// 改行の前までの1行目。
			std::string FirstLine(const std::string& text)
			{
				const std::size_t end = text.find('\n');
				return end == std::string::npos ? text : text.substr(0, end);
			}

			// コンソールの、アイコンと件数の付いた切り替えボタン。
			void LogToggle(const char* id, EditorStyle::Icon icon, ImU32 color, int count, bool& enabled, const char* tooltip)
			{
				char countText[16];
				std::snprintf(countText, sizeof(countText), "%d", count);
				const float iconSize = ImGui::GetFontSize() - 2.0f;
				const ImVec2 textSize = ImGui::CalcTextSize(countText);
				const ImVec2 size(iconSize + textSize.x + 14.0f, ImGui::GetFrameHeight());
				const ImVec2 position = ImGui::GetCursorScreenPos();
				if (ImGui::InvisibleButton(id, size)) {
					enabled = !enabled;
				}
				ImDrawList* drawList = ImGui::GetWindowDrawList();
				const ImVec2 rectMax(position.x + size.x, position.y + size.y);
				const ImU32 background = enabled ? IM_COL32(70, 70, 70, 255) : IM_COL32(48, 48, 48, 255);
				drawList->AddRectFilled(position, rectMax, ImGui::IsItemHovered() ? IM_COL32(85, 85, 85, 255) : background, 2.0f);
				const float iconY = position.y + (size.y - iconSize) * 0.5f;
				EditorStyle::DrawIcon(drawList, icon, ImVec2(position.x + 4.0f, iconY),
					ImVec2(position.x + 4.0f + iconSize, iconY + iconSize), enabled ? color : EditorStyle::TextDisabled);
				drawList->AddText(ImVec2(position.x + iconSize + 9.0f, position.y + (size.y - textSize.y) * 0.5f),
					enabled ? EditorStyle::Text : EditorStyle::TextDisabled, countText);
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("%s", tooltip);
				}
			}
		}

		// =====================================================================================
		// メインメニュー・ツールバー・ステータスバー
		// =====================================================================================
		void SceneEditor::DrawMainMenu()
		{
			if (ImGui::BeginMainMenuBar()) {
				if (ImGui::BeginMenu("ファイル")) {
					if (ImGui::MenuItem("保存", "Ctrl+S", false, m_host->CanEdit())) {
						Save();
					}
					if (ImGui::MenuItem("保存した状態へ戻す...", nullptr, false, m_host->CanEdit())) {
						m_shouldOpenRevert = true;
					}
					ImGui::Separator();
					if (ImGui::MenuItem("プレイ", "F1")) {
						ToggleEditMode();
					}
					ImGui::EndMenu();
				}
				if (ImGui::BeginMenu("編集")) {
					std::string undoLabel = "元に戻す";
					if (const EditRecord* record = m_history.PeekUndo()) {
						undoLabel += "：" + record->Label + "（" + record->ObjectName + "）";
					}
					if (ImGui::MenuItem(undoLabel.c_str(), "Ctrl+Z", false, m_history.CanUndo() || m_hasPendingEdit)) {
						Undo();
					}
					std::string redoLabel = "やり直す";
					if (const EditRecord* record = m_history.PeekRedo()) {
						redoLabel += "：" + record->Label + "（" + record->ObjectName + "）";
					}
					if (ImGui::MenuItem(redoLabel.c_str(), "Ctrl+Y", false, m_history.CanRedo())) {
						Redo();
					}
					ImGui::Separator();
					if (ImGui::MenuItem("選んだ物へ寄る", "F", false, !m_selectedName.empty())) {
						if (GameObject* selected = FindSelected()) {
							if (const auto* transform = selected->GetComponent<Component::Transform>()) {
								FocusOn(transform->GetPosition());
							}
						}
					}
					if (ImGui::MenuItem("選択を外す", nullptr, false, !m_selectedName.empty())) {
						ClearSelection();
					}
					ImGui::EndMenu();
				}
				if (ImGui::BeginMenu("ウィンドウ")) {
					ImGui::MenuItem("ヒエラルキー", nullptr, &m_showHierarchy);
					ImGui::MenuItem("インスペクター", nullptr, &m_showInspector);
					ImGui::MenuItem("シーン", nullptr, &m_showScene);
					ImGui::MenuItem("ゲーム", nullptr, &m_showGame);
					ImGui::MenuItem("コンソール", nullptr, &m_showConsole);
					ImGui::Separator();
					if (ImGui::MenuItem("レイアウトを初期化")) {
						m_shouldResetLayout = true;
					}
					ImGui::EndMenu();
				}
				ImGui::EndMainMenuBar();
			}

			// 「保存した状態へ戻す」の確認。
			if (m_shouldOpenRevert) {
				ImGui::OpenPopup(RevertPopup);
				m_shouldOpenRevert = false;
			}
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
			if (ImGui::BeginPopupModal(RevertPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
				ImGui::TextUnformatted("保存していない変更を捨てて、ファイルから読み直します。");
				ImGui::TextUnformatted("元に戻す履歴も消えます。");
				ImGui::Spacing();
				if (ImGui::Button("戻す", ImVec2(110.0f, 0.0f))) {
					Revert();
					ImGui::CloseCurrentPopup();
				}
				ImGui::SameLine();
				if (ImGui::Button("やめる", ImVec2(110.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
					ImGui::CloseCurrentPopup();
				}
				ImGui::EndPopup();
			}
		}

		void SceneEditor::DrawToolbar()
		{
			ImGuiViewport* viewport = ImGui::GetMainViewport();
			ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::ColorConvertU32ToFloat4(EditorStyle::Dark));
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, (ToolbarHeight - (ToolButtonSize - 4.0f)) * 0.5f));
			ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, 0.0f));
			const ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings |
				ImGuiWindowFlags_NoScrollWithMouse;
			if (ImGui::BeginViewportSideBar("##EditorToolbar", viewport, ImGuiDir_Up, ToolbarHeight, flags)) {
				// 左：ツール（Unityと同じQ・W・E・R）と、ギズモの向き。
				struct ToolButton {
					Tool Value;
					EditorStyle::Icon Icon;
					const char* Tooltip;
				};
				static constexpr ToolButton Tools[] = {
					{ Tool::View, EditorStyle::Icon::Hand, "手のツール (Q)：左ドラッグで視点を動かす" },
					{ Tool::Move, EditorStyle::Icon::Move, "移動 (W)" },
					{ Tool::Rotate, EditorStyle::Icon::Rotate, "回転 (E)" },
					{ Tool::Scale, EditorStyle::Icon::Scale, "拡縮 (R)" },
				};
				for (const ToolButton& button : Tools) {
					ImGui::PushID(static_cast<int>(button.Value));
					if (EditorStyle::IconButton("##tool", button.Icon, m_tool == button.Value, button.Tooltip, ToolButtonSize)) {
						m_tool = button.Value;
					}
					ImGui::PopID();
					ImGui::SameLine();
				}
				ImGui::SameLine(0.0f, 10.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));
				if (ImGui::Button(m_isGizmoLocal ? "ローカル" : "グローバル")) {
					m_isGizmoLocal = !m_isGizmoLocal;
				}
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("ギズモの向き：%s", m_isGizmoLocal ? "物の向きに合わせる" : "世界の軸に合わせる");
				}
				ImGui::PopStyleVar();

				// 中央：プレイ（F1）。
				const float windowWidth = ImGui::GetWindowWidth();
				ImGui::SameLine((windowWidth - ToolButtonSize) * 0.5f);
				if (EditorStyle::IconButton("##play", EditorStyle::Icon::Play, false, "プレイ (F1)：今の内容で最初から遊ぶ", ToolButtonSize)) {
					ToggleEditMode();
				}

				// 右：ギズモの表示。
				ImGui::SameLine(windowWidth - ToolButtonSize - ImGui::GetFrameHeight() - 14.0f);
				if (EditorStyle::IconButton("##gizmos", EditorStyle::Icon::Gizmo, m_showSceneGizmos,
					"ギズモ：鬼の視界・物音の範囲などを床の上に描く", ToolButtonSize)) {
					m_showSceneGizmos = !m_showSceneGizmos;
				}
				ImGui::SameLine();
				if (ImGui::ArrowButton("##gizmoMenu", ImGuiDir_Down)) {
					ImGui::OpenPopup("##GizmoOptions");
				}
				if (ImGui::BeginPopup("##GizmoOptions")) {
					ImGui::MenuItem("シーン窓に表示", nullptr, &m_showSceneGizmos);
					ImGui::MenuItem("プレイ中も表示", nullptr, &m_showPlayGizmos);
					ImGui::EndPopup();
				}
			}
			ImGui::End();
			ImGui::PopStyleVar(2);
			ImGui::PopStyleColor();
		}

		void SceneEditor::DrawStatusBar()
		{
			ImGuiViewport* viewport = ImGui::GetMainViewport();
			const float height = ImGui::GetFrameHeight() + 2.0f;
			ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::ColorConvertU32ToFloat4(EditorStyle::Dark));
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 2.0f));
			const ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings |
				ImGuiWindowFlags_NoScrollWithMouse;
			if (ImGui::BeginViewportSideBar("##EditorStatusBar", viewport, ImGuiDir_Down, height, flags)) {
				// 左：最後のログ（Unityと同じく、コンソールを閉じていても最新の1件が見える）。
				const auto& entries = Debug::GetLogEntries();
				const float rightWidth = 220.0f;
				if (!entries.empty()) {
					const Debug::LogEntry& last = entries.back();
					const float iconSize = ImGui::GetFontSize() - 2.0f;
					const ImVec2 position = ImGui::GetCursorScreenPos();
					const float iconY = position.y + (ImGui::GetTextLineHeight() - iconSize) * 0.5f + 1.0f;
					EditorStyle::DrawIcon(ImGui::GetWindowDrawList(), GetLogIcon(last.Level),
						ImVec2(position.x, iconY), ImVec2(position.x + iconSize, iconY + iconSize), GetLogColor(last.Level));
					ImGui::SetCursorScreenPos(ImVec2(position.x + iconSize + 6.0f, position.y + 1.0f));
					ImGui::PushClipRect(ImGui::GetCursorScreenPos(),
						ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - rightWidth, position.y + height), true);
					ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(GetLogColor(last.Level)), "%s", FirstLine(last.Message).c_str());
					ImGui::PopClipRect();
					ImGui::SameLine();
				}
				// 右：未保存の印とFPS。
				const ImGuiIO& io = ImGui::GetIO();
				ImGui::SetCursorPosX(ImGui::GetWindowWidth() - rightWidth);
				if (m_host->HasUnsavedChanges()) {
					// 未保存の印（丸）は、日本語のフォントに字形が無いので図形で描く。
					const ImVec2 position = ImGui::GetCursorScreenPos();
					const float radius = ImGui::GetFontSize() * 0.22f;
					ImGui::GetWindowDrawList()->AddCircleFilled(
						ImVec2(position.x + radius, position.y + ImGui::GetTextLineHeight() * 0.5f + 1.0f), radius, EditorStyle::Warning);
					ImGui::Dummy(ImVec2(radius * 2.0f + 2.0f, ImGui::GetTextLineHeight()));
					ImGui::SameLine(0.0f, 4.0f);
					ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(EditorStyle::Warning), "未保存");
				}
				else {
					ImGui::TextDisabled("保存済み");
				}
				ImGui::SameLine(ImGui::GetWindowWidth() - 110.0f);
				ImGui::TextDisabled("%.1f FPS", io.Framerate);
			}
			ImGui::End();
			ImGui::PopStyleVar();
			ImGui::PopStyleColor();
		}

		// =====================================================================================
		// ドッキング
		// =====================================================================================
		void SceneEditor::DrawDockSpace()
		{
			ImGuiViewport* viewport = ImGui::GetMainViewport();
			const ImGuiID dockSpaceId = ImGui::GetID("EditorDockSpace");
			// 初めて（imgui.iniに配置が無い時）と、「レイアウトを初期化」の時は、Unityと同じ並びを作る。
			if (m_shouldResetLayout || !ImGui::DockBuilderGetNode(dockSpaceId)) {
				BuildDefaultLayout(dockSpaceId, viewport->WorkSize);
				m_shouldResetLayout = false;
			}
			ImGui::DockSpaceOverViewport(dockSpaceId, viewport, ImGuiDockNodeFlags_None);
		}

		void SceneEditor::BuildDefaultLayout(ImGuiID dockSpaceId, const ImVec2& size)
		{
			// 左にヒエラルキー、右にインスペクター、中央の下にコンソール、中央にシーンとゲームのタブ。
			ImGui::DockBuilderRemoveNode(dockSpaceId);
			ImGui::DockBuilderAddNode(dockSpaceId, ImGuiDockNodeFlags_DockSpace);
			ImGui::DockBuilderSetNodeSize(dockSpaceId, size);
			ImGuiID center = dockSpaceId;
			const ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.18f, nullptr, &center);
			const ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.30f, nullptr, &center);
			const ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.28f, nullptr, &center);
			ImGui::DockBuilderDockWindow(HierarchyWindow, left);
			ImGui::DockBuilderDockWindow(InspectorWindow, right);
			ImGui::DockBuilderDockWindow(ConsoleWindow, bottom);
			ImGui::DockBuilderDockWindow(SceneWindow, center);
			ImGui::DockBuilderDockWindow(GameWindow, center);
			ImGui::DockBuilderFinish(dockSpaceId);
			m_showHierarchy = true;
			m_showInspector = true;
			m_showScene = true;
			m_showGame = true;
			m_showConsole = true;
			m_shouldFocusScene = true;
		}

		// =====================================================================================
		// ヒエラルキー
		// =====================================================================================
		void SceneEditor::DrawHierarchy(GameObject* selected)
		{
			if (!m_showHierarchy) {
				return;
			}
			if (!ImGui::Begin(HierarchyWindow, &m_showHierarchy)) {
				ImGui::End();
				return;
			}

			ImGui::SetNextItemWidth(-FLT_MIN);
			ImGui::InputTextWithHint("##search", "検索", m_hierarchyFilter, sizeof(m_hierarchyFilter));
			const std::string filter = m_hierarchyFilter;

			// 種類ごとにまとめる。見出しの順は、その種類が最初に作られた順。
			std::vector<std::string> kinds;
			std::map<std::string, std::vector<GameObject*>> objectsByKind;
			for (GameObject* object : Manager::GameObjectManager::Instance().GetGameObjects()) {
				if (!object || object->GetName().empty()) {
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
			std::string focusTarget;
			if (ImGui::BeginChild("##tree")) {
				const ImGuiTreeNodeFlags rootFlags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnArrow |
					ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth;
				const bool isRootOpen = ImGui::TreeNodeEx("##scene", rootFlags, "%sStage", IconSpace);
				DrawRowIcon(EditorStyle::Icon::Scene, EditorStyle::Text);
				if (isRootOpen) {
					for (const std::string& kind : kinds) {
						const std::vector<GameObject*>& objects = objectsByKind[kind];
						const bool containsSelection = selected && selected->GetKind() == kind;
						// 画面上で選んだ時と絞り込み中は、その種類を開く。
						if ((m_shouldRevealSelection && containsSelection) || !filter.empty()) {
							ImGui::SetNextItemOpen(true);
						}
						// 1つしか無い種類（主人公・カメラなど）は、最初から開いておく。
						ImGuiTreeNodeFlags kindFlags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
							ImGuiTreeNodeFlags_SpanAvailWidth;
						if (objects.size() == 1) {
							kindFlags |= ImGuiTreeNodeFlags_DefaultOpen;
						}
						const bool isKindOpen = ImGui::TreeNodeEx(kind.c_str(), kindFlags, "%s%s  (%d)",
							IconSpace, m_host->GetKindLabel(kind), static_cast<int>(objects.size()));
						DrawRowIcon(EditorStyle::Icon::Folder, IM_COL32(150, 150, 150, 255));
						if (!isKindOpen) {
							continue;
						}
						for (GameObject* object : objects) {
							const bool isSelected = object == selected;
							ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen |
								ImGuiTreeNodeFlags_SpanAvailWidth;
							if (isSelected) {
								flags |= ImGuiTreeNodeFlags_Selected;
							}
							ImGui::TreeNodeEx(object->GetName().c_str(), flags, "%s%s", IconSpace, object->GetName().c_str());
							DrawRowIcon(GetObjectIcon(*object), isSelected ? IM_COL32(230, 230, 230, 255) : EditorStyle::Text);
							if (ImGui::IsItemClicked()) {
								nextSelection = object->GetName();
							}
							// ダブルクリックで、その物へ寄る（Unityと同じ）。
							if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
								focusTarget = object->GetName();
							}
							if (isSelected && m_shouldRevealSelection) {
								ImGui::SetScrollHereY();
							}
						}
						ImGui::TreePop();
					}
					ImGui::TreePop();
				}
			}
			ImGui::EndChild();
			m_shouldRevealSelection = false;
			ImGui::End();

			if (!nextSelection.empty()) {
				Select(nextSelection, false);
			}
			if (!focusTarget.empty()) {
				if (GameObject* object = FindObject(focusTarget)) {
					if (const auto* transform = object->GetComponent<Component::Transform>()) {
						FocusOn(transform->GetPosition());
					}
				}
			}
		}

		// =====================================================================================
		// シーン・ゲーム
		// =====================================================================================
		void SceneEditor::DrawViewImage(View& view, const ImVec2& available, bool keepAspect)
		{
			ImVec2 size(std::floor(available.x), std::floor(available.y));
			if (size.x < 1.0f || size.y < 1.0f) {
				view.ImageSize = ImVec2(0.0f, 0.0f);
				return;
			}
			if (keepAspect && view.Target.IsValid()) {
				// 画像の縦横比を保って、窓の中へ収める（余白は背景の色）。
				const float aspect = static_cast<float>(view.Target.GetWidth()) / static_cast<float>(view.Target.GetHeight());
				if (size.x / size.y > aspect) {
					size.x = std::floor(size.y * aspect);
				}
				else {
					size.y = std::floor(size.x / aspect);
				}
			}
			const ImVec2 cursor = ImGui::GetCursorPos();
			ImGui::SetCursorPos(ImVec2(cursor.x + std::floor((available.x - size.x) * 0.5f), cursor.y + std::floor((available.y - size.y) * 0.5f)));
			if (view.Target.IsValid()) {
				ImGui::Image(reinterpret_cast<ImTextureID>(view.Target.GetShaderResourceView()), size);
			}
			else {
				ImGui::Dummy(size);
			}
			view.ImagePosition = ImGui::GetItemRectMin();
			view.ImageSize = size;
		}

		void SceneEditor::DrawSceneWindow(GameObject* selected)
		{
			if (!m_showScene) {
				m_sceneView.IsVisible = false;
				m_sceneView.IsHovered = false;
				return;
			}
			if (m_shouldFocusScene) {
				ImGui::SetNextWindowFocus();
				m_shouldFocusScene = false;
			}
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
			const bool isOpen = ImGui::Begin(SceneWindow, &m_showScene, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
			ImGui::PopStyleVar();
			m_sceneView.IsVisible = isOpen;
			if (!isOpen) {
				m_sceneView.IsHovered = false;
				ImGui::End();
				return;
			}

			// 窓の上の細いツールバー（Unityのシーンビューと同じ位置）。
			ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(EditorStyle::Background));
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 3.0f));
			const float barHeight = ImGui::GetFrameHeight() + 6.0f;
			if (ImGui::BeginChild("##sceneBar", ImVec2(0.0f, barHeight), ImGuiChildFlags_AlwaysUseWindowPadding,
				ImGuiWindowFlags_NoScrollbar)) {
				ImGui::Checkbox("ギズモ", &m_showSceneGizmos);
				ImGui::SameLine(0.0f, 16.0f);
				ImGui::SetNextItemWidth(150.0f);
				ImGui::SliderFloat("##cameraSpeed", &m_cameraSpeed, 0.1f, 5.0f, "カメラの速さ %.1f");
				if (!m_host->CanEdit()) {
					ImGui::SameLine(0.0f, 16.0f);
					ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(EditorStyle::Warning), "保存データから作っていないので編集できません");
				}
				ImGui::SameLine(0.0f, 16.0f);
				ImGui::TextDisabled("右ドラッグ＋WASD/QE：飛ぶ　中ドラッグ：平行移動　Alt＋左ドラッグ：回る　ホイール：前後　F：寄る");
			}
			ImGui::EndChild();
			ImGui::PopStyleVar();
			ImGui::PopStyleColor();

			const ImVec2 available = ImGui::GetContentRegionAvail();
			m_sceneView.RequestedSize = ImVec2(std::floor(available.x), std::floor(available.y));
			DrawViewImage(m_sceneView, available, false);
			m_sceneView.IsHovered = m_sceneView.ImageSize.x > 0.0f && ImGui::IsItemHovered();

			UpdateSceneCamera();
			if (m_sceneView.ImageSize.x > 0.0f) {
				DrawSceneOverlays(selected);
			}
			ImGui::End();
		}

		void SceneEditor::DrawGameWindow()
		{
			if (!m_showGame) {
				m_gameView.IsVisible = false;
				return;
			}
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
			const bool isOpen = ImGui::Begin(GameWindow, &m_showGame, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
			ImGui::PopStyleVar();
			m_gameView.IsVisible = isOpen;
			if (isOpen) {
				DrawViewImage(m_gameView, ImGui::GetContentRegionAvail(), true);
				if (m_gameView.ImageSize.x > 0.0f) {
					// 止まっている時の、主人公を追うカメラの絵。プレイはF1で全画面になる。
					ImGui::GetWindowDrawList()->AddText(
						ImVec2(m_gameView.ImagePosition.x + 8.0f, m_gameView.ImagePosition.y + 6.0f),
						IM_COL32(255, 255, 255, 170), "主人公のカメラ（F1でこの位置からプレイ）");
				}
			}
			ImGui::End();
		}

		// =====================================================================================
		// コンソール
		// =====================================================================================
		void SceneEditor::DrawConsole()
		{
			if (!m_showConsole) {
				return;
			}
			if (!ImGui::Begin(ConsoleWindow, &m_showConsole)) {
				ImGui::End();
				return;
			}

			const auto& entries = Debug::GetLogEntries();
			int infoCount = 0;
			int warningCount = 0;
			int errorCount = 0;
			for (const Debug::LogEntry& entry : entries) {
				switch (entry.Level) {
				case Debug::LogLevel::Warning: warningCount += entry.Count; break;
				case Debug::LogLevel::Error: errorCount += entry.Count; break;
				default: infoCount += entry.Count; break;
				}
			}

			// 上の行：クリア・まとめる・検索と、種類ごとの切り替え（件数付き）。
			if (ImGui::Button("クリア")) {
				Debug::ClearLog();
			}
			ImGui::SameLine();
			ImGui::Checkbox("まとめる", &m_consoleCollapse);
			ImGui::SameLine();
			ImGui::SetNextItemWidth(180.0f);
			ImGui::InputTextWithHint("##consoleFilter", "検索", m_consoleFilter, sizeof(m_consoleFilter));
			const float togglesWidth = 200.0f;
			ImGui::SameLine((std::max)(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - togglesWidth));
			LogToggle("##info", EditorStyle::Icon::Info, EditorStyle::Text, infoCount, m_consoleShowInfo, "情報を表示する");
			ImGui::SameLine(0.0f, 2.0f);
			LogToggle("##warning", EditorStyle::Icon::Warning, EditorStyle::Warning, warningCount, m_consoleShowWarning, "警告を表示する");
			ImGui::SameLine(0.0f, 2.0f);
			LogToggle("##error", EditorStyle::Icon::Error, EditorStyle::Error, errorCount, m_consoleShowError, "エラーを表示する");
			ImGui::Separator();

			// 出す行。まとめる時は、同じ種類・内容・場所の物を最初の位置に1行にして件数を足す。
			struct Row {
				const Debug::LogEntry* Entry;
				int Count;
			};
			std::vector<Row> rows;
			std::map<std::tuple<int, std::string, std::string>, std::size_t> collapsed;
			const std::string filter = m_consoleFilter;
			for (const Debug::LogEntry& entry : entries) {
				const bool isWarning = entry.Level == Debug::LogLevel::Warning;
				const bool isError = entry.Level == Debug::LogLevel::Error;
				if ((isWarning && !m_consoleShowWarning) || (isError && !m_consoleShowError) ||
					(!isWarning && !isError && !m_consoleShowInfo)) {
					continue;
				}
				if (!filter.empty() && entry.Message.find(filter) == std::string::npos) {
					continue;
				}
				if (m_consoleCollapse) {
					const auto key = std::make_tuple(static_cast<int>(entry.Level), entry.Message, entry.Location);
					const auto found = collapsed.find(key);
					if (found != collapsed.end()) {
						rows[found->second].Count += entry.Count;
						continue;
					}
					collapsed.emplace(key, rows.size());
				}
				rows.push_back({ &entry, entry.Count });
			}

			if (ImGui::BeginChild("##logList", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) {
				// 一番下を見ている間に新しいログが来たら、一番下へ付いていく。
				const bool isAtBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f;
				const float rowHeight = ImGui::GetTextLineHeightWithSpacing() + 4.0f;
				const float iconSize = ImGui::GetFontSize() - 2.0f;
				ImDrawList* drawList = ImGui::GetWindowDrawList();
				ImGuiListClipper clipper;
				clipper.Begin(static_cast<int>(rows.size()), rowHeight);
				while (clipper.Step()) {
					for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index) {
						const Row& row = rows[static_cast<std::size_t>(index)];
						const ImVec2 position = ImGui::GetCursorScreenPos();
						const float width = ImGui::GetContentRegionAvail().x;
						ImGui::PushID(index);
						ImGui::InvisibleButton("##row", ImVec2((std::max)(width, 1.0f), rowHeight));
						const bool hovered = ImGui::IsItemHovered();
						ImGui::PopID();
						const ImVec2 rectMax(position.x + width, position.y + rowHeight);
						if (hovered) {
							drawList->AddRectFilled(position, rectMax, IM_COL32(70, 70, 70, 255));
						}
						else if (index % 2 == 1) {
							drawList->AddRectFilled(position, rectMax, IM_COL32(255, 255, 255, 8));
						}
						const float iconY = position.y + (rowHeight - iconSize) * 0.5f;
						EditorStyle::DrawIcon(drawList, GetLogIcon(row.Entry->Level), ImVec2(position.x + 4.0f, iconY),
							ImVec2(position.x + 4.0f + iconSize, iconY + iconSize), GetLogColor(row.Entry->Level));
						const std::string text = FirstLine(row.Entry->Message);
						drawList->AddText(ImVec2(position.x + iconSize + 10.0f, position.y + (rowHeight - ImGui::GetTextLineHeight()) * 0.5f),
							GetLogColor(row.Entry->Level), text.c_str());
						if (row.Count > 1) {
							// 件数の札（右端）。
							char countText[16];
							std::snprintf(countText, sizeof(countText), "%d", row.Count);
							const ImVec2 textSize = ImGui::CalcTextSize(countText);
							const ImVec2 badgeMin(rectMax.x - textSize.x - 16.0f, position.y + 3.0f);
							drawList->AddRectFilled(badgeMin, ImVec2(rectMax.x - 4.0f, rectMax.y - 3.0f), IM_COL32(90, 90, 90, 255), 8.0f);
							drawList->AddText(ImVec2(badgeMin.x + 6.0f, position.y + (rowHeight - textSize.y) * 0.5f), EditorStyle::Text, countText);
						}
						if (hovered) {
							ImGui::SetTooltip("%s\n%s", row.Entry->Message.c_str(), row.Entry->Location.c_str());
						}
					}
				}
				const std::uint64_t serial = Debug::GetLogSerial();
				if (serial != m_consoleLastSerial && isAtBottom) {
					ImGui::SetScrollHereY(1.0f);
				}
				m_consoleLastSerial = serial;
			}
			ImGui::EndChild();
			ImGui::End();
		}
	} // namespace Editor
} // namespace Engine
