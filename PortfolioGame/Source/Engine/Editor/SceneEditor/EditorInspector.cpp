//! @file EditorInspector.cpp
//! @brief シーンエディタのインスペクターの実装
//! @detail Component::Reflect の値を、Unityと同じ「左に名前、右に値」の2列で描く。

#include "SceneEditor.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "../EditorStyle/EditorStyle.h"
#include "../../Component/CameraController/CameraController.h"
#include "../../Component/DirectionalLight/DirectionalLight.h"
#include "../../GameObject/GameObject.h"
#include "../../../Library/ImGuizmo/ImGuizmo.h"

namespace Engine {
	namespace Editor {
		// 値の受け渡し（PropertyVisitor・Json など）は、エディタ用ではなく Engine::Reflection にある。
		using namespace Reflection;

		namespace {
			//! インスペクターの窓の名前（EditorPanels.cppと同じ）。
			constexpr const char* InspectorWindow = "インスペクター###Inspector";
			//! 行の先頭に置く、アイコンのための空き（全角の空白1つと半角の空白2つ）。
			constexpr const char* IconSpace = "\xE3\x80\x80  ";
			//! 名前の列の幅の割合（残りが値の列）。
			constexpr float LabelColumnRatio = 0.42f;

			//! 回転を度で編集している間の入力値。
			//! @detail クォータニオンへ直して読み戻すと角度が飛ぶことがあるので、
			//! 触っている間は入力した度をそのまま表示し続ける。
			struct RotationEdit {
				ImGuiID Id = 0;							//!< 編集している欄のID。0なら編集していない
				Vector3 EulerDegrees = Vector3::Zero;	//!< 入力したX・Y・Z軸の角度（度）
			};
			RotationEdit s_rotationEdit;	//!< 今、回転を度で編集している欄と、その入力値

			//----------------------------------------------------------------------------
			//! クォータニオンを、X・Y・Z軸の角度（度）へ変える。
			//! @detail Transform::GetEulerAnglesと同じ並びと式。
			//! @param [in] rotation 回転
			//! @return X・Y・Z軸それぞれの回転角（度）
			//----------------------------------------------------------------------------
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

			//! 数値の欄（スライダーの右に置く、キーボードで打てる欄）の幅。
			constexpr float NumberFieldWidth = 68.0f;
			//! 値の列が狭い時の、数値の欄の幅の上限（値の列の幅に対する割合。45%）。
			constexpr float NumberFieldMaxRatio = 0.45f;

			//----------------------------------------------------------------------------
			//! 範囲のある数値：左にスライダー、右に数値の欄（Unityの範囲付きの値と同じ並び）を置く。
			//! @detail 数値の欄はクリックするとキーボードで打て（Enterで確定、Escでやめる）、左右へドラッグすると値が動く。
			//! 打った値も範囲の中へ収める（範囲は、0除算や止まりが起きない値に決めてあるため）。
			//! @param [in,out] value   値
			//! @param [in]     minimum 範囲の下限
			//! @param [in]     maximum 範囲の上限
			//! @param [in]     format  数値の欄の書式（printfの形）
			//! @retval true  値を変えた
			//! @retval false 値を変えていない
			//----------------------------------------------------------------------------
			bool DrawSliderWithField(float& value, float minimum, float maximum, const char* format)
			{
				const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
				const float available = ImGui::GetContentRegionAvail().x;
				const float fieldWidth = (std::min)(NumberFieldWidth, available * NumberFieldMaxRatio);
				ImGui::SetNextItemWidth((std::max)(available - fieldWidth - spacing, 16.0f));
				// 値は右の欄に出すので、スライダーの中には書かない。
				bool changed = ImGui::SliderFloat("##value", &value, minimum, maximum, "", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput);
				ImGui::SameLine(0.0f, spacing);
				ImGui::SetNextItemWidth(fieldWidth);
				changed |= ImGui::DragFloat("##field", &value, (maximum - minimum) / 300.0f, minimum, maximum, format, ImGuiSliderFlags_AlwaysClamp);
				return changed;
			}

