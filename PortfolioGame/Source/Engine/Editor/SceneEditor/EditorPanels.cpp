//! @file EditorPanels.cpp
//! @brief シーンエディタの窓（メインメニュー・ツールバー・ステータスバー・ドッキング・ヒエラルキー・シーン・モーション・描画設定・コンソール）の実装

#include "SceneEditor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "../EditorStyle/EditorStyle.h"
#include "../../Application/Application.h"
#include "../Gizmos/Gizmos.h"
#include "../../Component/Animator/Animator.h"
#include "../../Component/CameraController/CameraController.h"
#include "../../Component/DirectionalLight/DirectionalLight.h"
#include "../../Component/Transform/Transform.h"
#include "../../GameObject/GameObject.h"
#include "../../Manager/AnimationManager/AnimationManager.h"
#include "../../Manager/GameObjectManager/GameObjectManager.h"
#include "../../Renderer/AmbientOcclusionRenderer/AmbientOcclusionRenderer.h"
#include "../../Renderer/GraphicsSettings/GraphicsSettings.h"
#include "../../Renderer/Renderer.h"
#include "../../Resource/Animation/AnimationClipResource.h"
#include "../../Resource/Model/SkinnedModelResource/SkinnedModelResource.h"
#include "../../Utility/Debug/Debug.h"
#include "../../Utility/FrameProfiler/FrameProfiler.h"
#include "../../Utility/FrameRateLimit.h"
#include "../../../Library/Imgui/imgui_internal.h"

namespace Engine {
	namespace Editor {
		namespace {
			//--------------------------------------------------------------
			//! @name 窓の名前
			//! @detail `###` から後ろがImGuiの内部の名前で、imgui.iniにドッキングの配置として残る。
			//--------------------------------------------------------------
			//!@{

			constexpr const char* HierarchyWindow = "ヒエラルキー###Hierarchy";		//!< ヒエラルキーの窓
			constexpr const char* InspectorWindow = "インスペクター###Inspector";	//!< インスペクターの窓
			constexpr const char* SceneWindow = "シーン###Scene";					//!< シーンの窓
			constexpr const char* ConsoleWindow = "コンソール###Console";			//!< コンソールの窓
			constexpr const char* MotionWindow = "モーション###Motion";				//!< モーションの窓
			constexpr const char* GraphicsWindow = "描画設定###Graphics";			//!< 描画設定の窓
			constexpr const char* RevertPopup = "保存した状態へ戻す###RevertScene";	//!< 「保存した状態へ戻す」の確認
			constexpr const char* RemovePopup = "物を消す###RemoveObject";			//!< 「消す」の確認

			//!@}

			constexpr float ToolbarHeight = 36.0f;		//!< 上のツールバーの高さ
			constexpr float ToolButtonSize = 28.0f;		//!< ツールバーのアイコンのボタンの幅
			//! コマ送りのボタンを押し続けた時に、進み続け始めるまでの秒数。
			constexpr float StepButtonRepeatDelaySeconds = 0.4f;

			//----------------------------------------------------------------------------
			//! ファイル名（拡張子なし）を、ImGuiへ渡せるUTF-8の文字列にする。
			//! @param [in] path ファイルの場所
			//! @return 拡張子を除いたファイル名（UTF-8）
			//----------------------------------------------------------------------------
			std::string GetFileTitle(const std::filesystem::path& path)
			{
				const std::u8string title = path.stem().u8string();
				return std::string(reinterpret_cast<const char*>(title.data()), title.size());
			}

			//! ヒエラルキーの行の先頭に置く、アイコンのための空き（全角の空白1つと半角の空白2つ）。
			constexpr const char* IconSpace = "\xE3\x80\x80  ";

			//----------------------------------------------------------------------------
			//! ヒエラルキーの行に出す、物のアイコンを選ぶ。
			//! @param [in] object 物
			//! @return カメラを持つ物はカメラ、光源を持つ物は光源、ほかは物のアイコン
			//----------------------------------------------------------------------------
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

			//----------------------------------------------------------------------------
			//! 直前に描いた木の行の、文字の位置へアイコンを描く。
			//! @detail 行の文字の先頭にはIconSpaceを置いて、アイコンの場所を空けておく。
			//! @param [in] icon  描くアイコン
			//! @param [in] color 色
			//----------------------------------------------------------------------------
			void DrawRowIcon(EditorStyle::Icon icon, ImU32 color)
			{
				const ImVec2 rectMin = ImGui::GetItemRectMin();
				const ImVec2 rectMax = ImGui::GetItemRectMax();
				const float size = ImGui::GetFontSize() - 2.0f;
				const float x = rectMin.x + ImGui::GetTreeNodeToLabelSpacing() + 1.0f;
				const float y = (rectMin.y + rectMax.y - size) * 0.5f;
				EditorStyle::DrawIcon(ImGui::GetWindowDrawList(), icon, ImVec2(x, y), ImVec2(x + size, y + size), color);
			}

			//----------------------------------------------------------------------------
			//! ログの種類に合わせたアイコンを選ぶ。
			//! @param [in] level ログの種類
			//! @return 警告・エラー・それ以外（情報）のアイコン
			//----------------------------------------------------------------------------
			EditorStyle::Icon GetLogIcon(Debug::LogLevel level)
			{
				switch (level) {
				case Debug::LogLevel::Warning: return EditorStyle::Icon::Warning;
				case Debug::LogLevel::Error: return EditorStyle::Icon::Error;
				default: return EditorStyle::Icon::Info;
				}
			}

			//----------------------------------------------------------------------------
			//! ログの種類に合わせた文字の色を選ぶ。
			//! @param [in] level ログの種類
			//! @return 警告・エラー・それ以外（情報）の色
			//----------------------------------------------------------------------------
			ImU32 GetLogColor(Debug::LogLevel level)
			{
				switch (level) {
				case Debug::LogLevel::Warning: return EditorStyle::Warning;
				case Debug::LogLevel::Error: return EditorStyle::Error;
				default: return EditorStyle::Text;
				}
			}

