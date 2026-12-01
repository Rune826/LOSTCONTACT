#include "NavMeshGizmo.h"

#include "../../Manager/NavigationManager/NavigationManager.h"
#include "../../../Engine/Editor/Gizmos/Gizmos.h"

namespace Game {
	namespace Component {
		void NavMeshGizmo::OnDrawGizmos()
		{
			if (Engine::Editor::Gizmos::IsNavMeshShown()) {
				Game::Manager::NavigationManager::Instance().DrawGizmos();
			}
		}
	} // namespace Component
} // namespace Game