			//----------------------------------------------------------------------------
			//! 範囲のある整数：左にスライダー、右に数値の欄を置く。
			//! @detail 並びと操作は、小数の物と同じ。
			//! @param [in,out] value   値
			//! @param [in]     minimum 範囲の下限
			//! @param [in]     maximum 範囲の上限
			//! @retval true  値を変えた
			//! @retval false 値を変えていない
			//----------------------------------------------------------------------------
			bool DrawSliderWithField(int& value, int minimum, int maximum)
			{
				const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
				const float available = ImGui::GetContentRegionAvail().x;
				const float fieldWidth = (std::min)(NumberFieldWidth, available * NumberFieldMaxRatio);
				ImGui::SetNextItemWidth((std::max)(available - fieldWidth - spacing, 16.0f));
				bool changed = ImGui::SliderInt("##value", &value, minimum, maximum, "", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput);
				ImGui::SameLine(0.0f, spacing);
				ImGui::SetNextItemWidth(fieldWidth);
				changed |= ImGui::DragInt("##field", &value, 0.1f, minimum, maximum, "%d", ImGuiSliderFlags_AlwaysClamp);
				return changed;
			}

			//----------------------------------------------------------------------------
			//! X・Y・Zの小さな見出しの付いた、3つの数値の欄（Unityと同じ並び）を置く。
			//! @detail 欄はクリックするとキーボードで打て、左右へドラッグすると値が動く。
			//! @param [in,out] values    3つの値（X・Y・Zの順に並んだ小数）
			//! @param [in]     speed     ドラッグで動く速さ
			//! @param [in]     minimum   範囲の下限。maximumと同じなら範囲なし
			//! @param [in]     maximum   範囲の上限。minimumと同じなら範囲なし
			//! @param [in]     format    欄の書式（printfの形）
			//! @param [in]     available 3欄に使える幅。負なら残りの幅全部
			//! @retval true  値を変えた
			//! @retval false 値を変えていない
			//----------------------------------------------------------------------------
			bool DrawVector3(float* values, float speed, float minimum, float maximum, const char* format, float available = -1.0f)
			{
				static constexpr const char* Axes[3] = { "X", "Y", "Z" };
				const ImGuiStyle& style = ImGui::GetStyle();
				if (available < 0.0f) {
					available = ImGui::GetContentRegionAvail().x;
				}
				const float labelWidth = ImGui::CalcTextSize("X").x + 3.0f;
				const float spacing = style.ItemInnerSpacing.x;
				const float fieldWidth = (std::max)(24.0f, (available - labelWidth * 3.0f - spacing * 2.0f) / 3.0f);
				bool changed = false;
				for (int axis = 0; axis < 3; ++axis) {
					if (axis > 0) {
						ImGui::SameLine(0.0f, spacing);
					}
					ImGui::AlignTextToFramePadding();
					ImGui::TextUnformatted(Axes[axis]);
					ImGui::SameLine(0.0f, 3.0f);
					ImGui::SetNextItemWidth(fieldWidth);
					ImGui::PushID(axis);
					changed |= ImGui::DragFloat("##value", &values[axis], speed, minimum, maximum, format,
						minimum != maximum ? ImGuiSliderFlags_AlwaysClamp : ImGuiSliderFlags_None);
					ImGui::PopID();
				}
				return changed;
			}

			//----------------------------------------------------------------------------
			//! Componentの見出しのアイコンを選ぶ。
			//! @param [in] typeName Componentの型名
			//! @return Transformは移動、型名にCameraを含む物はカメラ、DirectionalLightは光源、
			//! 型名にColliderを含む物とModelRendererは物、ほかは処理のアイコン
			//----------------------------------------------------------------------------
			EditorStyle::Icon GetComponentIcon(std::string_view typeName)
			{
				if (typeName == "Transform") {
					return EditorStyle::Icon::Move;
				}
				if (typeName.find("Camera") != std::string_view::npos) {
					return EditorStyle::Icon::Camera;
				}
				if (typeName == "DirectionalLight") {
					return EditorStyle::Icon::Light;
				}
				if (typeName.find("Collider") != std::string_view::npos || typeName == "ModelRenderer") {
					return EditorStyle::Icon::Cube;
				}
				return EditorStyle::Icon::Script;
			}

