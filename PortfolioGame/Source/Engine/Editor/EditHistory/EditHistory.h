#pragma once

#include <cstddef>
#include <deque>
#include <string>
#include <vector>

#include "../../Reflection/JsonPropertyVisitor/JsonPropertyVisitor.h"

namespace Engine {
	namespace Editor {
		// エディタの1回の操作。どの物の値を、何から何へ変えたか。
		// 値は GameObject 単位で書き出したJSON（WriteObjectValues、全ての層）。元に戻す時は、BeforeとAfterで違う値だけを読み戻す
		// （ゲームが進んだ後に戻しても、操作と関係ない値＝進んだ位置などを巻き戻さない）。
		// 物はポインターではなく名前で覚える（Sceneを作り直しても同じ名前の物を引き直せる）。
		struct EditRecord {
			std::string ObjectName;
			std::string Label;		// メニューに出す操作名（「移動」「透明度の変更」など）
			Reflection::Json Before;
			Reflection::Json After;
			// 保存データを変えなかった操作か（プレイ中に動いた物の、その場だけの移動）。ゲームが進むと意味を失うので、その時に履歴から外す。
			bool IsTemporary = false;
		};

		// 元に戻す（Undo）・やり直す（Redo）の履歴。値を戻す処理は持たず、記録の出し入れだけを行う。
		class EditHistory {
		public:
			// 新しい操作を積む。やり直しの履歴は消え、上限を超えた古い操作は捨てる。
			void Push(EditRecord record);

			bool CanUndo() const noexcept { return !m_undo.empty(); }
			bool CanRedo() const noexcept { return !m_redo.empty(); }
			// 次に元に戻す・やり直す操作（無ければnullptr）。メニューに操作名を出すために使う。
			const EditRecord* PeekUndo() const noexcept { return m_undo.empty() ? nullptr : &m_undo.back(); }
			const EditRecord* PeekRedo() const noexcept { return m_redo.empty() ? nullptr : &m_redo.back(); }

			// 元に戻す操作を取り出し、やり直しの履歴へ移す。戻す値は返した記録のBefore。
			EditRecord Undo();
			// やり直す操作を取り出し、元に戻す履歴へ移す。戻す値は返した記録のAfter。
			EditRecord Redo();

			void Clear() noexcept;
			// その場だけの操作（IsTemporary）を、元に戻す・やり直すの両方の履歴から外す。
			void RemoveTemporary();
			// 消した物の操作を、両方の履歴から外す（後から同じ名前で足した別の物へ、古い操作を当てないように）。
			void RemoveObject(const std::string& objectName);

		private:
			static constexpr std::size_t MaximumRecords = 200;

			std::deque<EditRecord> m_undo;
			std::vector<EditRecord> m_redo;
		};
	} // namespace Editor
} // namespace Engine
