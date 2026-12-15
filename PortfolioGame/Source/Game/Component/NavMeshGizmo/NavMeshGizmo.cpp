//! @file NavMeshGizmo.cpp
//! @brief NavMeshGizmoコンポーネントの実装

#include "NavMeshGizmo.h"

#include "../../Manager/NavigationManager/NavigationManager.h"
#include "../../../Engine/Editor/Gizmos/Gizmos.h"

namespace Game {
	namespace Component {
		//----------------------------------------------------------------------------
		//! ギズモの選択で「経路探索のメッシュ」が入っている時だけ、NavigationManagerにメッシュを描かせる。
		//----------------------------------------------------------------------------
		void NavMeshGizmo::OnDrawGizmos()
		{
			if (Engine::Editor::Gizmos::IsNavMeshShown()) {
				Game::Manager::NavigationManager::Instance().DrawGizmos();
			}
		}
	} // namespace Component
} // namespace Game