			//! Component::Reflectの値を、表の行として描くVisitor。
			//! @detail 編集できない層の値は、灰色で表示だけする。
			class InspectorVisitor final : public PropertyVisitor {
			public:
				//----------------------------------------------------------------------------
				//! 層ごとに編集できるかと、選んでいる地点の番号の置き場所を受け取って作る。
				//! @param [in]     canEditKind     種類ごとの調整値を編集できるか
				//! @param [in]     canEditInstance 1体ごとの値を編集できるか
				//! @param [in,out] selectedPoint   選んでいる地点の番号。地点を足す・消す・選ぶと書き換える。nullptrでもよい
				//----------------------------------------------------------------------------
				InspectorVisitor(bool canEditKind, bool canEditInstance, int* selectedPoint) noexcept
					: m_canEditKind(canEditKind),
					m_canEditInstance(canEditInstance),
					m_selectedPoint(selectedPoint)
				{
				}

				//! 種類ごとの調整値を変えたかを返す。
				//! @retval true  変えた
				//! @retval false 変えていない
				bool HasKindChange() const noexcept { return m_hasKindChange; }
				//! 1体ごとの値を変えたかを返す。
				//! @retval true  変えた
				//! @retval false 変えていない
				bool HasInstanceChange() const noexcept { return m_hasInstanceChange; }
				//! 確かめるためだけの値（PreviewFloat）を動かしたかを返す。
				//! @retval true  動かした
				//! @retval false 動かしていない
				bool HasPreviewChange() const noexcept { return m_hasPreviewChange; }
				//! 最初に変えた値の表示名を返す。
				//! @return 表示名。何も変えていなければ空
				const std::string& GetChangedLabel() const noexcept { return m_changedLabel; }

				//----------------------------------------------------------------------------
				//! 小数の値の行を描く。
				//! @detail 範囲があればスライダーと数値の欄、無ければ数値の欄だけ。
				//----------------------------------------------------------------------------
				bool Float(const char* key, const char* label, float& value, const FloatRange& range) override
				{
					BeginRow(key, label);
					bool changed = false;
					if (range.Min != range.Max) {
						changed = DrawSliderWithField(value, range.Min, range.Max, range.Format);
					}
					else {
						// 範囲の無い値は、数値の欄だけ（クリックで打つ、ドラッグで動かす）。
						ImGui::SetNextItemWidth(-FLT_MIN);
						changed = ImGui::DragFloat("##value", &value, range.DragSpeed, 0.0f, 0.0f, range.Format);
					}
					return EndRow(changed, label);
				}

				//----------------------------------------------------------------------------
				//! 角度の行を描く。値はラジアンで持ち、度で表示・編集する。
				//----------------------------------------------------------------------------
				bool Angle(const char* key, const char* label, float& radians, float minDegrees, float maxDegrees) override
				{
					BeginRow(key, label);
					float degrees = DirectX::XMConvertToDegrees(radians);
					const bool changed = DrawSliderWithField(degrees, minDegrees, maxDegrees, "%.2f°");
					if (changed) {
						radians = DirectX::XMConvertToRadians(degrees);
					}
					return EndRow(changed, label);
				}

				//----------------------------------------------------------------------------
				//! 整数の行を、スライダーと数値の欄で描く。
				//----------------------------------------------------------------------------
				bool Int(const char* key, const char* label, int& value, int minimum, int maximum) override
				{
					BeginRow(key, label);
					const bool changed = DrawSliderWithField(value, minimum, maximum);
					return EndRow(changed, label);
				}

				//----------------------------------------------------------------------------
				//! 真偽の行を、チェックボックスで描く。
				//----------------------------------------------------------------------------
				bool Bool(const char* key, const char* label, bool& value) override
				{
					BeginRow(key, label);
					const bool changed = ImGui::Checkbox("##value", &value);
					return EndRow(changed, label);
				}

				//----------------------------------------------------------------------------
				//! 3つの小数の行を、X・Y・Zの数値の欄で描く。
				//! @detail 範囲がある時は、範囲の300分の1をドラッグの速さにする。
				//----------------------------------------------------------------------------
				bool Vec3(const char* key, const char* label, Vector3& value, const FloatRange& range) override
				{
					BeginRow(key, label);
					const bool hasRange = range.Min != range.Max;
					const float speed = hasRange ? (range.Max - range.Min) / 300.0f : range.DragSpeed;
					const bool changed = DrawVector3(&value.x, speed, hasRange ? range.Min : 0.0f, hasRange ? range.Max : 0.0f, range.Format);
					return EndRow(changed, label);
				}

