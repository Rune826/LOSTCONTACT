#include "NavigationManager.h"

#include <cstdio>
#include <string>

#include "../../../Engine/Editor/Gizmos.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../Prefab/PrefabSettings.h"

namespace Game {
	namespace Manager {
		namespace {
			// メッシュの縁を描く色と、床から浮かせる高さ（床と重なって見えなくならないよう）。
			constexpr ImU32 PolygonEdgeColor = IM_COL32(80, 220, 160, 110);
			constexpr float GizmoLift = 1.0f;
		}

		NavigationManager::NavigationManager()
		{
			// 警備兵の体（主人公と同じ大きさ）に合わせる。
			m_settings.AgentRadius = Prefab::PlayerRadius;
			m_settings.AgentHeight = Prefab::PlayerHeight;
		}

		void NavigationManager::Build()
		{
			m_signature = Engine::Navigation::NavMeshBuilder::ComputeSourceSignature(m_settings);
			m_hasMesh = Engine::Navigation::NavMeshBuilder::Build(m_settings, m_mesh, &m_stats);
			++m_buildCount;
			char text[256];
			std::snprintf(text, sizeof(text),
				"経路探索のメッシュを組み立てました：長方形 %zu・出入口 %zu・マス %d×%d（通れる %zu / 床 %zu）・障害物 %zu・%.2f ms",
				m_stats.PolygonCount, m_stats.PortalCount, m_stats.Width, m_stats.Depth,
				m_stats.WalkableCellCount, m_stats.FloorCellCount, m_stats.ObstacleCount, m_stats.Milliseconds);
			Engine::LogInfo(std::string(text));
		}

		bool NavigationManager::RebuildIfChanged()
		{
			if (!m_hasMesh) {
				return false;
			}
			if (Engine::Navigation::NavMeshBuilder::ComputeSourceSignature(m_settings) == m_signature) {
				return false;
			}
			Build();
			return true;
		}

		void NavigationManager::Clear() noexcept
		{
			m_mesh.Clear();
			m_stats = {};
			m_signature = 0;
			m_hasMesh = false;
		}

		bool NavigationManager::FindPath(
			const Engine::Vector3& from, const Engine::Vector3& to, std::vector<Engine::Vector3>& outPoints) const
		{
			if (!HasMesh()) {
				outPoints.clear();
				return false;
			}
			return m_mesh.FindPath(from, to, outPoints);
		}

		void NavigationManager::DrawGizmos() const
		{
			if (!HasMesh() || !Engine::Editor::Gizmos::IsDrawing()) {
				return;
			}
			// 長方形ごとに4辺を描く。隣り合う長方形の共有する辺は2回描かれるが、同じ線に重なるだけ。
			const float height = m_mesh.GetHeight() + GizmoLift;
			for (const Engine::Navigation::NavMesh::Polygon& polygon : m_mesh.GetPolygons()) {
				Engine::Vector2 minimum;
				Engine::Vector2 maximum;
				m_mesh.GetPolygonRect(polygon, minimum, maximum);
				const Engine::Vector3 a(minimum.x, height, minimum.y);
				const Engine::Vector3 b(maximum.x, height, minimum.y);
				const Engine::Vector3 c(maximum.x, height, maximum.y);
				const Engine::Vector3 d(minimum.x, height, maximum.y);
				Engine::Editor::Gizmos::Line(a, b, PolygonEdgeColor);
				Engine::Editor::Gizmos::Line(b, c, PolygonEdgeColor);
				Engine::Editor::Gizmos::Line(c, d, PolygonEdgeColor);
				Engine::Editor::Gizmos::Line(d, a, PolygonEdgeColor);
			}
		}
	} // namespace Manager
} // namespace Game