			//----------------------------------------------------------------------------
			//! 改行の前までの1行目を返す。
			//! @param [in] text 文字列
			//! @return 1行目。改行が無ければtextのまま
			//----------------------------------------------------------------------------
			std::string FirstLine(const std::string& text)
			{
				const std::size_t end = text.find('\n');
				return end == std::string::npos ? text : text.substr(0, end);
			}

			//----------------------------------------------------------------------------
			//! コンソールの、アイコンと件数の付いた切り替えボタンを置く。
			//! @param [in]     id      ImGuiの項目のID
			//! @param [in]     icon    アイコン
			//! @param [in]     color   入っている時のアイコンの色
			//! @param [in]     count   件数
			//! @param [in,out] enabled 入っているか。押すと切り替わる
			//! @param [in]     tooltip マウスを乗せた時の説明
			//----------------------------------------------------------------------------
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
		//----------------------------------------------------------------------------
		//! メインメニューと、「保存した状態へ戻す」「消す」の確認を描く。
		//! @detail メニューの中からはポップアップを開けないので、確認は印（m_shouldOpenRevert・m_shouldOpenRemove）を見て、
		//! メニューの外で開く。
		//----------------------------------------------------------------------------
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
					if (ImGui::MenuItem("再開（続きからプレイ）", "F1")) {
						ToggleOpen();
					}
					if (ImGui::MenuItem("コマ送り", "F2", false, !m_isAdvancing)) {
						RequestStep();
					}
					if (ImGui::MenuItem("エディタを出したまま進める", "F3", m_isAdvancing)) {
						ToggleAdvance();
					}
					if (ImGui::MenuItem("最初の配置へ戻す", "F5")) {
						RestartStopped();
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
					// 足す：シーン窓のカメラが見ている床へ置く。
					if (ImGui::BeginMenu("足す", !m_host->GetAddableKinds().empty())) {
						const std::string kind = DrawAddMenuItems();
						if (!kind.empty()) {
							AddObject(kind);
						}
						ImGui::EndMenu();
					}
					{
						GameObject* selected = FindSelected();
						const bool canRemove = selected && m_host->CanRemoveObject(*selected);
						if (ImGui::MenuItem("複製", "Ctrl+D", false, canRemove)) {
							DuplicateSelected();
						}
						if (ImGui::MenuItem("消す...", "Delete", false, canRemove)) {
							m_shouldOpenRemove = true;
						}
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
					ImGui::MenuItem("モーション", nullptr, &m_showMotion);
					ImGui::MenuItem("コンソール", nullptr, &m_showConsole);
					ImGui::MenuItem("描画設定", nullptr, &m_showGraphics);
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

			// 「消す」の確認。消すとSceneを作り直すので、止めた所の状態は最初の配置へ戻る。
			if (m_shouldOpenRemove) {
				ImGui::OpenPopup(RemovePopup);
				m_shouldOpenRemove = false;
			}
			ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
			if (ImGui::BeginPopupModal(RemovePopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
				ImGui::Text("「%s」を消します。", m_selectedName.c_str());
				ImGui::TextUnformatted("Sceneを作り直すので、ゲームは最初の配置へ戻ります。");
				ImGui::TextUnformatted("（変えた置き方と調整値は残ります。元に戻すことはできません）");
				ImGui::Spacing();
				if (ImGui::Button("消す", ImVec2(110.0f, 0.0f))) {
					RemoveSelected();
					ImGui::CloseCurrentPopup();
				}
				ImGui::SameLine();
				if (ImGui::Button("やめる", ImVec2(110.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
					ImGui::CloseCurrentPopup();
				}
				ImGui::EndPopup();
			}
		}

		//----------------------------------------------------------------------------
		//! 上のツールバー（ツール・再生の操作・フレームレート・ギズモの表示）を描く。
		//! @detail 左にツールとギズモの向き、中央に再開・コマ送り・進める・最初の配置へ戻す、右にフレームレートとギズモを置く。
		//----------------------------------------------------------------------------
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

				// 中央：再開（F1）・コマ送り（F2）・出したまま進める（F3）・最初の配置へ戻す（F5）。
				const float windowWidth = ImGui::GetWindowWidth();
				const float playWidth = ToolButtonSize * 4.0f + ImGui::GetStyle().ItemSpacing.x * 3.0f;
				ImGui::SameLine((windowWidth - playWidth) * 0.5f);
				if (EditorStyle::IconButton("##play", EditorStyle::Icon::Play, false,
					"再開 (F1)：エディタを消して、続きからプレイする", ToolButtonSize)) {
					ToggleOpen();
				}
				ImGui::SameLine();
				ImGui::BeginDisabled(m_isAdvancing);
				const bool isStepPressed = EditorStyle::IconButton("##step", EditorStyle::Icon::Step, false,
					"コマ送り (F2)：1フレームだけ進める（押し続けると進み続ける）", ToolButtonSize);
				// 押した時に1フレーム。押し続けている間は、少し待ってから進み続ける。
				if (isStepPressed ||
					(ImGui::IsItemActive() && ImGui::GetIO().MouseDownDuration[ImGuiMouseButton_Left] > StepButtonRepeatDelaySeconds)) {
					RequestStep();
				}
				ImGui::EndDisabled();
				ImGui::SameLine();
				if (EditorStyle::IconButton("##advance", m_isAdvancing ? EditorStyle::Icon::Pause : EditorStyle::Icon::Advance, m_isAdvancing,
					m_isAdvancing ? "止める (F3)" : "進める (F3)：エディタを出したまま、ゲームを進める", ToolButtonSize)) {
					ToggleAdvance();
				}
				ImGui::SameLine();
				if (EditorStyle::IconButton("##restart", EditorStyle::Icon::Restart, false,
					"最初の配置へ戻す (F5)：保存データから作り直して、止まったままにする", ToolButtonSize)) {
					RestartStopped();
				}

				// 右：フレームレートの決め方と、ギズモの表示。
				const float gizmoX = windowWidth - ToolButtonSize - ImGui::GetFrameHeight() - 14.0f;
				DrawFrameRateButton(gizmoX - 12.0f);
				ImGui::SameLine(gizmoX);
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
					ImGui::Separator();
					bool showNavMesh = Gizmos::IsNavMeshShown();
					if (ImGui::MenuItem("経路探索のメッシュ", nullptr, &showNavMesh)) {
						Gizmos::SetNavMeshShown(showNavMesh);
					}
					ImGui::EndPopup();
				}
			}
			ImGui::End();
			ImGui::PopStyleVar(2);
			ImGui::PopStyleColor();
		}

		//----------------------------------------------------------------------------
		//! ツールバーの、フレームレートの決め方を選ぶボタンを置く。
		//! @detail 決め方は、画面に合わせる・毎秒 N コマ・上限なし。押すと選ぶ一覧が開く。
		//! 選んだ決め方は保存しない（起動のたびに「画面に合わせる」へ戻る）。
		//----------------------------------------------------------------------------
		void SceneEditor::DrawFrameRateButton(float rightX)
		{
			// 今の決め方をボタンの文字にする。押すと、選ぶ一覧が開く。実際のコマの数は、ステータスバーの右端に出ている。
			char label[32];
			switch (FrameRateLimit::GetMode()) {
			case FrameRateLimit::Mode::Fixed:
				std::snprintf(label, sizeof(label), "%d FPS", FrameRateLimit::GetFixedFps());
				break;
			case FrameRateLimit::Mode::Unlimited:
				std::snprintf(label, sizeof(label), "上限なし");
				break;
			default:
				std::snprintf(label, sizeof(label), "画面に合わせる");
				break;
			}
			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));
			const float width = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
			ImGui::SameLine(rightX - width);
			ImGui::PushID("FrameRate");
			if (ImGui::Button(label)) {
				// 一覧の入力欄は、今のコマの数から始める（決めていない時は、前に打った値のまま）。
				if (FrameRateLimit::GetMode() == FrameRateLimit::Mode::Fixed) {
					m_frameRateInput = FrameRateLimit::GetFixedFps();
				}
				ImGui::OpenPopup("##FrameRateOptions");
			}
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("フレームレート：1秒に進めるコマの数の決め方（保存はしない。起動のたびに「画面に合わせる」へ戻る）");
			}
			ImGui::PopStyleVar();