				//----------------------------------------------------------------------------
				//! 回転の行を、X・Y・Z軸の角度（度）の欄で描く。
				//! @detail 触っている間は、入力した度をそのまま表示し続ける（s_rotationEdit）。
				//----------------------------------------------------------------------------
				bool Rotation(const char* key, const char* label, Quaternion& value) override
				{
					BeginRow(key, label);
					const ImGuiID itemId = ImGui::GetID("##rotation");
					Vector3 euler = s_rotationEdit.Id == itemId ? s_rotationEdit.EulerDegrees : ToEulerDegrees(value);
					const bool changed = DrawVector3(&euler.x, 1.0f, 0.0f, 0.0f, "%.1f°");
					if (changed) {
						value = Quaternion::CreateFromYawPitchRoll(
							DirectX::XMConvertToRadians(euler.y),
							DirectX::XMConvertToRadians(euler.x),
							DirectX::XMConvertToRadians(euler.z));
						s_rotationEdit = { itemId, euler };
					}
					else if (s_rotationEdit.Id == itemId && !ImGui::IsAnyItemActive()) {
						// 触り終わったら、クォータニオンから求めた角度の表示へ戻す。
						s_rotationEdit = {};
					}
					return EndRow(changed, label);
				}

				//----------------------------------------------------------------------------
				//! 色の行を、横に長い色見本で描く。押すと色を選ぶ窓が開く。
				//----------------------------------------------------------------------------
				bool ColorValue(const char* key, const char* label, Color& value) override
				{
					BeginRow(key, label);
					// Unityと同じく、横に長い色見本。押すと色を選ぶ窓が開く。
					const ImVec4 swatch(value.x, value.y, value.z, 1.0f);
					if (ImGui::ColorButton("##swatch", swatch, ImGuiColorEditFlags_NoAlpha | ImGuiColorEditFlags_NoTooltip,
						ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight()))) {
						ImGui::OpenPopup("##picker");
					}
					bool changed = false;
					if (ImGui::BeginPopup("##picker")) {
						changed = ImGui::ColorPicker3("##color", &value.x, ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_DisplayRGB);
						ImGui::EndPopup();
					}
					return EndRow(changed, label);
				}

