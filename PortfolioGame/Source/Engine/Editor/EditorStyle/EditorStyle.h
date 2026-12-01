#pragma once

#include "../../../Library/Imgui/imgui.h"

namespace Engine {
	namespace Editor {
		// シーンエディタの見た目（Unityのダークテーマに合わせた配色と寸法）と、ImDrawListで描く小さなアイコン。
		// アイコンはフォントに頼らず線と面で描く（日本語フォントには記号の字形が無いことがあるため）。
		namespace EditorStyle {
			// 配色。Unityのダークテーマの値。
			inline constexpr ImU32 Background = IM_COL32(56, 56, 56, 255);		// 窓の地 #383838
			inline constexpr ImU32 Dark = IM_COL32(40, 40, 40, 255);			// タブ・タイトル・ツールバー #282828
			inline constexpr ImU32 Field = IM_COL32(42, 42, 42, 255);			// 入力欄 #2A2A2A
			inline constexpr ImU32 Border = IM_COL32(25, 25, 25, 255);			// 枠 #191919
			inline constexpr ImU32 Selection = IM_COL32(44, 93, 135, 255);		// 選択 #2C5D87
			inline constexpr ImU32 Text = IM_COL32(196, 196, 196, 255);		// 文字 #C4C4C4
			inline constexpr ImU32 TextDisabled = IM_COL32(128, 128, 128, 255);
			inline constexpr ImU32 Accent = IM_COL32(58, 121, 187, 255);		// 押している・有効なボタン
			inline constexpr ImU32 Warning = IM_COL32(255, 193, 7, 255);
			inline constexpr ImU32 Error = IM_COL32(255, 92, 92, 255);
			// 3D表示の外側（窓の大きさと縦横比が違う時の余白）の色。
			inline constexpr float ViewportBackground[4] = { 0.157f, 0.157f, 0.157f, 1.0f };

			// ImGuiの全体の配色と寸法をUnity風にする。DebugUI::Configure（ImGuiSystem::Initの中）から一度だけ呼ぶ。
			void Apply(ImGuiStyle& style);

			// アイコンの種類。
			enum class Icon {
				Hand,		// 手のツール（視点の移動）
				Move,		// 移動
				Rotate,		// 回転
				Scale,		// 拡縮
				Play,		// 再生
				Pause,		// 止める
				Step,		// コマ送り
				Advance,	// エディタを出したまま進める
				Restart,	// 最初の配置へ戻す
				Gizmo,		// ギズモの表示
				Scene,		// シーン（ヒエラルキーの根）
				Folder,		// 種類のまとまり
				Cube,		// 物
				Camera,		// カメラを持つ物
				Light,		// 光源を持つ物
				Script,		// ゲームの処理のComponent
				Info,		// ログ
				Warning,
				Error,
			};

			// minからmaxの四角の中へアイコンを描く。
			void DrawIcon(ImDrawList* drawList, Icon icon, const ImVec2& min, const ImVec2& max, ImU32 color);

			// アイコンだけのボタン。selectedなら押している色で描く。押した時にtrue。tooltipはマウスを乗せた時の説明。
			bool IconButton(const char* id, Icon icon, bool selected, const char* tooltip, float size = 26.0f);
		} // namespace EditorStyle
	} // namespace Editor
} // namespace Engine
