//! @file NavigationManager.cpp
//! @brief NavigationManagerの実装

#include "NavigationManager.h"

#include <cstdio>
#include <string>

#include "../../../Engine/Editor/Gizmos/Gizmos.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../Prefab/PrefabSettings.h"

namespace Game {
	namespace Manager {
		namespace {
			constexpr ImU32 PolygonEdgeColor = IM_COL32(80, 220, 160, 110);	//!< メッシュの縁を描く色
			//! ギズモを床から浮かせる高さ（床と重なって見えなくならないよう）。
			constexpr float GizmoLift = 1.0f;
			constexpr ImU32 DoorwayColor = IM_COL32(255, 120, 220, 230);	//!< 出入口の線の色
			constexpr ImU32 RoomPointColor = IM_COL32(170, 140, 255, 200);	//!< 部屋の探す地点の色
			//! 出入口の線を、太く見えるよう2本に分けて描く時の、中心からのずらし幅。
			constexpr float DoorwayThickOffset = 2.0f;
			constexpr ImU32 LowCoverColor = IM_COL32(170, 230, 80, 220);	//!< 低い物陰の候補点の色（黄緑）
			constexpr ImU32 HighCoverColor = IM_COL32(80, 150, 255, 220);	//!< 高い物陰の候補点の色（青）
			constexpr ImU32 PeekColor = IM_COL32(80, 150, 255, 140);		//!< 高い物陰から身を出す点への線の色
			constexpr float CoverNormalLength = 18.0f;						//!< 物陰の守る向きの線の長さ
		}

		//----------------------------------------------------------------------------
		//! 歩く者の大きさをEnemyの体に合わせて作る。
		//----------------------------------------------------------------------------
		NavigationManager::NavigationManager()
		{
			// Enemyの体（Playerと同じ大きさ）に合わせる。
			m_settings.AgentRadius = Prefab::PlayerRadius;
			m_settings.AgentHeight = Prefab::PlayerHeight;
		}

		//----------------------------------------------------------------------------
		//! 今のシーンの動かない当たり判定から組み立てる。
		//! @detail 床が無ければ空のメッシュになる。出入口と部屋・物陰の候補点も一緒に作り、規模をログに出す。
		//----------------------------------------------------------------------------
		void NavigationManager::Build()
		{
			m_signature = Engine::Navigation::NavMeshBuilder::ComputeSourceSignature(m_settings);
			m_hasMesh = Engine::Navigation::NavMeshBuilder::Build(m_settings, m_mesh, &m_stats);
			++m_buildCount;
			m_regions.Build(m_mesh, m_regionSettings);
			m_coverPoints.Build(m_mesh, &m_regions, m_coverSettings);
			char text[320];
			std::snprintf(text, sizeof(text),
				"経路探索のメッシュを組み立てました：長方形 %zu・出入口 %zu・マス %d×%d（通れる %zu / 床 %zu）・障害物 %zu・%.2f ms。部屋 %zu・部屋の出入口 %zu・物陰の候補 %zu",
				m_stats.PolygonCount, m_stats.PortalCount, m_stats.Width, m_stats.Depth,
				m_stats.WalkableCellCount, m_stats.FloorCellCount, m_stats.ObstacleCount, m_stats.Milliseconds,
				m_regions.GetRooms().size(), m_regions.GetDoorways().size(), m_coverPoints.GetPoints().size());
			Engine::LogInfo(std::string(text));
		}

		//----------------------------------------------------------------------------
		//! 組み立てに使う当たり判定の置き方が、前に組み立てた時と違えば組み立て直す。
		//! @detail メッシュを持っていない時（Sceneが無い・終わった）は何もしない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! メッシュを捨てる（Sceneの終了時）。
		//! @detail 出入口と部屋・物陰の候補点・規模・しるしも捨てる。組み立てた回数は残す。
		//----------------------------------------------------------------------------
		void NavigationManager::Clear() noexcept
		{
			m_mesh.Clear();
			m_regions.Clear();
			m_coverPoints.Clear();
			m_stats = {};
			m_signature = 0;
			m_hasMesh = false;
		}

		//----------------------------------------------------------------------------
		//! 経路を引く（NavMesh::FindPath）。
		//----------------------------------------------------------------------------
		bool NavigationManager::FindPath(
			const Engine::Vector3& from, const Engine::Vector3& to, std::vector<Engine::Vector3>& outPoints) const
		{
			if (!HasMesh()) {
				outPoints.clear();
				return false;
			}
			return m_mesh.FindPath(from, to, outPoints);
		}

		//----------------------------------------------------------------------------
		//! メッシュと、出入口・部屋・物陰の候補点を、エディタのギズモとして床の上に描く。
		//! @detail メッシュの長方形の縁と、出入口の線・部屋の探す地点・物陰の候補点を描く。
		//! NavMeshGizmoのOnDrawGizmosから呼ぶ。メッシュが無い時と、ギズモを描いていない時は何もしない。
		//----------------------------------------------------------------------------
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
			// 部屋の出入口の線と、部屋ごとの探す地点。
			for (const Engine::Navigation::NavMeshRegions::Doorway& doorway : m_regions.GetDoorways()) {
				const Engine::Vector3 lift(0.0f, GizmoLift, 0.0f);
				const Engine::Vector3 side = doorway.Normal * DoorwayThickOffset;
				Engine::Editor::Gizmos::Line(doorway.Start + lift - side, doorway.End + lift - side, DoorwayColor);
				Engine::Editor::Gizmos::Line(doorway.Start + lift + side, doorway.End + lift + side, DoorwayColor);
			}
			for (const Engine::Navigation::NavMeshRegions::Room& room : m_regions.GetRooms()) {
				for (const Engine::Vector3& point : room.SearchPoints) {
					Engine::Editor::Gizmos::Marker(point + Engine::Vector3(0.0f, GizmoLift, 0.0f), RoomPointColor, 4.0f);
				}
			}
			// 物陰の候補点と、守る向き（障害物から離れる向き）。高い物陰は身を出す点へも線を引く。
			for (const Engine::Navigation::NavMeshCoverPoints::Point& point : m_coverPoints.GetPoints()) {
				const bool isLow = point.CoverKind == Engine::Navigation::NavMeshCoverPoints::Kind::Low;
				const ImU32 color = isLow ? LowCoverColor : HighCoverColor;
				const Engine::Vector3 base = point.Position + Engine::Vector3(0.0f, GizmoLift, 0.0f);
				Engine::Editor::Gizmos::Marker(base, color, 3.0f);
				Engine::Editor::Gizmos::Line(base, base + point.Normal * CoverNormalLength, color);
				for (const Engine::Vector3& peek : point.PeekPoints) {
					Engine::Editor::Gizmos::Line(base, peek + Engine::Vector3(0.0f, GizmoLift, 0.0f), PeekColor);
				}
			}
		}
	} // namespace Manager
} // namespace Game