				//----------------------------------------------------------------------------
				//! 地点の並びを、見出しの行と地点ごとの行で描く。
				//! @detail 地点を足す・消す・選ぶと、選んでいる地点の番号も合わせる。地点は2つより少なくは消せない。
				//----------------------------------------------------------------------------
				bool WorldPoints(const char* key, const char* label, std::vector<Vector3>& value) override
				{
					// 1行目：見出しと地点の数、足すボタン。
					BeginRow(key, label);
					bool changed = false;
					ImGui::AlignTextToFramePadding();
					ImGui::Text("%d 地点", static_cast<int>(value.size()));
					ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - ImGui::GetFrameHeight() * 2.6f);
					if (ImGui::Button("＋ 足す")) {
						// 最後の地点の少し横へ足す。足した地点を選んで、すぐギズモで動かせるようにする。
						value.push_back(value.empty() ? Vector3::Zero : value.back() + Vector3(50.0f, 0.0f, 0.0f));
						changed = true;
						if (m_selectedPoint) {
							*m_selectedPoint = static_cast<int>(value.size()) - 1;
						}
					}
					// 地点ごとの行：左の丸でギズモで動かす地点を選び、右に座標と消すボタン。
					int removeIndex = -1;
					for (int index = 0; index < static_cast<int>(value.size()); ++index) {
						ImGui::PushID(index);
						ImGui::TableNextRow();
						ImGui::TableSetColumnIndex(0);
						ImGui::Indent();
						char pointLabel[32];
						std::snprintf(pointLabel, sizeof(pointLabel), "地点 %d", index + 1);
						if (m_selectedPoint && ImGui::RadioButton(pointLabel, *m_selectedPoint == index)) {
							*m_selectedPoint = index;
						}
						ImGui::Unindent();
						ImGui::TableSetColumnIndex(1);
						const bool canRemove = value.size() > 2;	// 巡回には2地点が要る
						const float removeWidth = canRemove ? ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x : 0.0f;
						changed |= DrawVector3(&value[static_cast<std::size_t>(index)].x, 1.0f, 0.0f, 0.0f, "%.1f",
							ImGui::GetContentRegionAvail().x - removeWidth);
						if (canRemove) {
							ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
							if (ImGui::Button("－", ImVec2(ImGui::GetFrameHeight(), 0.0f))) {
								removeIndex = index;
							}
							if (ImGui::IsItemHovered()) {
								ImGui::SetTooltip("この地点を消す");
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
					return EndRow(changed, label);
				}

				//----------------------------------------------------------------------------
				//! 確かめるためだけの値（保存しない値）の行を、スライダーと数値の欄で描く。
				//! @detail 動かしても「調整値を変えた」印は付けず、HasPreviewChangeだけで知らせる。
				//----------------------------------------------------------------------------
				bool PreviewFloat(const char* label, float& value, const FloatRange& range) override
				{
					// 保存しない値なので、キーは表示名で代用する（行の見分けにだけ使う）。
					BeginRow(label, label);
					bool changed = DrawSliderWithField(value, range.Min, range.Max, range.Format);
					// EndRowと違い、「調整値を変えた」印は付けない（保存の対象でも、元に戻すの対象でもない）。
					if (m_isRowDisabled) {
						ImGui::EndDisabled();
						changed = false;
					}
					ImGui::PopID();
					m_hasPreviewChange |= changed;
					return changed;
				}

				//----------------------------------------------------------------------------
				//! 表示だけの文字の行を、灰色で描く。
				//----------------------------------------------------------------------------
				void Text(const char* label, const std::string& value) override
				{
					ImGui::PushID(label);
					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::AlignTextToFramePadding();
					ImGui::TextDisabled("%s", label);
					ImGui::TableSetColumnIndex(1);
					ImGui::AlignTextToFramePadding();
					ImGui::PushTextWrapPos(0.0f);
					ImGui::TextDisabled("%s", value.c_str());
					ImGui::PopTextWrapPos();
					ImGui::PopID();
				}

				//----------------------------------------------------------------------------
				//! 折りたためる見出しの行を描く。
				//----------------------------------------------------------------------------
				bool BeginGroup(const char* label) override
				{
					// 折りたためる見出しの行。中の行は名前の列だけ字下げされる。
					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					return ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_SpanAllColumns);
				}

				//----------------------------------------------------------------------------
				//! 開いていた見出しの中を閉じる。
				//----------------------------------------------------------------------------
				void EndGroup() override
				{
					ImGui::TreePop();
				}

			private:
				//----------------------------------------------------------------------------
				//! 値の行を始め、左の列に名前を描いて、右の列へ移る。
				//! @detail 今の層を編集できない時は、行の値を使えない表示にする。
				//! @param [in] key   行の見分けに使うキー
				//! @param [in] label 表示名
				//----------------------------------------------------------------------------
				void BeginRow(const char* key, const char* label)
				{
					ImGui::PushID(key);
					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0);
					ImGui::AlignTextToFramePadding();
					ImGui::TextUnformatted(label);
					// 名前が列に収まらず切れている時は、マウスを乗せると全部出す。
					if (ImGui::IsItemHovered() && ImGui::GetItemRectSize().x > ImGui::GetColumnWidth()) {
						ImGui::SetTooltip("%s", label);
					}
					ImGui::TableSetColumnIndex(1);
					const bool canEdit = GetScope() == PropertyScope::Kind ? m_canEditKind : m_canEditInstance;
					m_isRowDisabled = !canEdit;
					if (m_isRowDisabled) {
						ImGui::BeginDisabled();
					}
				}

				//----------------------------------------------------------------------------
				//! 値の行を終え、値を変えていれば今の層の「変えた」印を付ける。
				//! @param [in] changed 行の値を変えたか
				//! @param [in] label   表示名。最初に変えた値なら、操作名に使うため覚える
				//! @retval true  値を変えた（編集できない行では、いつもfalse）
				//! @retval false 値を変えていない
				//----------------------------------------------------------------------------
				bool EndRow(bool changed, const char* label)
				{
					if (m_isRowDisabled) {
						ImGui::EndDisabled();
						changed = false;
					}
					ImGui::PopID();
					if (changed) {
						(GetScope() == PropertyScope::Kind ? m_hasKindChange : m_hasInstanceChange) = true;
						if (m_changedLabel.empty()) {
							m_changedLabel = label;
						}
					}
					return changed;
				}

