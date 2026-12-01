#include "EditHistory.h"

#include <algorithm>
#include <utility>

namespace Engine {
	namespace Editor {
		void EditHistory::Push(EditRecord record)
		{
			m_redo.clear();
			m_undo.push_back(std::move(record));
			if (m_undo.size() > MaximumRecords) {
				m_undo.pop_front();
			}
		}

		EditRecord EditHistory::Undo()
		{
			EditRecord record = std::move(m_undo.back());
			m_undo.pop_back();
			m_redo.push_back(record);
			return record;
		}

		EditRecord EditHistory::Redo()
		{
			EditRecord record = std::move(m_redo.back());
			m_redo.pop_back();
			m_undo.push_back(record);
			return record;
		}

		void EditHistory::Clear() noexcept
		{
			m_undo.clear();
			m_redo.clear();
		}

		void EditHistory::RemoveTemporary()
		{
			const auto isTemporary = [](const EditRecord& record) { return record.IsTemporary; };
			m_undo.erase(std::remove_if(m_undo.begin(), m_undo.end(), isTemporary), m_undo.end());
			m_redo.erase(std::remove_if(m_redo.begin(), m_redo.end(), isTemporary), m_redo.end());
		}

		void EditHistory::RemoveObject(const std::string& objectName)
		{
			const auto isTarget = [&](const EditRecord& record) { return record.ObjectName == objectName; };
			m_undo.erase(std::remove_if(m_undo.begin(), m_undo.end(), isTarget), m_undo.end());
			m_redo.erase(std::remove_if(m_redo.begin(), m_redo.end(), isTarget), m_redo.end());
		}
	} // namespace Editor
} // namespace Engine
