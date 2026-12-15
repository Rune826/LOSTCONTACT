//! @file NavMeshRegions.cpp
//! @brief NavMeshRegionsの実装（出入口の候補・まとめ・部屋の塗り分け・探す地点）

#include "NavMeshRegions.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>

#include "../NavMesh/NavMesh.h"

namespace Engine {
	namespace Navigation {
		namespace {
			//! 出入口の候補（1つの行か列の上の通り道）。
			//! @detail Axisが0なら、行（Z=Line）の上でXの Begin 以上 End 未満が通り道。1なら、列（X=Line）の上でZの同じ範囲。
			struct Candidate {
				int Axis = 0;	//!< 0：行の上でXに沿う。1：列の上でZに沿う
				int Line = 0;	//!< 行（Z）・列（X）の番号
				int Begin = 0;	//!< 通り道の始めのマス（含む）
				int End = 0;	//!< 通り道の終わりのマス（含まない）
			};

			//! 隣り合う行（列）の候補をまとめた物。
			struct Group {
				int Axis = 0;					//!< 候補の向き（Candidate::Axisと同じ）
				int LastLine = 0;				//!< 最後に加えた候補の行（列）の番号
				int Begin = 0;					//!< 最後に加えた候補の通り道の始め
				int End = 0;					//!< 最後に加えた候補の通り道の終わり
				std::vector<Candidate> Rows;	//!< まとめた候補（行・列の番号順）
			};

			//! まとめた候補の、出入口の線にする行と、その両側の部屋。
			struct DoorLine {
				Candidate Row;			//!< 出入口の線にする行（列）
				int RoomNegative = -1;	//!< 線の負の側の部屋の番号
				int RoomPositive = -1;	//!< 線の正の側の部屋の番号
			};