				bool m_canEditKind = false;			//!< 種類ごとの調整値を編集できるか
				bool m_canEditInstance = false;		//!< 1体ごとの値を編集できるか
				int* m_selectedPoint = nullptr;		//!< 選んでいる地点の番号（SceneEditorが持つ）。nullptrなら選べない
				bool m_isRowDisabled = false;		//!< 今の行を使えない表示にしているか
				bool m_hasKindChange = false;		//!< 種類ごとの調整値を変えたか
				bool m_hasInstanceChange = false;	//!< 1体ごとの値を変えたか
				bool m_hasPreviewChange = false;	//!< 確かめるためだけの値を動かしたか
				std::string m_changedLabel;			//!< 最初に変えた値の表示名
			};
		}

		//----------------------------------------------------------------------------
		//! 「プレイ中に動いた物です」の注意書きを出すかを返す。
		//! @detail 編集の途中は比べ直さず、前の答え（m_isPlayDriftNoticeShown）を返す。
		//----------------------------------------------------------------------------
		bool SceneEditor::UpdatePlayDriftNotice(GameObject& selected)
		{
			// 選んだ物が変わった時と、編集していない時だけ比べ直す。値をドラッグしている間（マウスを押したまま部品を使っている）と、
			// 手を離してから保存データへ写すまで（m_hasPendingEdit）は、保存データの値が古いので、触り始める前の答えのまま。
			// 「部品が使われている」だけでは止めない：文字の欄（名前・検索）は、クリックした後、別の所を押すまで使われたままなので、
			// その間にF2（コマ送り）やF5（最初の配置へ）で物が動いても、注意書きが切り替わらなくなる。
			const bool isDragging = ImGui::IsAnyItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
			const bool isEditing = m_hasPendingEdit || isDragging || ImGuizmo::IsUsing();
			if (!isEditing || m_playDriftNoticeName != selected.GetName()) {
				m_isPlayDriftNoticeShown = m_host->HasPlayDrift(selected);
				m_playDriftNoticeName = selected.GetName();
			}
			return m_isPlayDriftNoticeShown;
		}

