//! @file DebugUI.cpp
//! @brief DebugUIの実装

#include "DebugUI.h"

#ifdef _DEBUG
#include "../../Editor/EditorStyle/EditorStyle.h"
#include "../../Editor/SceneEditor/SceneEditor.h"
#endif

namespace Engine {
	//----------------------------------------------------------------------------
	//! ImGuiの窓の操作の設定と配色を決める。
	//! @detail ImGuiSystem::Initから一度だけ呼ぶ。
	//----------------------------------------------------------------------------
	void DebugUI::Configure(ImGuiIO& io, ImGuiStyle& style)
	{
#ifdef _DEBUG
		// シーンエディタの窓をドッキングでき、窓はタイトルバー（タブ）でだけ動かす（シーン窓の中のドラッグで窓が動かないように）。
		io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
		io.ConfigWindowsMoveFromTitleBarOnly = true;
		// 数値の欄（DragFloatなど）は、クリックして離すだけでキーボードで打てるようにする（ドラッグすれば値が動く）。
		// シーンエディタのインスペクターで、値を直接打ち込むため。
		io.ConfigDragClickToInputText = true;
		// エディタはUnityのダークテーマに合わせた配色と寸法にする。
		Editor::EditorStyle::Apply(style);
#else
		(void)io;
		// Imguiのスタイルを設定（ダークテーマ）
		ImGui::StyleColorsDark(&style);
#endif
	}

	//----------------------------------------------------------------------------
	//! シーンエディタを出しているかを返す。
	//----------------------------------------------------------------------------
	bool DebugUI::IsEditing() noexcept
	{
#ifdef _DEBUG
		return Editor::SceneEditor::Instance().IsEditorOpen();
#else
		return false;
#endif
	}

	//----------------------------------------------------------------------------
	//! デバッグ表示を描く。
	//! @detail ImGuiのフレームの中で、ゲームUIの後に呼ぶ。
	//----------------------------------------------------------------------------
	void DebugUI::Draw()
	{
#ifdef _DEBUG
		// シーンエディタ（F1で出し入れする。メニュー・ツールバー・ドッキングした窓・ギズモ）。
		Editor::SceneEditor::Instance().Draw();
#endif
	}
} // namespace Engine