			// ツールバーは余白と間隔を詰めているので、一覧の中はふつうの広さへ戻す。
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 8.0f));
			ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 4.0f));
			if (ImGui::BeginPopup("##FrameRateOptions")) {
				const FrameRateLimit::Mode mode = FrameRateLimit::GetMode();
				if (ImGui::MenuItem("画面に合わせる", nullptr, mode == FrameRateLimit::Mode::MatchDisplay)) {
					FrameRateLimit::SetMatchDisplay();
					SetStatus("フレームレート：画面のリフレッシュレートに合わせる");
				}
				ImGui::SetItemTooltip("ふだんの進め方。絵が替わる時にコマの始まりをそろえる（間に合わなければ、2〜4回に1回へ自動で落とす）。");
				ImGui::Separator();
				static constexpr int Choices[] = { 30, 60, 120, 144, 240 };
				for (const int fps : Choices) {
					char name[32];
					std::snprintf(name, sizeof(name), "%d FPS", fps);
					if (ImGui::MenuItem(name, nullptr, mode == FrameRateLimit::Mode::Fixed && FrameRateLimit::GetFixedFps() == fps)) {
						FrameRateLimit::SetFixed(fps);
						SetStatus(std::string("フレームレート：毎秒 ") + std::to_string(fps) + " コマ");
					}
				}
				// 好きな数。打っている途中の数（「144」の「1」）へ変わらないよう、確定した時（Enter・欄の外を押す）に変える。
				ImGui::AlignTextToFramePadding();
				ImGui::TextUnformatted("指定");
				ImGui::SameLine();
				ImGui::SetNextItemWidth(70.0f);
				ImGui::InputInt("FPS##custom", &m_frameRateInput, 0, 0);
				if (ImGui::IsItemDeactivatedAfterEdit()) {
					m_frameRateInput = (std::clamp)(m_frameRateInput, FrameRateLimit::MinimumFps, FrameRateLimit::MaximumFps);
					FrameRateLimit::SetFixed(m_frameRateInput);
					SetStatus(std::string("フレームレート：毎秒 ") + std::to_string(m_frameRateInput) + " コマ");
				}
				// 1コマで進める時間には上限（0.05秒。Game/Core/FrameTime.h）がある。
				// それより長いコマでは、ゲームの進みが遅くなる。
				ImGui::SetItemTooltip("%d〜%d。毎秒 20 コマより少なくすると、ゲームの進みが遅くなる\n（1コマで進める時間に、上限があるため）。",
					FrameRateLimit::MinimumFps, FrameRateLimit::MaximumFps);
				ImGui::Separator();
				if (ImGui::MenuItem("上限なし", nullptr, mode == FrameRateLimit::Mode::Unlimited)) {
					FrameRateLimit::SetUnlimited();
					SetStatus("フレームレート：上限なし（待たない）");
				}
				ImGui::SetItemTooltip("垂直同期も待たずに回す。1フレームに掛かる本当の時間を見る時に使う（CPUとGPUを使い切る）。");
				ImGui::EndPopup();
			}
			ImGui::PopStyleVar(2);
			ImGui::PopID();
		}

		//----------------------------------------------------------------------------
		//! 下のステータスバー（最後のログ・ゲームの状態・未保存の印・FPS）を描く。
		//----------------------------------------------------------------------------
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
				const float rightWidth = 400.0f;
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
				// 右：ゲームの状態、未保存の印、FPS。
				const ImGuiIO& io = ImGui::GetIO();
				ImGui::SetCursorPosX(ImGui::GetWindowWidth() - rightWidth);
				if (m_isAdvancing) {
					ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(EditorStyle::Accent), "進行中");
				}
				else {
					ImGui::TextUnformatted(m_hasProgressed ? "停止中（プレイの途中）" : "停止中（最初の配置）");
				}
				ImGui::SameLine(ImGui::GetWindowWidth() - 220.0f);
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
		//----------------------------------------------------------------------------
		//! 窓をドッキングする場所を、画面全体に置く。
		//! @detail 初めて（imgui.iniに配置が無い時）と、「レイアウトを初期化」の時は、初めの並びを作る。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 窓の並びを、Unityと同じ初めの並びに作り直す。
		//! @detail 並べた窓は全部出す（描画設定の窓は並べず、出すかも変えない）。シーンの窓を前に出す。
		//----------------------------------------------------------------------------
		void SceneEditor::BuildDefaultLayout(ImGuiID dockSpaceId, const ImVec2& size)
		{
			// 左にヒエラルキー、右にインスペクター、中央の下にコンソール、中央にシーン。
			ImGui::DockBuilderRemoveNode(dockSpaceId);
			ImGui::DockBuilderAddNode(dockSpaceId, ImGuiDockNodeFlags_DockSpace);
			ImGui::DockBuilderSetNodeSize(dockSpaceId, size);
			ImGuiID center = dockSpaceId;
			const ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.18f, nullptr, &center);
			const ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.30f, nullptr, &center);
			const ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.28f, nullptr, &center);
			// 右の列は、上にインスペクター、下にモーション。
			ImGuiID rightTop = right;
			const ImGuiID rightBottom = ImGui::DockBuilderSplitNode(rightTop, ImGuiDir_Down, 0.36f, nullptr, &rightTop);
			ImGui::DockBuilderDockWindow(HierarchyWindow, left);
			ImGui::DockBuilderDockWindow(InspectorWindow, rightTop);
			ImGui::DockBuilderDockWindow(MotionWindow, rightBottom);
			ImGui::DockBuilderDockWindow(ConsoleWindow, bottom);
			ImGui::DockBuilderDockWindow(SceneWindow, center);
			ImGui::DockBuilderFinish(dockSpaceId);
			m_showHierarchy = true;
			m_showInspector = true;
			m_showScene = true;
			m_showConsole = true;
			m_showMotion = true;
			m_shouldFocusScene = true;
		}

		// =====================================================================================
		// ヒエラルキー
		// =====================================================================================
		//----------------------------------------------------------------------------
		//! 「足す」の一覧（足せる種類。見出しのある種類は、見出しの下にまとめる）を描く。
		//! @detail メニューかポップアップの中で呼ぶ。
		//----------------------------------------------------------------------------
		std::string SceneEditor::DrawAddMenuItems()
		{
			const std::vector<std::string> kinds = m_host->GetAddableKinds();
			std::string selected;
			// 見出しの無い種類を先に、そのまま並べる。
			std::vector<std::string> groups;
			for (const std::string& kind : kinds) {
				const std::string group = m_host->GetKindGroup(kind);
				if (group.empty()) {
					if (ImGui::MenuItem(m_host->GetKindLabel(kind))) {
						selected = kind;
					}
				}
				else if (std::find(groups.begin(), groups.end(), group) == groups.end()) {
					groups.push_back(group);
				}
			}
			// 見出しのある種類は、見出しごとの下の段にまとめる（出てきた順）。
			if (!groups.empty()) {
				ImGui::Separator();
			}
			for (const std::string& group : groups) {
				if (!ImGui::BeginMenu(group.c_str())) {
					continue;
				}
				for (const std::string& kind : kinds) {
					if (group == m_host->GetKindGroup(kind) && ImGui::MenuItem(m_host->GetKindLabel(kind))) {
						selected = kind;
					}
				}
				ImGui::EndMenu();
			}
			return selected;
		}

		//----------------------------------------------------------------------------
		//! ヒエラルキー（種類ごとにまとめた物の一覧）の窓を描く。
		//! @detail 名前の付いた物だけを出す。クリックで選び、ダブルクリックでその物へ寄る。
		//! 選び直し・足す・寄るは、一覧を描き終えてから行う。
		//----------------------------------------------------------------------------
		void SceneEditor::DrawHierarchy(GameObject* selected)
		{
			if (!m_showHierarchy) {
				return;
			}
			if (!ImGui::Begin(HierarchyWindow, &m_showHierarchy)) {
				ImGui::End();
				return;
			}

			// 上の行：「足す」のボタン（足せる種類の一覧が開く）と検索欄。
			const std::vector<std::string> addableKinds = m_host->GetAddableKinds();
			std::string kindToAdd;
			if (!addableKinds.empty()) {
				if (ImGui::Button("＋ 足す")) {
					ImGui::OpenPopup("##AddObject");
				}
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("物を足す：シーン窓のカメラが見ている床へ置く\n複製は Ctrl+D、消すのは Delete");
				}
				if (ImGui::BeginPopup("##AddObject")) {
					kindToAdd = DrawAddMenuItems();
					ImGui::EndPopup();
				}
				ImGui::SameLine();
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
						// 1つしか無い種類（Player・カメラなど）は、最初から開いておく。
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
			// 物の一覧を回り終えてから足す（一覧を描いている途中で、物を増やさない）。
			if (!kindToAdd.empty()) {
				AddObject(kindToAdd);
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
		// シーン
		// =====================================================================================
		//----------------------------------------------------------------------------
		//! 窓の中に、使える大きさいっぱいの画像を描く。
		//! @detail 描いた位置と大きさをviewへ書く。描く先がまだ使えない時は、同じ大きさの空きだけを置く。
		//! 使える大きさが1ピクセルより小さい時は描かず、大きさを0にする。
		//----------------------------------------------------------------------------
		void SceneEditor::DrawViewImage(View& view, const ImVec2& available)
		{
			const ImVec2 size(std::floor(available.x), std::floor(available.y));
			if (size.x < 1.0f || size.y < 1.0f) {
				view.ImageSize = ImVec2(0.0f, 0.0f);
				return;
			}
			if (view.Target.IsValid()) {
				ImGui::Image(reinterpret_cast<ImTextureID>(view.Target.GetShaderResourceView()), size);
			}
			else {
				ImGui::Dummy(size);
			}
			view.ImagePosition = ImGui::GetItemRectMin();
			view.ImageSize = size;
		}

		//----------------------------------------------------------------------------
		//! シーンの窓（3Dの画像と、その上の細いツールバー）を描く。
		//! @detail 次のフレームの描画先の大きさを決め、自由カメラを動かし、画像の上にギズモなどを描く。
		//----------------------------------------------------------------------------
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
					ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(EditorStyle::Warning), "読み取り専用のマップなので編集できません");
				}
				ImGui::SameLine(0.0f, 16.0f);
				ImGui::TextDisabled("右ドラッグ＋WASD/QE：飛ぶ　中ドラッグ：平行移動　Alt＋左ドラッグ：回る　ホイール：前後　F：寄る");
			}
			ImGui::EndChild();
			ImGui::PopStyleVar();
			ImGui::PopStyleColor();

			const ImVec2 available = ImGui::GetContentRegionAvail();
			m_sceneView.RequestedSize = ImVec2(std::floor(available.x), std::floor(available.y));
			DrawViewImage(m_sceneView, available);
			m_sceneView.IsHovered = m_sceneView.ImageSize.x > 0.0f && ImGui::IsItemHovered();

			UpdateSceneCamera();
			if (m_sceneView.ImageSize.x > 0.0f) {
				DrawSceneOverlays(selected);
			}
			ImGui::End();
		}

		// =====================================================================================
		// モーション
		// =====================================================================================
		//----------------------------------------------------------------------------
		//! モーションの窓（今の状態と、1体だけの確かめ）を描く。
		//! @detail 確かめは、ゲームを止めている間だけ使える。選んだ1体だけを選んだモーションで動かし、ほかの物は止まったまま。
		//----------------------------------------------------------------------------
		void SceneEditor::DrawMotion(GameObject* selected)
		{
			if (!m_showMotion) {
				return;
			}
			// 前から使っている配置（imgui.ini）にこの窓が無い時は、インスペクターと同じ所へタブで並べる。
			if (const ImGuiWindow* inspector = ImGui::FindWindowByName(InspectorWindow); inspector && inspector->DockId != 0) {
				ImGui::SetNextWindowDockID(inspector->DockId, ImGuiCond_FirstUseEver);
			}
			if (!ImGui::Begin(MotionWindow, &m_showMotion)) {
				ImGui::End();
				return;
			}
			auto* animator = selected ? selected->GetComponent<Component::Animator>() : nullptr;
			if (!animator || !animator->GetModel()) {
				ImGui::PushTextWrapPos(0.0f);
				ImGui::TextDisabled("モーションを持つ物（プレイヤー・警備兵）を選ぶと、ここに出ます。");
				ImGui::PopTextWrapPos();
				ImGui::End();
				return;
			}
			using ClipPointer = std::shared_ptr<Resource::AnimationClipResource>;
			const auto getName = [](const ClipPointer& clip) {
				return clip ? GetFileTitle(clip->GetFilePath()) : std::string("（なし）");
			};
			const bool isPreviewing = animator->IsPreviewing() && m_previewName == selected->GetName();

			// 今の状態：ゲームが再生しているモーション。レイヤー0は全身、1から先は重ねるレイヤー。
			ImGui::SeparatorText("今の状態");
			if (ImGui::BeginTable("##layers", 4, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_RowBg)) {
				ImGui::TableSetupColumn("モーション", ImGuiTableColumnFlags_WidthStretch, 2.4f);
				ImGui::TableSetupColumn("時間 / 長さ", ImGuiTableColumnFlags_WidthStretch, 1.6f);
				ImGui::TableSetupColumn("速さ", ImGuiTableColumnFlags_WidthStretch, 0.8f);
				ImGui::TableSetupColumn("重み", ImGuiTableColumnFlags_WidthStretch, 0.8f);
				ImGui::TableHeadersRow();
				for (int layer = 0; layer < animator->GetLayerCount(); ++layer) {
					const ClipPointer& clip = animator->GetClip(layer);
					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::Text("%d  %s", layer, getName(clip).c_str());
					ImGui::TableSetColumnIndex(1);
					ImGui::Text("%.2f / %.2f", animator->GetTime(layer), clip ? clip->GetDuration() : 0.0f);
					ImGui::TableSetColumnIndex(2);
					ImGui::Text("%.2f", animator->GetSpeed(layer));
					ImGui::TableSetColumnIndex(3);
					ImGui::Text("%.2f", animator->GetLayerWeight(layer));
				}
				ImGui::EndTable();
			}
			if (isPreviewing) {
				ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(EditorStyle::Warning), "確かめ中：下のモーションだけで姿勢を作っています。");
			}

			// 確かめる：選んだ1体だけを、選んだモーションで動かす。ゲームのほかの物は止まったまま。
			ImGui::SeparatorText("確かめる（この1体だけ動かす）");
			const bool canPreview = IsGameStopped();
			if (!canPreview) {
				ImGui::TextDisabled("ゲームを止めている間だけ使えます。");
			}
			ImGui::BeginDisabled(!canPreview);
			// このモデルと同じフォルダから読み込んだモーションを、名前の順に並べる。
			const std::filesystem::path modelFolder = animator->GetModel()->GetFilePath().parent_path().filename();
			std::vector<ClipPointer> clips = Manager::AnimationManager::Instance().GetLoadedClips();
			clips.erase(std::remove_if(clips.begin(), clips.end(), [&](const ClipPointer& clip) {
				return clip->GetFilePath().parent_path().filename() != modelFolder;
			}), clips.end());
			std::sort(clips.begin(), clips.end(), [](const ClipPointer& left, const ClipPointer& right) {
				return left->GetFilePath().stem() < right->GetFilePath().stem();
			});
			const std::string currentName = isPreviewing ? getName(animator->GetPreviewClip()) : std::string("（モーションを選ぶ）");
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::BeginCombo("##previewClip", currentName.c_str())) {
				for (const ClipPointer& clip : clips) {
					const bool isCurrent = isPreviewing && clip == animator->GetPreviewClip();
					if (ImGui::Selectable(getName(clip).c_str(), isCurrent)) {
						// 選び直すと、今見えている姿勢から「モーションを混ぜる秒数」で混ざって始まる。
						animator->BeginPreview(clip);
						m_previewName = selected->GetName();
						m_isPreviewPlaying = true;
						NotifyValuesChanged(*selected);
					}
				}
				ImGui::EndCombo();
			}
			if (isPreviewing) {
				if (ImGui::Button(m_isPreviewPlaying ? "一時停止" : "再生", ImVec2(90.0f, 0.0f))) {
					m_isPreviewPlaying = !m_isPreviewPlaying;
				}
				ImGui::SameLine();
				if (ImGui::Button("終える", ImVec2(70.0f, 0.0f))) {
					EndMotionPreview();
				}
				ImGui::SameLine();
				ImGui::Checkbox("繰り返す", &m_isPreviewLooping);
			}
			// 「終える」を押した後は、もう確かめていない。
			if (isPreviewing && animator->IsPreviewing()) {
				const float duration = animator->GetPreviewClip() ? animator->GetPreviewClip()->GetDuration() : 0.0f;
				float time = animator->GetPreviewTime();
				ImGui::SetNextItemWidth(-FLT_MIN);
				if (ImGui::SliderFloat("##previewTime", &time, 0.0f, duration, "時間 %.2f 秒")) {
					// スライダーで決めた所で止めて、その姿勢を見る。
					animator->SetPreviewTime(time);
					m_isPreviewPlaying = false;
					NotifyValuesChanged(*selected);
				}
				ImGui::SetNextItemWidth(-FLT_MIN);
				ImGui::SliderFloat("##previewSpeed", &m_previewSpeed, 0.1f, 2.0f, "速さ %.2f 倍");
				if (m_isPreviewPlaying) {
					animator->AdvancePreview(ImGui::GetIO().DeltaTime * m_previewSpeed, m_isPreviewLooping);
					// 手に持つ物などを、新しい姿勢に合わせる。
					NotifyValuesChanged(*selected);
				}
			}
			ImGui::EndDisabled();
			ImGui::End();
		}

		// =====================================================================================
		// 描画設定
		// =====================================================================================
		namespace {
			//----------------------------------------------------------------------------
			//! 決まった値の中から1つ選ぶ（影の地図の大きさ・縁をならす数）。
			//! @detail 今の値が候補に無い時は、最初の候補を選んでいる表示にする。
			//! @tparam T 値の型
			//! @tparam N 候補の数
			//! @param [in]     label   ImGuiの項目の見出し
			//! @param [in,out] value   選んでいる値。選び直すと書き換える
			//! @param [in]     choices 候補の値
			//! @param [in]     names   候補の表示名（choicesと同じ並び）
			//! @retval true  選び直した
			//! @retval false 選び直していない
			//----------------------------------------------------------------------------
			template <typename T, std::size_t N>
			bool ChoiceCombo(const char* label, T& value, const T(&choices)[N], const char* const(&names)[N])
			{
				int current = 0;
				for (int index = 0; index < static_cast<int>(N); ++index) {
					if (choices[index] == value) {
						current = index;
					}
				}
				if (!ImGui::Combo(label, &current, names, static_cast<int>(N))) {
					return false;
				}
				value = choices[current];
				return true;
			}
		} // namespace

		//----------------------------------------------------------------------------
		//! 描画設定（質の段階と、項目ごとの値）を変える窓を描く。
		//! @detail 画面への出し方・窓の大きさ・段階・項目ごとの値を変え、設定ファイルへ保存・読み直しする。
		//! 下に、直前のフレームの描いた回数と省いた物の数を出す。
		//----------------------------------------------------------------------------
		void SceneEditor::DrawGraphicsSettings()
		{
			if (!m_showGraphics) {
				return;
			}
			ImGui::SetNextWindowSize(ImVec2(400.0f, 0.0f), ImGuiCond_FirstUseEver);
			if (!ImGui::Begin(GraphicsWindow, &m_showGraphics)) {
				ImGui::End();
				return;
			}
			GraphicsSettings& settings = GraphicsSettings::Instance();

			// 画面への出し方。描画の質の段階とは別（段階を変えても変わらない）。
			// 選ぶと、次のフレームの初めに切り替わる（Game の ApplyDisplayMode）。
			{
				static const DisplayMode modes[] = { DisplayMode::Windowed, DisplayMode::Borderless, DisplayMode::Fullscreen };
				static const char* const modeNames[] = {
					GraphicsSettings::GetDisplayModeLabel(DisplayMode::Windowed),
					GraphicsSettings::GetDisplayModeLabel(DisplayMode::Borderless),
					GraphicsSettings::GetDisplayModeLabel(DisplayMode::Fullscreen),
				};
				DisplayMode displayMode = settings.GetDisplayMode();
				ImGui::SetNextItemWidth(170.0f);
				if (ChoiceCombo("画面への出し方", displayMode, modes, modeNames)) {
					settings.SetDisplayMode(displayMode);
				}
				ImGui::SetItemTooltip("窓：枠のある窓（大きさを変えられる）。\n"
					"仮想フルスクリーン：枠の無い窓で画面全体を覆う（ほかのアプリへすぐ切り替えられる）。\n"
					"フルスクリーン：画面を独占する（切り替える時に一瞬暗くなる）。\n"
					"どれも画面の画素どおりに描く。残すには下の「保存」を押す。");

				// 窓の大きさ（クライアント領域の画素）。窓が乗っている画面の作業領域に入る大きさだけを並べる。
				// 窓でない時に選ぶと、次に窓へ戻した時にその大きさになる。
				struct WindowSizeChoice { std::uint32_t Width; std::uint32_t Height; };
				static constexpr WindowSizeChoice sizeCandidates[] = {
					{ 1280, 720 }, { 1440, 810 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3200, 1800 }, { 3840, 2160 },
				};
				std::uint32_t maxWidth = 0;
				std::uint32_t maxHeight = 0;
				const bool knowsMax = Application::GetMaxWindowedClientSize(maxWidth, maxHeight);
				std::vector<WindowSizeChoice> choices;
				choices.push_back({ 0, 0 });
				for (const WindowSizeChoice& candidate : sizeCandidates) {
					if (!knowsMax || (candidate.Width <= maxWidth && candidate.Height <= maxHeight)) {
						choices.push_back(candidate);
					}
				}
				// 今の値が一覧に無い（ほかの画面で選んだ大きさ・ファイルへ書いた大きさ）時も、選ばれている物として出す。
				const WindowSizeChoice current{ settings.GetWindowWidth(), settings.GetWindowHeight() };
				const auto isCurrent = [&current](const WindowSizeChoice& choice) {
					return choice.Width == current.Width && choice.Height == current.Height;
				};
				if (std::none_of(choices.begin(), choices.end(), isCurrent)) {
					choices.push_back(current);
				}
				const auto labelOf = [](const WindowSizeChoice& choice) {
					char label[64];
					if (choice.Width == 0) {
						std::snprintf(label, sizeof(label), "自動（1280×720 × 表示倍率）");
					}
					else {
						std::snprintf(label, sizeof(label), "%u × %u", choice.Width, choice.Height);
					}
					return std::string(label);
				};
				ImGui::SetNextItemWidth(170.0f);
				if (ImGui::BeginCombo("窓の大きさ", labelOf(current).c_str())) {
					for (const WindowSizeChoice& choice : choices) {
						const bool isSelected = isCurrent(choice);
						if (ImGui::Selectable(labelOf(choice).c_str(), isSelected)) {
							settings.SetWindowSize(choice.Width, choice.Height);
						}
						if (isSelected) {
							ImGui::SetItemDefaultFocus();
						}
					}
					ImGui::EndCombo();
				}
				ImGui::SetItemTooltip("窓の時に描く大きさ（画面の画素）。窓が乗っている画面に入る大きさだけを出す。\n"
					"窓の時はすぐその大きさで画面の真ん中へ置き直す。窓の縁をドラッグして変えた大きさは、ここには残らない。");
			}

			// 段階：選ぶと、その段階の値へ全部そろう。下の項目を1つでも変えると「個別」になる。
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted("段階");
			for (const GraphicsQuality quality : { GraphicsQuality::Low, GraphicsQuality::Standard, GraphicsQuality::High }) {
				ImGui::SameLine();
				if (ImGui::RadioButton(GraphicsSettings::GetQualityLabel(quality), settings.GetQuality() == quality)) {
					settings.SetQuality(quality);
				}
			}
			if (settings.GetQuality() == GraphicsQuality::Custom) {
				ImGui::SameLine();
				ImGui::TextDisabled("（個別）");
			}

			GraphicsSettingsData data = settings.Get();
			bool isChanged = false;
			ImGui::PushItemWidth(150.0f);

			ImGui::SeparatorText("平行光源の影");
			{
				static const std::uint32_t sizes[] = { 1024, 2048, 4096 };
				static const char* const sizeNames[] = { "1024", "2048", "4096" };
				isChanged |= ChoiceCombo("地図の一辺（画素）##directional", data.ShadowMapSize, sizes, sizeNames);
				static const int taps[] = { 1, 4, 9 };
				static const char* const tapNames[] = { "1か所（ならさない）", "4か所", "9か所" };
				isChanged |= ChoiceCombo("縁をならす数##directional", data.ShadowFilterTaps, taps, tapNames);
				isChanged |= ImGui::DragFloat("ならしを減らす距離", &data.ShadowFilterFadeDistance, 10.0f, 0.0f, 5000.0f, "%.0f");
				ImGui::SetItemTooltip("カメラからこれより遠い画素は、1か所だけ比べる。0なら減らさない。");
			}

			ImGui::SeparatorText("照明の影");
			{
				isChanged |= ImGui::Checkbox("照明が影を落とす", &data.LocalShadowsEnabled);
				ImGui::SetItemTooltip("切ると、照明の光が壁の向こうも照らす。");
				static const std::uint32_t sizes[] = { 256, 512, 1024 };
				static const char* const sizeNames[] = { "256", "512", "1024" };
				isChanged |= ChoiceCombo("地図の一辺（画素）##local", data.LocalShadowMapSize, sizes, sizeNames);
				static const int taps[] = { 1, 4 };
				static const char* const tapNames[] = { "1か所（ならさない）", "4か所" };
				isChanged |= ChoiceCombo("縁をならす数##local", data.LocalShadowFilterTaps, taps, tapNames);
				isChanged |= ImGui::DragFloat("人物の影を描き足す距離", &data.MovingShadowDistance, 10.0f, 0.0f, 5000.0f, "%.0f");
				ImGui::SetItemTooltip("カメラからこれより遠い照明には、人物の影を描き足さない。0なら制限なし。");
				isChanged |= ImGui::Checkbox("画面に映る照明だけ、人物の影を描き足す", &data.MovingShadowOnlyOnScreen);
			}

			ImGui::SeparatorText("物を省く");
			{
				isChanged |= ImGui::SliderFloat("描かない大きさ（画素）", &data.MinScreenPixels, 0.0f, 64.0f, "%.0f");
				ImGui::SetItemTooltip("画面上でこの画素数より小さくしか映らない物は描かない。0なら省かない。");
				isChanged |= ImGui::Checkbox("床に張り付いた薄い物にも影を落とさせる", &data.ThinObjectsCastShadow);
			}

			ImGui::SeparatorText("照明");
			isChanged |= ImGui::SliderInt("計算する明かりの上限", &data.MaxLocalLights, 1, 32);

			ImGui::SeparatorText("材質");
			{
				static const TextureQuality qualities[] = { TextureQuality::Low, TextureQuality::Medium, TextureQuality::High };
				static const char* const qualityNames[] = { "低", "中", "高" };
				isChanged |= ChoiceCombo("テクスチャの品質", data.Texture, qualities, qualityNames);
				ImGui::SetItemTooltip("中：一番細かい縮小画像の段を読まない（近くで見た模様が少しぼける）。\n"
					"低：それに加えて法線の画像を使わず、頂点の法線だけで光を計算する（面の細かな凹凸が消える）。");
			}
			{
				static const std::uint32_t levels[] = { 1, 2, 4, 8, 16 };
				static const char* const levelNames[] = { "1x（使わない）", "2x", "4x", "8x", "16x" };
				isChanged |= ChoiceCombo("異方性フィルタ", data.Anisotropy, levels, levelNames);
				ImGui::SetItemTooltip("斜めに見た床や壁の奥を、どこまでくっきり読むか。上げるほど奥まで模様が残る。\n"
					"重くなるのは、斜めに見ている所だけ。");
			}

			ImGui::SeparatorText("反射のプローブ（IBL）");
			{
				isChanged |= ImGui::Checkbox("周りを写した画像を使う", &data.ReflectionProbesEnabled);
				ImGui::SetItemTooltip("切ると、環境光と映り込みは上下2色だけになる。");
				static const std::uint32_t sizes[] = { 64, 128, 256 };
				static const char* const sizeNames[] = { "64", "128", "256" };
				isChanged |= ChoiceCombo("1面の一辺（画素）##probe", data.ReflectionProbeSize, sizes, sizeNames);
			}

			ImGui::SeparatorText("環境光の遮蔽（SSAO）");
			{
				isChanged |= ImGui::Checkbox("角・継ぎ目・物の根元の環境光を暗くする", &data.AmbientOcclusionEnabled);
				ImGui::SetItemTooltip("画面の奥行きから、囲まれていて環境光が届きにくい所を見つけて暗くする。\n"
					"切ると、深度の下描き（不透明な物をもう1回、深度だけ描く）もしない。濃さと半径は、平行光源のインスペクターで変える。");
				ImGui::BeginDisabled(!data.AmbientOcclusionEnabled);
				static const int sampleCounts[] = { 6, 8, 12, 16 };
				static const char* const sampleCountNames[] = { "6点", "8点", "12点", "16点" };
				isChanged |= ChoiceCombo("調べる点の数##occlusion", data.AmbientOcclusionSamples, sampleCounts, sampleCountNames);
				ImGui::EndDisabled();
				// 調整用の表示（設定ファイルには残らない）。
				bool isDebugView = AmbientOcclusionRenderer::IsDebugView();
				if (ImGui::Checkbox("遮蔽の値だけを描く（調整用）", &isDebugView)) {
					AmbientOcclusionRenderer::SetDebugView(isDebugView);
				}
				ImGui::SetItemTooltip("不透明な物を、光の計算の代わりに遮蔽の値で描く（白：遮られていない、暗い：遮られている）。\n"
					"濃さ・半径を決める時に使う。設定ファイルには残らない。");
			}

			ImGui::SeparatorText("光のにじみ（ブルーム）");
			isChanged |= ImGui::Checkbox("明るい照明・光る物の周りに光をにじませる", &data.BloomEnabled);
			ImGui::SetItemTooltip("明るい所だけを取り出して縮小を重ね、拡大しながら混ぜてぼかし、元の絵へ足す。\n"
				"強さ・にじみ始める明るさ・広がりは、カメラのインスペクターで変える。");

			ImGui::SeparatorText("色");
			isChanged |= ImGui::Checkbox("描く途中の画像を32ビットにする", &data.HdrCompactFormat);
			ImGui::SetItemTooltip("3Dを描く途中の、明るさを頭打ちにしない画像の形式。入ならR11G11B10（読み書きが半分）、切ならR16G16B16A16。");

			ImGui::SeparatorText("アンチエイリアス");
			{
				static const AntiAliasingMode modes[] = { AntiAliasingMode::Off, AntiAliasingMode::Fxaa, AntiAliasingMode::Msaa };
				static const char* const modeNames[] = { "なし", "FXAA", "MSAA" };
				isChanged |= ChoiceCombo("方式##antialiasing", data.AntiAliasing, modes, modeNames);
				ImGui::SetItemTooltip("FXAA：描き終えた画像の縁を見つけてぼかす（軽い。細かな模様も少しぼける）。\n"
					"MSAA：1画素を複数の点で描き、縁の画素だけ色を混ぜる（きれい。描く途中の画像のメモリが標本の数だけ増える）。");
				ImGui::BeginDisabled(data.AntiAliasing != AntiAliasingMode::Msaa);
				static const std::uint32_t samples[] = { 2, 4, 8 };
				static const char* const sampleNames[] = { "2x", "4x", "8x" };
				isChanged |= ChoiceCombo("標本の数##msaa", data.MsaaSamples, samples, sampleNames);
				ImGui::EndDisabled();
				// このPCが使えない数を選んだ時は、実際に描いている数を出す（今の設定で描いているフレームの値）。
				if (settings.Get().AntiAliasing == AntiAliasingMode::Msaa) {
					const std::uint32_t actual = Renderer::GetSceneSampleCount();
					if (actual != settings.Get().MsaaSamples) {
						ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f),
							actual > 1 ? "このPCでは %ux までなので、%ux で描いています。" : "このPCではMSAAを使えないので、MSAAなしで描いています。",
							actual, actual);
					}
				}
			}
			ImGui::PopItemWidth();

			if (isChanged) {
				settings.Set(data);
			}

			// 設定ファイル（遊ぶ人ごとの設定なので、素材のフォルダとは別）。
			ImGui::Separator();
			if (ImGui::Button("保存")) {
				SetStatus(settings.Save() ? std::string("描画設定を保存した: ") + GraphicsSettings::GetFilePath()
					: std::string("描画設定を保存できなかった: ") + GraphicsSettings::GetFilePath());
			}
			ImGui::SameLine();
			if (ImGui::Button("ファイルから読み直す")) {
				SetStatus(settings.Load() ? "描画設定を読み直した" : "描画設定のファイルが無い（「標準」のまま）");
			}
			ImGui::SameLine();
			ImGui::TextDisabled("%s", GraphicsSettings::GetFilePath());

			// 設定を変えた効果を、その場で確かめるための回数（直前のフレーム。エディタの窓へ描いた分も含む）。
			ImGui::SeparatorText("直前のフレーム");
			const FrameProfiler& profiler = FrameProfiler::Instance();
			ImGui::Text("描いた回数 %u（うち影の地図 %u）",
				profiler.GetLastCounter(FrameProfiler::Counter::DrawCalls),
				profiler.GetLastCounter(FrameProfiler::Counter::ShadowDrawCalls));
			ImGui::Text("省いた物：画面の外 %u ／ 小さすぎる %u",
				profiler.GetLastCounter(FrameProfiler::Counter::CulledOutOfView),
				profiler.GetLastCounter(FrameProfiler::Counter::CulledTooSmall));
			ImGui::End();
		}

		// =====================================================================================
		// コンソール
		// =====================================================================================
		//----------------------------------------------------------------------------
		//! コンソール（ログの一覧）の窓を描く。
		//! @detail 種類ごとの表示の切り替え・検索・同じログをまとめる表示ができる。
		//! 一番下を見ている間に新しいログが来たら、一番下へ付いていく。
		//----------------------------------------------------------------------------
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