		//----------------------------------------------------------------------------
		//! インスペクター（選んだ物の名前・種類と、各ComponentのReflectの値）の窓を描く。
		//! @detail 値を変えたら、種類ごとの調整値を同じ種類の物へ写し、元に戻すための記録を付ける。
		//! 位置が他の値から決まる物のTransformは、最初の配置では表示だけにする。
		//----------------------------------------------------------------------------
		void SceneEditor::DrawInspector(GameObject* selected)
		{
			if (!m_showInspector) {
				return;
			}
			if (!ImGui::Begin(InspectorWindow, &m_showInspector)) {
				ImGui::End();
				return;
			}
			if (!selected) {
				ImGui::TextDisabled("ヒエラルキーかシーン窓で物を選ぶと、ここに値が出ます。");
				ImGui::End();
				return;
			}

			// 先頭：大きなアイコン、名前、種類（Unityの名前とTag・Layerの行の位置）。
			{
				const float iconSize = ImGui::GetFrameHeight() * 2.0f + ImGui::GetStyle().ItemSpacing.y;
				const ImVec2 position = ImGui::GetCursorScreenPos();
				EditorStyle::Icon icon = EditorStyle::Icon::Cube;
				if (selected->GetComponent<Component::CameraController>()) {
					icon = EditorStyle::Icon::Camera;
				}
				else if (selected->GetComponent<Component::DirectionalLight>()) {
					icon = EditorStyle::Icon::Light;
				}
				ImDrawList* drawList = ImGui::GetWindowDrawList();
				drawList->AddRectFilled(position, ImVec2(position.x + iconSize, position.y + iconSize), EditorStyle::Dark, 3.0f);
				EditorStyle::DrawIcon(drawList, icon, ImVec2(position.x + 6.0f, position.y + 6.0f),
					ImVec2(position.x + iconSize - 6.0f, position.y + iconSize - 6.0f), EditorStyle::Text);
				ImGui::Dummy(ImVec2(iconSize, iconSize));
				ImGui::SameLine();
				ImGui::BeginGroup();
				char name[128];
				std::snprintf(name, sizeof(name), "%s", selected->GetName().c_str());
				ImGui::SetNextItemWidth(-FLT_MIN);
				ImGui::InputText("##name", name, sizeof(name), ImGuiInputTextFlags_ReadOnly);
				ImGui::AlignTextToFramePadding();
				ImGui::TextDisabled("種類");
				ImGui::SameLine();
				ImGui::Text("%s", m_host->GetKindLabel(selected->GetKind()));
				if (selected->IsTransformDerived()) {
					ImGui::SameLine();
					ImGui::TextDisabled("（位置は他の値から決まる）");
				}
				ImGui::EndGroup();
			}
			if (!m_host->CanEdit()) {
				ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(EditorStyle::Warning), "読み取り専用のマップなので、変えても保存されません。");
			}
			else if (selected->IsTransformDerived() && m_hasProgressed) {
				// Enemy・カメラ：プレイの途中で止めた時だけ、その場で動かせる。
				ImGui::PushTextWrapPos(0.0f);
				ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(EditorStyle::Warning),
					"位置と向きは、止めている間だけその場で動かせます（保存されません）。");
				ImGui::PopTextWrapPos();
			}
			else if (UpdatePlayDriftNotice(*selected)) {
				ImGui::PushTextWrapPos(0.0f);
				ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(EditorStyle::Warning),
					"プレイ中に動いた物です。動いた値（位置など）の変更はこの場だけで、最初の配置には入りません。"
					"最初の配置を変えるには、F5で戻してから動かします。");
				ImGui::PopTextWrapPos();
			}
			ImGui::Spacing();

			const bool canEdit = m_host->CanEdit();
			bool hasKindChange = false;
			bool hasInstanceChange = false;
			std::string changedLabel;
			std::map<std::string, int> counts;
			for (const auto& component : selected->GetComponents()) {
				const char* typeName = component->GetTypeName();
				if (!typeName || component->IsEditorHidden()) {
					continue;
				}
				const int index = counts[typeName]++;
				char header[128];
				std::snprintf(header, sizeof(header), "%s%s###%s_%d", IconSpace, typeName, typeName, index);
				const bool isOpen = ImGui::CollapsingHeader(header, ImGuiTreeNodeFlags_DefaultOpen);
				{
					// 見出しの文字の前へ、Componentの種類のアイコンを描く。
					const ImVec2 rectMin = ImGui::GetItemRectMin();
					const ImVec2 rectMax = ImGui::GetItemRectMax();
					const float size = ImGui::GetFontSize() - 2.0f;
					const float x = rectMin.x + ImGui::GetTreeNodeToLabelSpacing() + 1.0f;
					const float y = (rectMin.y + rectMax.y - size) * 0.5f;
					EditorStyle::DrawIcon(ImGui::GetWindowDrawList(), GetComponentIcon(typeName),
						ImVec2(x, y), ImVec2(x + size, y + size), EditorStyle::Text);
				}
				if (!isOpen) {
					continue;
				}
				ImGui::PushID(header);
				// 他の値から決まるTransform（Enemy・カメラ）は、最初の配置では表示だけにする。
				// プレイの途中で止めた時は、その場で動かせる（保存データにTransformが無いので、保存はされない）。
				const bool isDerivedTransform =
					selected->IsTransformDerived() && std::string_view(typeName) == "Transform" && !m_hasProgressed;
				if (ImGui::BeginTable("##properties", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings)) {
					ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, LabelColumnRatio);
					ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 1.0f - LabelColumnRatio);
					InspectorVisitor visitor(canEdit, canEdit && !isDerivedTransform, &m_selectedPoint);
					component->Reflect(visitor);
					hasKindChange |= visitor.HasKindChange();
					hasInstanceChange |= visitor.HasInstanceChange();
					// 確かめるためだけの値を動かした時は、そのComponentへ知らせるだけ
					// （ゲームを止めている間も、すぐ画面へ出せるように）。
					if (visitor.HasPreviewChange()) {
						component->OnEditorValuesChanged();
					}
					if (changedLabel.empty()) {
						changedLabel = visitor.GetChangedLabel();
					}
					ImGui::EndTable();
				}
				ImGui::PopID();
				ImGui::Spacing();
			}
			ImGui::End();

			if (hasKindChange) {
				// 種類ごとの調整値は、同じ種類の全ての物で同じにする。
				PropagateKindValues(*selected);
			}
			if (hasKindChange || hasInstanceChange) {
				MarkEdited((changedLabel + "の変更").c_str());
			}
		}
	} // namespace Editor
} // namespace Engine
