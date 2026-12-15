//! @file NavMeshCoverPoints.cpp
//! @brief NavMeshCoverPointsの実装

#include "NavMeshCoverPoints.h"

#include <algorithm>
#include <cmath>

#include "../NavMesh/NavMesh.h"
#include "../NavMeshRegions/NavMeshRegions.h"

namespace Engine {
	namespace Navigation {
		namespace {
			//! 障害物のある向きの、Xのマスの番号の差（1つ隣）。
			//! @detail 向きの番号は 0：-X、1：+X、2：-Z、3：+Z。
			constexpr int DirectionX[4] = { -1, 1, 0, 0 };
			//! 障害物のある向きの、Zのマスの番号の差（1つ隣）。並びはDirectionXと同じ。
			constexpr int DirectionZ[4] = { 0, 0, -1, 1 };
		}

		//----------------------------------------------------------------------------
		//! 種類ごとの数を数える（調査用）。
		//----------------------------------------------------------------------------
		std::size_t NavMeshCoverPoints::CountKind(Kind kind) const noexcept
		{
			return static_cast<std::size_t>(std::count_if(m_points.begin(), m_points.end(),
				[kind](const Point& point) { return point.CoverKind == kind; }));
		}

		//----------------------------------------------------------------------------
		//! meshの縁から、物陰の候補点を作り直す。
		//! @detail 4つの向きごとに、障害物で塞がれたマスの脇に続く通れるマスを、同じ種類が続く所で1本の線にまとめ、
		//! 線の上に間隔をあけて点を置く。物陰に沿ってMinRunLengthより短い線は使わない。
		//! 高い物陰は、身を出す点が1つも取れない点を使わない。meshが空なら、点は0のまま。
		//----------------------------------------------------------------------------
		void NavMeshCoverPoints::Build(const NavMesh& mesh, const NavMeshRegions* regions, const NavMeshCoverSettings& settings)
		{
			Clear();
			const int width = mesh.GetWidth();
			const int depth = mesh.GetDepth();
			const float cell = mesh.GetCellSize();
			if (mesh.IsEmpty() || width <= 0 || depth <= 0 || !(cell > 0.0f)) {
				return;
			}
			const auto centerOf = [&](int x, int z) {
				return Vector3(mesh.GetOriginX() + (static_cast<float>(x) + 0.5f) * cell, mesh.GetHeight(),
					mesh.GetOriginZ() + (static_cast<float>(z) + 0.5f) * cell);
			};
			// (x, z)が、directionの向きの隣を物陰に使える高さの物で塞がれた、通れるマスなら、その高さ。違えば0。
			const auto coverHeightAt = [&](int x, int z, int direction) {
				if (!mesh.IsCellWalkable(x, z)) {
					return 0.0f;
				}
				const int nx = x + DirectionX[direction];
				const int nz = z + DirectionZ[direction];
				if (mesh.IsCellWalkable(nx, nz)) {
					return 0.0f;
				}
				const float height = mesh.GetCellBlockHeight(nx, nz);
				return height >= settings.LowMinHeight ? height : 0.0f;
			};
			const auto kindOf = [&](float height) {
				return height >= settings.HighMinHeight ? Kind::High : Kind::Low;
			};
			const int minRunCells = (std::max)(1, static_cast<int>(std::ceil(settings.MinRunLength / cell)));
			const int spacingCells = (std::max)(1, static_cast<int>(std::lround(settings.Spacing / cell)));
			const int peekEdgeCells = static_cast<int>(std::floor(settings.PeekEdgeDistance / cell));
			const int peekOffsetCells = (std::max)(1, static_cast<int>(std::lround(settings.PeekOffset / cell)));

			for (int direction = 0; direction < 4; ++direction) {
				// 障害物が±Xにあれば、縁はZに沿って並ぶ（列ごとに調べる）。±Zなら、Xに沿って並ぶ（行ごと）。
				const bool alongZ = DirectionX[direction] != 0;
				const int lines = alongZ ? width : depth;
				const int length = alongZ ? depth : width;
				const Vector3 normal(static_cast<float>(-DirectionX[direction]), 0.0f, static_cast<float>(-DirectionZ[direction]));
				for (int line = 0; line < lines; ++line) {
					int u = 0;
					while (u < length) {
						const int x0 = alongZ ? line : u;
						const int z0 = alongZ ? u : line;
						const float firstHeight = coverHeightAt(x0, z0, direction);
						if (firstHeight <= 0.0f) {
							++u;
							continue;
						}
						// 同じ種類（低い・高い）の物陰が続く所を1本の線にする。
						const Kind kind = kindOf(firstHeight);
						const int begin = u;
						float maxHeight = firstHeight;
						while (u < length) {
							const int x = alongZ ? line : u;
							const int z = alongZ ? u : line;
							const float height = coverHeightAt(x, z, direction);
							if (height <= 0.0f || kindOf(height) != kind) {
								break;
							}
							maxHeight = (std::max)(maxHeight, height);
							++u;
						}
						const int end = u;
						const int runCells = end - begin;
						if (runCells < minRunCells) {
							continue;
						}
						// 線の上に、間隔をあけて点を置く（短い線は真ん中に1つ）。
						const int count = (std::max)(1, runCells / spacingCells);
						for (int index = 0; index < count; ++index) {
							const int offset = begin + static_cast<int>((static_cast<float>(index) + 0.5f) * static_cast<float>(runCells) / static_cast<float>(count));
							Point point;
							point.Position = alongZ ? centerOf(line, offset) : centerOf(offset, line);
							point.Normal = normal;
							point.CoverKind = kind;
							point.Height = maxHeight;
							if (kind == Kind::High) {
								// 高い物陰は、端の近くの点だけ。端の外の、通れて物陰の脇でない所を「身を出す点」にする。
								const auto addPeek = [&](int edge, int step) {
									const int peek = edge + step * peekOffsetCells;
									const int px = alongZ ? line : peek;
									const int pz = alongZ ? peek : line;
									if (mesh.IsCellWalkable(px, pz) && coverHeightAt(px, pz, direction) <= 0.0f) {
										point.PeekPoints.push_back(centerOf(px, pz));
									}
								};
								if (offset - begin <= peekEdgeCells) {
									addPeek(begin, -1);
								}
								if (end - 1 - offset <= peekEdgeCells) {
									addPeek(end - 1, 1);
								}
								if (point.PeekPoints.empty()) {
									continue;
								}
							}
							point.Room = regions ? regions->FindRoom(point.Position) : -1;
							m_points.push_back(std::move(point));
						}
					}
				}
			}
		}
	} // namespace Navigation
} // namespace Engine
