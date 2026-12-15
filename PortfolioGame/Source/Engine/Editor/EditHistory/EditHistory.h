//! @file EditHistory.h
//! @brief エディタの操作の記録（EditRecord）と、元に戻す・やり直すの履歴（EditHistory）

#pragma once

#include <cstddef>
#include <deque>
#include <string>
#include <vector>

#include "../../Reflection/JsonPropertyVisitor/JsonPropertyVisitor.h"

namespace Engine {
	namespace Editor {
		//! エディタの1回の操作。どの物の値を、何から何へ変えたか。
		//! @detail 値は GameObject 単位で書き出したJSON（WriteObjectValues、全ての層）。
		//! 元に戻す時は、BeforeとAfterで違う値だけを読み戻す
		//! （ゲームが進んだ後に戻しても、操作と関係ない値＝進んだ位置などを巻き戻さない）。
		//! 物はポインターではなく名前で覚える（Sceneを作り直しても同じ名前の物を引き直せる）。
		struct EditRecord {
			std::string ObjectName;	//!< 操作した物の名前
			std::string Label;		//!< メニューに出す操作名（「移動」「透明度の変更」など）
			Reflection::Json Before;	//!< 操作の前の値（GameObject単位のJSON）
			Reflection::Json After;		//!< 操作の後の値（GameObject単位のJSON）
			//! 保存データを変えなかった操作か（プレイ中に動いた物の、その場だけの移動）。
			//! @detail ゲームが進むと意味を失うので、その時に履歴から外す。
			bool IsTemporary = false;
		};

		//! 元に戻す（Undo）・やり直す（Redo）の履歴。
		//! @detail 値を戻す処理は持たず、記録の出し入れだけを行う。
		class EditHistory {
		public:
			//  新しい操作を積む。
			//! @param [in] record 積む操作
			void Push(EditRecord record);

			//! 元に戻せる操作があるかを返す。
			//! @retval true  元に戻せる操作がある
			//! @retval false 元に戻せる操作が無い
			bool CanUndo() const noexcept { return !m_undo.empty(); }
			//! やり直せる操作があるかを返す。
			//! @retval true  やり直せる操作がある
			//! @retval false やり直せる操作が無い
			bool CanRedo() const noexcept { return !m_redo.empty(); }
			//! 次に元に戻す操作を返す。
			//! @detail メニューに操作名を出すために使う。
			//! @return 次に元に戻す操作。無ければnullptr
			const EditRecord* PeekUndo() const noexcept { return m_undo.empty() ? nullptr : &m_undo.back(); }
			//! 次にやり直す操作を返す。
			//! @detail メニューに操作名を出すために使う。
			//! @return 次にやり直す操作。無ければnullptr
			const EditRecord* PeekRedo() const noexcept { return m_redo.empty() ? nullptr : &m_redo.back(); }

			//  元に戻す操作を取り出し、やり直しの履歴へ移す。
			//! @return 取り出した操作。戻す値はこの記録のBefore
			EditRecord Undo();
			//  やり直す操作を取り出し、元に戻す履歴へ移す。
			//! @return 取り出した操作。戻す値はこの記録のAfter
			EditRecord Redo();

			//  元に戻す・やり直すの両方の履歴を空にする。
			void Clear() noexcept;
			//  その場だけの操作（IsTemporary）を、元に戻す・やり直すの両方の履歴から外す。
			void RemoveTemporary();
			//  消した物の操作を、両方の履歴から外す。
			//! @param [in] objectName 消した物の名前
			void RemoveObject(const std::string& objectName);

		private:
			//! 元に戻す履歴に残す操作の数の上限。超えた古い操作は捨てる。
			static constexpr std::size_t MaximumRecords = 200;

			std::deque<EditRecord> m_undo;	//!< 元に戻す履歴（新しい物が後ろ）
			std::vector<EditRecord> m_redo;	//!< やり直しの履歴（新しい物が後ろ）
		};
	} // namespace Editor
} // namespace Engine