			//----------------------------------------------------------------------------
			//! 出入口の線のマスに印を付ける。
			//! @detail 部屋を塗る時に、出入口の線の向こうへ回り込まないよう、線のマスを塞ぐ。
			//! @param [in]     row   出入口の線にする行（列）
			//! @param [in]     width Xのマスの数
			//! @param [in,out] cells マスごとの印。線のマスを1にする
			//----------------------------------------------------------------------------
			void MarkDoorCells(const Candidate& row, int width, std::vector<char>& cells)
			{
				for (int u = row.Begin; u < row.End; ++u) {
					const int x = row.Axis == 0 ? u : row.Line;
					const int z = row.Axis == 0 ? row.Line : u;
					cells[static_cast<std::size_t>(z) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] = 1;
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 出入口と部屋をすべて消す。
		//----------------------------------------------------------------------------
		void NavMeshRegions::Clear() noexcept
		{
			m_width = 0;
			m_depth = 0;
			m_cellRooms.clear();
			m_doorCells.clear();
			m_doorways.clear();
			m_rooms.clear();
			m_candidateCount = 0;
		}

		//----------------------------------------------------------------------------
		//! meshのマス目から、出入口と部屋を見分け直す。
		//! @detail 手順（1）〜（4）はクラスの説明のとおりで、関数の中に番号を振ってある。meshが空なら、何も持たないまま戻る。
		//----------------------------------------------------------------------------
		void NavMeshRegions::Build(const NavMesh& mesh, const NavMeshRegionSettings& settings)
		{
			Clear();
			if (mesh.IsEmpty() || mesh.GetWidth() <= 0 || mesh.GetDepth() <= 0 || mesh.GetCellSize() <= 0.0f) {
				return;
			}
			m_originX = mesh.GetOriginX();
			m_originZ = mesh.GetOriginZ();
			m_cellSize = mesh.GetCellSize();
			m_height = mesh.GetHeight();
			m_width = mesh.GetWidth();
			m_depth = mesh.GetDepth();
			const std::size_t cellCount = static_cast<std::size_t>(m_width) * static_cast<std::size_t>(m_depth);

			// 向き（0：行の上でXに沿う、1：列の上でZに沿う）ごとに、u（沿う向き）とv（行・列の番号）でマスを見る。
			const auto isWalkable = [&](int axis, int u, int v) {
				return axis == 0 ? mesh.IsCellWalkable(u, v) : mesh.IsCellWalkable(v, u);
			};
			const auto lengthOf = [&](int axis) { return axis == 0 ? m_width : m_depth; };
			const auto linesOf = [&](int axis) { return axis == 0 ? m_depth : m_width; };
			// (u, v)を含む通り道の長さ（マスの数）。通れなければ0。
			const auto runLengthAt = [&](int axis, int u, int v) {
				if (!isWalkable(axis, u, v)) {
					return 0;
				}
				int begin = u;
				int end = u + 1;
				while (begin > 0 && isWalkable(axis, begin - 1, v)) {
					--begin;
				}
				while (end < lengthOf(axis) && isWalkable(axis, end, v)) {
					++end;
				}
				return end - begin;
			};
			const int maxWidthCells = static_cast<int>(std::floor(settings.DoorMaxWidth / m_cellSize));
			const int probeCells = (std::max)(1, static_cast<int>(std::lround(settings.ProbeOffset / m_cellSize)));
			const int widenCells = static_cast<int>(std::ceil(settings.WidenMin / m_cellSize));
			const int wallCells = (std::max)(1, static_cast<int>(std::ceil(settings.WallMinLength / m_cellSize)));
			// uから一歩ずつstepの向きへ、塞がったマスが壁のように続くか（決めた数だけ続くか、マス目の外へ出ればtrue）。
			const auto isWallBeside = [&](int axis, int u, int step, int v) {
				for (int count = 0; count < wallCells; ++count, u += step) {
					if (u < 0 || u >= lengthOf(axis)) {
						return true;
					}
					if (isWalkable(axis, u, v)) {
						return false;
					}
				}
				return true;
			};

			// 1. 出入口の候補。
			std::vector<Candidate> candidates;
			for (int axis = 0; axis < 2; ++axis) {
				for (int v = 0; v < linesOf(axis); ++v) {
					int u = 0;
					while (u < lengthOf(axis)) {
						if (!isWalkable(axis, u, v)) {
							++u;
							continue;
						}
						const int begin = u;
						while (u < lengthOf(axis) && isWalkable(axis, u, v)) {
							++u;
						}
						const int end = u;
						const int length = end - begin;
						if (length > maxWidthCells ||
							!isWallBeside(axis, begin - 1, -1, v) || !isWallBeside(axis, end, 1, v)) {
							continue;
						}
						const int middle = (begin + end - 1) / 2;
						const int before = v - probeCells >= 0 ? runLengthAt(axis, middle, v - probeCells) : 0;
						const int after = v + probeCells < linesOf(axis) ? runLengthAt(axis, middle, v + probeCells) : 0;
						if ((std::max)(before, after) >= length + widenCells) {
							candidates.push_back({ axis, v, begin, end });
						}
					}
				}
			}
			m_candidateCount = candidates.size();

			// 2. 隣り合う行（列）の、ほぼ同じ範囲の候補をまとめる。候補は向き・行の順に並んでいる。
			std::vector<Group> groups;
			for (const Candidate& candidate : candidates) {
				Group* match = nullptr;
				for (Group& group : groups) {
					if (group.Axis == candidate.Axis && group.LastLine == candidate.Line - 1 &&
						std::abs(group.Begin - candidate.Begin) <= 1 && std::abs(group.End - candidate.End) <= 1) {
						match = &group;
						break;
					}
				}
				if (!match) {
					groups.push_back({ candidate.Axis, candidate.Line, candidate.Begin, candidate.End, {} });
					match = &groups.back();
				}
				match->LastLine = candidate.Line;
				match->Begin = candidate.Begin;
				match->End = candidate.End;
				match->Rows.push_back(candidate);
			}
			std::vector<DoorLine> doors;
			doors.reserve(groups.size());
			for (const Group& group : groups) {
				doors.push_back({ group.Rows[group.Rows.size() / 2], -1, -1 });
			}

			// 3. 出入口の線を渡らずに塗り広げて、部屋の番号を付ける。両側が同じ部屋になる候補は捨てて、塗り直す。
			std::vector<char> doorCells;
			std::vector<std::size_t> roomCells;
			int roomCount = 0;
			const auto fillRooms = [&]() {
				doorCells.assign(cellCount, 0);
				for (const DoorLine& door : doors) {
					MarkDoorCells(door.Row, m_width, doorCells);
				}
				m_cellRooms.assign(cellCount, -1);
				roomCells.clear();
				roomCount = 0;
				std::deque<std::size_t> open;
				for (std::size_t seed = 0; seed < cellCount; ++seed) {
					const int seedX = static_cast<int>(seed % static_cast<std::size_t>(m_width));
					const int seedZ = static_cast<int>(seed / static_cast<std::size_t>(m_width));
					if (m_cellRooms[seed] >= 0 || doorCells[seed] || !mesh.IsCellWalkable(seedX, seedZ)) {
						continue;
					}
					m_cellRooms[seed] = roomCount;
					roomCells.push_back(0);
					open.push_back(seed);
					while (!open.empty()) {
						const std::size_t cell = open.front();
						open.pop_front();
						++roomCells.back();
						const int x = static_cast<int>(cell % static_cast<std::size_t>(m_width));
						const int z = static_cast<int>(cell / static_cast<std::size_t>(m_width));
						const int neighbors[4][2] = { { x - 1, z }, { x + 1, z }, { x, z - 1 }, { x, z + 1 } };
						for (const auto& neighbor : neighbors) {
							if (!mesh.IsCellWalkable(neighbor[0], neighbor[1])) {
								continue;
							}
							const std::size_t next = static_cast<std::size_t>(neighbor[1]) * static_cast<std::size_t>(m_width) +
								static_cast<std::size_t>(neighbor[0]);
							if (m_cellRooms[next] < 0 && !doorCells[next]) {
								m_cellRooms[next] = roomCount;
								open.push_back(next);
							}
						}
					}
					++roomCount;
				}
			};
			const auto roomAt = [&](int axis, int u, int v) {
				const int x = axis == 0 ? u : v;
				const int z = axis == 0 ? v : u;
				if (x < 0 || z < 0 || x >= m_width || z >= m_depth) {
					return -1;
				}
				return m_cellRooms[static_cast<std::size_t>(z) * static_cast<std::size_t>(m_width) + static_cast<std::size_t>(x)];
			};
			const std::size_t minRoomCells = static_cast<std::size_t>(std::ceil(settings.MinRoomArea / (m_cellSize * m_cellSize)));
			for (;;) {
				fillRooms();
				std::vector<char> isDropped(doors.size(), 0);
				for (DoorLine& door : doors) {
					const int middle = (door.Row.Begin + door.Row.End - 1) / 2;
					door.RoomNegative = roomAt(door.Row.Axis, middle, door.Row.Line - 1);
					door.RoomPositive = roomAt(door.Row.Axis, middle, door.Row.Line + 1);
				}
				bool isChanged = false;
				for (std::size_t index = 0; index < doors.size(); ++index) {
					const DoorLine& door = doors[index];
					if (door.RoomNegative < 0 || door.RoomPositive < 0 || door.RoomNegative == door.RoomPositive) {
						isDropped[index] = 1;
						isChanged = true;
					}
				}
				// 狭すぎる部屋ごとに、まだ残す出入口のうちいちばん狭い物（同じ幅なら番号の小さい物）を捨てる。
				for (int room = 0; room < roomCount; ++room) {
					if (roomCells[static_cast<std::size_t>(room)] >= minRoomCells) {
						continue;
					}
					std::size_t narrowest = doors.size();
					for (std::size_t index = 0; index < doors.size(); ++index) {
						const DoorLine& door = doors[index];
						if (isDropped[index] || (door.RoomNegative != room && door.RoomPositive != room)) {
							continue;
						}
						if (narrowest == doors.size() ||
							door.Row.End - door.Row.Begin < doors[narrowest].Row.End - doors[narrowest].Row.Begin) {
							narrowest = index;
						}
					}
					if (narrowest < doors.size()) {
						isDropped[narrowest] = 1;
						isChanged = true;
					}
				}
				if (!isChanged) {
					break;
				}
				std::vector<DoorLine> kept;
				for (std::size_t index = 0; index < doors.size(); ++index) {
					if (!isDropped[index]) {
						kept.push_back(doors[index]);
					}
				}
				doors = std::move(kept);
			}

			// 4. 出入口と部屋の情報を作る。出入口の線のマスは、RoomNegativeの側の部屋とする。
			m_rooms.assign(static_cast<std::size_t>(roomCount), Room{});
			for (const DoorLine& door : doors) {
				const int index = static_cast<int>(m_doorways.size());
				Doorway doorway;
				const float line = (static_cast<float>(door.Row.Line) + 0.5f) * m_cellSize;
				const float begin = static_cast<float>(door.Row.Begin) * m_cellSize;
				const float end = static_cast<float>(door.Row.End) * m_cellSize;
				if (door.Row.Axis == 0) {
					doorway.Start = Vector3(m_originX + begin, m_height, m_originZ + line);
					doorway.End = Vector3(m_originX + end, m_height, m_originZ + line);
					doorway.Normal = Vector3(0.0f, 0.0f, 1.0f);
				}
				else {
					doorway.Start = Vector3(m_originX + line, m_height, m_originZ + begin);
					doorway.End = Vector3(m_originX + line, m_height, m_originZ + end);
					doorway.Normal = Vector3(1.0f, 0.0f, 0.0f);
				}
				doorway.Center = (doorway.Start + doorway.End) * 0.5f;
				doorway.Width = end - begin;
				doorway.RoomNegative = door.RoomNegative;
				doorway.RoomPositive = door.RoomPositive;
				m_doorways.push_back(doorway);
				m_rooms[static_cast<std::size_t>(door.RoomNegative)].Doorways.push_back(index);
				m_rooms[static_cast<std::size_t>(door.RoomPositive)].Doorways.push_back(index);
				for (int u = door.Row.Begin; u < door.Row.End; ++u) {
					const int x = door.Row.Axis == 0 ? u : door.Row.Line;
					const int z = door.Row.Axis == 0 ? door.Row.Line : u;
					m_cellRooms[static_cast<std::size_t>(z) * static_cast<std::size_t>(m_width) + static_cast<std::size_t>(x)] = door.RoomNegative;
				}
			}
			m_doorCells = std::move(doorCells);
			std::vector<Vector2> centerSums(m_rooms.size(), Vector2::Zero);
			for (std::size_t cell = 0; cell < cellCount; ++cell) {
				const int room = m_cellRooms[cell];
				if (room < 0) {
					continue;
				}
				Room& target = m_rooms[static_cast<std::size_t>(room)];
				++target.CellCount;
				centerSums[static_cast<std::size_t>(room)] += Vector2(
					m_originX + (static_cast<float>(cell % static_cast<std::size_t>(m_width)) + 0.5f) * m_cellSize,
					m_originZ + (static_cast<float>(cell / static_cast<std::size_t>(m_width)) + 0.5f) * m_cellSize);
			}
			for (std::size_t room = 0; room < m_rooms.size(); ++room) {
				Room& target = m_rooms[room];
				target.Area = static_cast<float>(target.CellCount) * m_cellSize * m_cellSize;
				if (target.CellCount > 0) {
					const Vector2 center = centerSums[room] / static_cast<float>(target.CellCount);
					target.Center = Vector3(center.x, m_height, center.y);
				}
			}

			// 探す地点：メッシュの長方形の中心を、広い順（同じ広さなら番号順）に、部屋ごとに間隔をあけて選ぶ。
			struct PolygonCenter {
				float Area = 0.0f;
				std::size_t Index = 0;
				Vector3 Center = Vector3::Zero;
			};
			std::vector<PolygonCenter> centers;
			const std::vector<NavMesh::Polygon>& polygons = mesh.GetPolygons();
			for (std::size_t index = 0; index < polygons.size(); ++index) {
				Vector2 minimum;
				Vector2 maximum;
				mesh.GetPolygonRect(polygons[index], minimum, maximum);
				const Vector2 center = (minimum + maximum) * 0.5f;
				centers.push_back({ (maximum.x - minimum.x) * (maximum.y - minimum.y), index, Vector3(center.x, m_height, center.y) });
			}
			std::stable_sort(centers.begin(), centers.end(), [](const PolygonCenter& a, const PolygonCenter& b) {
				return a.Area > b.Area;
			});
			const float spacingSquared = settings.SearchPointSpacing * settings.SearchPointSpacing;
			for (const PolygonCenter& center : centers) {
				const int room = FindRoom(center.Center);
				if (room < 0) {
					continue;
				}
				std::vector<Vector3>& points = m_rooms[static_cast<std::size_t>(room)].SearchPoints;
				const bool isSpaced = std::all_of(points.begin(), points.end(), [&](const Vector3& point) {
					const float dx = point.x - center.Center.x;
					const float dz = point.z - center.Center.z;
					return dx * dx + dz * dz >= spacingSquared;
				});
				if (isSpaced) {
					points.push_back(center.Center);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 点がある部屋の番号を返す。
		//----------------------------------------------------------------------------
		int NavMeshRegions::FindRoom(const Vector3& point) const noexcept
		{
			if (m_cellRooms.empty() || !std::isfinite(point.x) || !std::isfinite(point.z)) {
				return -1;
			}
			const float cellX = std::floor((point.x - m_originX) / m_cellSize);
			const float cellZ = std::floor((point.z - m_originZ) / m_cellSize);
			if (cellX < 0.0f || cellZ < 0.0f || cellX >= static_cast<float>(m_width) || cellZ >= static_cast<float>(m_depth)) {
				return -1;
			}
			return m_cellRooms[static_cast<std::size_t>(cellZ) * static_cast<std::size_t>(m_width) + static_cast<std::size_t>(cellX)];
		}

		//----------------------------------------------------------------------------
		//! マス目を文字で描いた図を作る（調査用）。
		//! @detail 通れるマスは、出入口の線でなければどれかの部屋に入るので、部屋の英字で描く。
		//----------------------------------------------------------------------------
		std::string NavMeshRegions::DescribeGrid() const
		{
			std::string text;
			if (m_cellRooms.empty()) {
				return text;
			}
			text.reserve((static_cast<std::size_t>(m_width) + 1) * static_cast<std::size_t>(m_depth));
			// 北（+Z）を上にする。
			for (int z = m_depth - 1; z >= 0; --z) {
				for (int x = 0; x < m_width; ++x) {
					const std::size_t cell = static_cast<std::size_t>(z) * static_cast<std::size_t>(m_width) + static_cast<std::size_t>(x);
					const int room = m_cellRooms[cell];
					if (!m_doorCells.empty() && m_doorCells[cell]) {
						text.push_back('=');
					}
					else if (room < 0) {
						text.push_back('#');
					}
					else {
						text.push_back(static_cast<char>('A' + room % 26));
					}
				}
				text.push_back('\n');
			}
			return text;
		}
	} // namespace Navigation
} // namespace Engine
