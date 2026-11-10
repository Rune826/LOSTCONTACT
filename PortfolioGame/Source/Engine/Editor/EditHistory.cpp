#include "EditHistory.h"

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
	} // namespace Editor
} // namespace Engine
