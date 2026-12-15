//! @file EditHistory.cpp
//! @brief EditHistory（元に戻す・やり直すの履歴）の実装

#include "EditHistory.h"

#include <algorithm>
#include <utility>

namespace Engine {
	namespace Editor {
		//----------------------------------------------------------------------------
		//! 新しい操作を積む。
		//! @detail やり直しの履歴は消え、上限（MaximumRecords）を超えた古い操作は捨てる。
		//----------------------------------------------------------------------------
		void EditHistory::Push(EditRecord record)
		{
			m_redo.clear();
			m_undo.push_back(std::move(record));
			if (m_undo.size() > MaximumRecords) {
				m_undo.pop_front();
			}
		}

		//----------------------------------------------------------------------------
		//! 元に戻す操作を取り出し、やり直しの履歴へ移す。
		//! @detail 戻す値は返した記録のBefore。履歴が空の時は呼ばない（先にCanUndoで確かめる）。
		//----------------------------------------------------------------------------
		EditRecord EditHistory::Undo()
		{
			EditRecord record = std::move(m_undo.back());
			m_undo.pop_back();
			m_redo.push_back(record);
			return record;
		}

		//----------------------------------------------------------------------------
		//! やり直す操作を取り出し、元に戻す履歴へ移す。
		//! @detail 戻す値は返した記録のAfter。履歴が空の時は呼ばない（先にCanRedoで確かめる）。
		//----------------------------------------------------------------------------
		EditRecord EditHistory::Redo()
		{
			EditRecord record = std::move(m_redo.back());
			m_redo.pop_back();
			m_undo.push_back(record);
			return record;
		}

		//----------------------------------------------------------------------------
		//! 元に戻す・やり直すの両方の履歴を空にする。
		//----------------------------------------------------------------------------
		void EditHistory::Clear() noexcept
		{
			m_undo.clear();
			m_redo.clear();
		}

		//----------------------------------------------------------------------------
		//! その場だけの操作（IsTemporary）を、元に戻す・やり直すの両方の履歴から外す。
		//! @detail その場だけの操作は、ゲームが進むと意味を失うので、その時に呼ぶ。
		//----------------------------------------------------------------------------
		void EditHistory::RemoveTemporary()
		{
			const auto isTemporary = [](const EditRecord& record) { return record.IsTemporary; };
			m_undo.erase(std::remove_if(m_undo.begin(), m_undo.end(), isTemporary), m_undo.end());
			m_redo.erase(std::remove_if(m_redo.begin(), m_redo.end(), isTemporary), m_redo.end());
		}

		//----------------------------------------------------------------------------
		//! 消した物の操作を、両方の履歴から外す。
		//! @detail 後から同じ名前で足した別の物へ、古い操作を当てないようにする。
		//----------------------------------------------------------------------------
		void EditHistory::RemoveObject(const std::string& objectName)
		{
			const auto isTarget = [&](const EditRecord& record) { return record.ObjectName == objectName; };
			m_undo.erase(std::remove_if(m_undo.begin(), m_undo.end(), isTarget), m_undo.end());
			m_redo.erase(std::remove_if(m_redo.begin(), m_redo.end(), isTarget), m_redo.end());
		}
	} // namespace Editor
} // namespace Engine
