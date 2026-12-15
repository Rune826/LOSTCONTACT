//! @file NavMeshBuilder.cpp
//! @brief NavMeshBuilderの実装（床のマス目・障害物の塗り・長方形へのまとめ・出入口）

#include "NavMeshBuilder.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <unordered_map>
#include <vector>

#include "../../Component/Collider/BoxCollider/BoxCollider.h"
#include "../../Component/Collider/Collider.h"
#include "../../Manager/ColliderManager/ColliderManager.h"

namespace Engine {
	namespace Navigation {
		namespace {
			//! 出入口の両端を、角から内側へ縮める量（マスの幅に対する割合）。
			//! @detail 角ぴったりを曲がると、境目のどちらのマスか決まらない。
			constexpr float PortalInsetRatio = 0.2f;
			//! マス目の数の上限（床が途方もなく広い時に、メモリを使い切らないため）。
			constexpr std::size_t MaxCellCount = 16u * 1024u * 1024u;

			//! Colliderの水平な形（X・Zへ映した凸多角形。反時計回り）と、高さの範囲。
			struct Footprint {
				std::vector<Vector2> Hull;		//!< 水平な形（X・Zへ映した凸多角形。反時計回り）
				Vector2 Min = Vector2::Zero;	//!< Hullを包む範囲の-X・-Zの角
				Vector2 Max = Vector2::Zero;	//!< Hullを包む範囲の+X・+Zの角
				float MinY = 0.0f;				//!< 高さの範囲の下
				float MaxY = 0.0f;				//!< 高さの範囲の上（上面）
			};

			//----------------------------------------------------------------------------
			//! origin→aとorigin→bの2次元の外積を返す。
			//! @param [in] origin 基準の点
			//! @param [in] a      1つ目の点
			//! @param [in] b      2つ目の点
			//! @return 外積。origin→bがorigin→aの反時計回りの側にあれば正
			//----------------------------------------------------------------------------
			float Cross(const Vector2& origin, const Vector2& a, const Vector2& b) noexcept
			{
				return (a.x - origin.x) * (b.y - origin.y) - (a.y - origin.y) * (b.x - origin.x);
			}

			//----------------------------------------------------------------------------
			//! 点の集まりを包む凸多角形を作る（反時計回り。Andrewの方法）。
			//! @param [in] points 包む点（値で受け取り、並べ替えて使う）
			//! @return 凸多角形の頂点。重なりを除いた点が3つより少なければ、その点をそのまま返す
			//----------------------------------------------------------------------------
			std::vector<Vector2> ConvexHull(std::vector<Vector2> points)
			{
				std::sort(points.begin(), points.end(), [](const Vector2& a, const Vector2& b) {
					return a.x < b.x || (a.x == b.x && a.y < b.y);
				});
				points.erase(std::unique(points.begin(), points.end(), [](const Vector2& a, const Vector2& b) {
					return Vector2::DistanceSquared(a, b) < 1.0e-8f;
				}), points.end());
				if (points.size() < 3) {
					return points;
				}
				std::vector<Vector2> hull(points.size() * 2);
				std::size_t count = 0;
				for (const Vector2& point : points) {
					while (count >= 2 && Cross(hull[count - 2], hull[count - 1], point) <= 0.0f) {
						--count;
					}
					hull[count++] = point;
				}
				const std::size_t lowerCount = count + 1;
				for (std::size_t index = points.size() - 1; index-- > 0;) {
					const Vector2& point = points[index];
					while (count >= lowerCount && Cross(hull[count - 2], hull[count - 1], point) <= 0.0f) {
						--count;
					}
					hull[count++] = point;
				}
				hull.resize(count - 1);
				return hull;
			}

			//----------------------------------------------------------------------------
			//! 点から凸多角形までの水平距離を返す。
			//! @param [in] hull  凸多角形（反時計回り）
			//! @param [in] point 点（X・Z）
			//! @return 水平距離。中にあれば0。hullが空ならfloatの最大
			//----------------------------------------------------------------------------
			float DistanceToHull(const std::vector<Vector2>& hull, const Vector2& point) noexcept
			{
				if (hull.empty()) {
					return (std::numeric_limits<float>::max)();
				}
				if (hull.size() == 1) {
					return Vector2::Distance(hull[0], point);
				}
				bool isInside = hull.size() >= 3;
				float nearestSquared = (std::numeric_limits<float>::max)();
				for (std::size_t index = 0; index < hull.size(); ++index) {
					const Vector2& start = hull[index];
					const Vector2& end = hull[(index + 1) % hull.size()];
					if (Cross(start, end, point) < 0.0f) {
						isInside = false;
					}
					const Vector2 segment = end - start;
					const float lengthSquared = segment.LengthSquared();
					const float ratio = lengthSquared > 0.0f
						? std::clamp((point - start).Dot(segment) / lengthSquared, 0.0f, 1.0f)
						: 0.0f;
					nearestSquared = (std::min)(nearestSquared, Vector2::DistanceSquared(start + segment * ratio, point));
				}
				return isInside ? 0.0f : std::sqrt(nearestSquared);
			}

			//----------------------------------------------------------------------------
			//! 組み立てに使うColliderかを調べる。
			//! @param [in] collider 調べるCollider。nullptrでもよい
			//! @param [in] mask     使うレイヤー
			//! @retval true  有効・動かない・通り抜けられない・指定のレイヤー
			//! @retval false 使わない
			//----------------------------------------------------------------------------
			bool IsSource(const Component::Collider* collider, LayerMask mask) noexcept
			{
				return collider && collider->IsActive() && collider->IsStatic() && !collider->IsTrigger() &&
					mask.Contains(collider->GetLayer());
			}

			//----------------------------------------------------------------------------
			//! Colliderの水平な形を作る。
			//! @detail 箱は回った8つの角を、ほかの形は軸に沿った境界の4つの角を、X・Zへ映して包む。
			//! @param [in,out] collider 形を作るCollider（境界をSyncBoundsで最新にする）
			//! @param [out]    out      作った形
			//! @retval true  作った
			//! @retval false 境界が求められない・有限でない・包む形が作れない
			//----------------------------------------------------------------------------
			bool MakeFootprint(Component::Collider& collider, Footprint& out)
			{
				if (!collider.SyncBounds()) {
					return false;
				}
				const Component::AxisAlignedBoundingBox& bounds = collider.GetBroadPhaseBounds();
				if (!std::isfinite(bounds.Min.x) || !std::isfinite(bounds.Min.y) || !std::isfinite(bounds.Min.z) ||
					!std::isfinite(bounds.Max.x) || !std::isfinite(bounds.Max.y) || !std::isfinite(bounds.Max.z)) {
					return false;
				}
				std::vector<Vector2> points;
				if (collider.GetShapeType() == Component::ColliderShapeType::Box) {
					const Component::OrientedBoundingBox& box = static_cast<const Component::BoxCollider&>(collider).GetWorldBounds();
					for (int corner = 0; corner < 8; ++corner) {
						Vector3 point = box.Center;
						point += box.Axis[0] * (box.HalfExtents.x * ((corner & 1) ? 1.0f : -1.0f));
						point += box.Axis[1] * (box.HalfExtents.y * ((corner & 2) ? 1.0f : -1.0f));
						point += box.Axis[2] * (box.HalfExtents.z * ((corner & 4) ? 1.0f : -1.0f));
						points.emplace_back(point.x, point.z);
					}
				}
				else {
					points = {
						Vector2(bounds.Min.x, bounds.Min.z), Vector2(bounds.Max.x, bounds.Min.z),
						Vector2(bounds.Max.x, bounds.Max.z), Vector2(bounds.Min.x, bounds.Max.z) };
				}
				out.Hull = ConvexHull(std::move(points));
				if (out.Hull.empty()) {
					return false;
				}
				out.Min = out.Hull[0];
				out.Max = out.Hull[0];
				for (const Vector2& point : out.Hull) {
					out.Min = Vector2::Min(out.Min, point);
					out.Max = Vector2::Max(out.Max, point);
				}
				out.MinY = bounds.Min.y;
				out.MaxY = bounds.Max.y;
				return true;
			}

			//----------------------------------------------------------------------------
			//! 指定のレイヤーの、使うColliderの水平な形を集める。
			//! @param [in] mask 集めるレイヤー
			//! @return 集めた形。形を作れなかったColliderは入れない
			//----------------------------------------------------------------------------
			std::vector<Footprint> CollectFootprints(LayerMask mask)
			{
				std::vector<Footprint> footprints;
				for (Component::Collider* collider : Manager::ColliderManager::Instance().GetColliders()) {
					if (!IsSource(collider, mask)) {
						continue;
					}
					Footprint footprint;
					if (MakeFootprint(*collider, footprint)) {
						footprints.push_back(std::move(footprint));
					}
				}
				return footprints;
			}

			//! 長方形どうしの出入口を作るための、共有する辺の重なり（マスの範囲）。
			struct SharedEdge {
				int Line = 0;	//!< 辺の位置（Xの線ならX、Zの線ならZのマスの境目の番号）
				int Low = (std::numeric_limits<int>::max)();	//!< 重なりの始めのマスの番号（含む）
				int High = (std::numeric_limits<int>::min)();	//!< 重なりの終わりのマスの番号（含まない）
				bool IsXLine = true;	//!< X = Line の線（左右に並ぶ長方形）か
			};
		}

		//----------------------------------------------------------------------------
		//! Colliderからメッシュを組み立てる。
		//! @detail 手順（1）・（2）をここで行い、（3）・（4）はBuildPolygonsへ任せる。
		//! 塞いだ物の高さ（物陰の高さ）もここで求めてメッシュへ持たせる。掛かった時間は、失敗した時もoutStatsへ入れる。
		//----------------------------------------------------------------------------
		bool NavMeshBuilder::Build(const NavMeshBuildSettings& settings, NavMesh& outMesh, NavMeshBuildStats* outStats)
		{
			const auto beginTime = std::chrono::steady_clock::now();
			outMesh.Clear();
			NavMeshBuildStats stats;
			const auto finish = [&](bool result) {
				stats.Milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - beginTime).count();
				if (outStats) {
					*outStats = stats;
				}
				return result;
			};
			if (!(settings.CellSize > 0.0f) || !std::isfinite(settings.CellSize)) {
				return finish(false);
			}

			// 床の範囲と高さ。
			const std::vector<Footprint> floors = CollectFootprints(settings.GroundMask);
			if (floors.empty()) {
				return finish(false);
			}
			Vector2 minimum = floors[0].Min;
			Vector2 maximum = floors[0].Max;
			float floorHeight = floors[0].MaxY;
			for (const Footprint& floor : floors) {
				minimum = Vector2::Min(minimum, floor.Min);
				maximum = Vector2::Max(maximum, floor.Max);
				floorHeight = (std::max)(floorHeight, floor.MaxY);
			}
			const float cellSize = settings.CellSize;
			const int width = (std::max)(1, static_cast<int>(std::ceil((maximum.x - minimum.x) / cellSize)));
			const int depth = (std::max)(1, static_cast<int>(std::ceil((maximum.y - minimum.y) / cellSize)));
			if (static_cast<std::size_t>(width) * static_cast<std::size_t>(depth) > MaxCellCount) {
				return finish(false);
			}
			stats.Width = width;
			stats.Depth = depth;
			const std::size_t cellCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(depth);
			const auto cellCenter = [&](int x, int z) {
				return Vector2(minimum.x + (static_cast<float>(x) + 0.5f) * cellSize,
					minimum.y + (static_cast<float>(z) + 0.5f) * cellSize);
			};
			// 形の水平な範囲（marginだけ広げる）に掛かるマスを回す。
			const auto forEachCell = [&](const Footprint& footprint, float margin, auto&& function) {
				const int minX = (std::max)(0, static_cast<int>(std::floor((footprint.Min.x - margin - minimum.x) / cellSize)));
				const int maxX = (std::min)(width - 1, static_cast<int>(std::floor((footprint.Max.x + margin - minimum.x) / cellSize)));
				const int minZ = (std::max)(0, static_cast<int>(std::floor((footprint.Min.y - margin - minimum.y) / cellSize)));
				const int maxZ = (std::min)(depth - 1, static_cast<int>(std::floor((footprint.Max.y + margin - minimum.y) / cellSize)));
				for (int z = minZ; z <= maxZ; ++z) {
					for (int x = minX; x <= maxX; ++x) {
						function(x, z);
					}
				}
			};

			// 1. 床のあるマス（マスの中心が床の上）。
			std::vector<unsigned char> walkable(cellCount, 0);
			for (const Footprint& floor : floors) {
				forEachCell(floor, 0.0f, [&](int x, int z) {
					if (DistanceToHull(floor.Hull, cellCenter(x, z)) <= 0.0f) {
						walkable[static_cast<std::size_t>(z * width + x)] = 1;
					}
				});
			}
			stats.FloorCellCount = static_cast<std::size_t>(std::count(walkable.begin(), walkable.end(), 1));

			// 2. 障害物を体の半径＋余裕だけ太らせて塗る。床から背丈までの高さに掛かる物だけ。
			//    床のあるマスごとに、塗った物のうち一番高い上面（床から）も残す（物陰の高さを見分けるため）。
			const float inflate = settings.AgentRadius + settings.AgentMargin;
			const std::vector<unsigned char> floorCells = walkable;
			std::vector<float> blockHeights(cellCount, 0.0f);
			for (const Footprint& obstacle : CollectFootprints(settings.ObstacleMask)) {
				if (obstacle.MaxY <= floorHeight + settings.MinObstacleHeight ||
					obstacle.MinY >= floorHeight + settings.AgentHeight) {
					continue;
				}
				++stats.ObstacleCount;
				const float obstacleTop = obstacle.MaxY - floorHeight;
				forEachCell(obstacle, inflate, [&](int x, int z) {
					const std::size_t index = static_cast<std::size_t>(z * width + x);
					if (floorCells[index] && DistanceToHull(obstacle.Hull, cellCenter(x, z)) <= inflate) {
						walkable[index] = 0;
						blockHeights[index] = (std::max)(blockHeights[index], obstacleTop);
					}
				});
			}
			stats.WalkableCellCount = static_cast<std::size_t>(std::count(walkable.begin(), walkable.end(), 1));

			BuildPolygons(walkable, width, depth, minimum, cellSize, floorHeight, settings.MaxPolygonCells, outMesh, stats);
			outMesh.m_cellBlockHeights = std::move(blockHeights);
			return finish(true);
		}

		//----------------------------------------------------------------------------
		//! 手順（3）・（4）：通れるマスを長方形へまとめ、隣り合う長方形を出入口でつなぐ。
		//! @detail 出入口は、長方形ごとに隣の番号の順で並べる（毎回同じ並びになる）。
		//----------------------------------------------------------------------------
		void NavMeshBuilder::BuildPolygons(const std::vector<unsigned char>& walkable, int width, int depth,
			const Vector2& minimum, float cellSize, float floorHeight, int maxPolygonCells, NavMesh& outMesh, NavMeshBuildStats& stats)
		{
			const std::size_t cellCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(depth);
			// 3. 通れるマスを、端から順に、まず+Xへ、次に+Zへ伸ばせるだけ伸ばした長方形へまとめる。
			outMesh.m_originX = minimum.x;
			outMesh.m_originZ = minimum.y;
			outMesh.m_cellSize = cellSize;
			outMesh.m_width = width;
			outMesh.m_depth = depth;
			outMesh.m_height = floorHeight;
			outMesh.m_walkableCellCount = stats.WalkableCellCount;
			outMesh.m_cellPolygons.assign(cellCount, -1);
			const int maxCells = (std::max)(1, maxPolygonCells);
			const auto isFree = [&](int x, int z) {
				const std::size_t index = static_cast<std::size_t>(z * width + x);
				return walkable[index] && outMesh.m_cellPolygons[index] < 0;
			};
			for (int z = 0; z < depth; ++z) {
				for (int x = 0; x < width; ++x) {
					if (!isFree(x, z)) {
						continue;
					}
					int maxX = x + 1;
					while (maxX < width && maxX - x < maxCells && isFree(maxX, z)) {
						++maxX;
					}
					int maxZ = z + 1;
					while (maxZ < depth && maxZ - z < maxCells) {
						bool isRowFree = true;
						for (int column = x; column < maxX; ++column) {
							if (!isFree(column, maxZ)) {
								isRowFree = false;
								break;
							}
						}
						if (!isRowFree) {
							break;
						}
						++maxZ;
					}
					const int polygonIndex = static_cast<int>(outMesh.m_polygons.size());
					NavMesh::Polygon polygon;
					polygon.MinX = x;
					polygon.MinZ = z;
					polygon.MaxX = maxX;
					polygon.MaxZ = maxZ;
					outMesh.m_polygons.push_back(polygon);
					for (int row = z; row < maxZ; ++row) {
						for (int column = x; column < maxX; ++column) {
							outMesh.m_cellPolygons[static_cast<std::size_t>(row * width + column)] = polygonIndex;
						}
					}
				}
			}

			// 4. 隣り合うマスの長方形が違えば、その2つは辺を共有している。辺ごとに重なりの範囲を集める
			//    （長方形どうしの共有する辺は、1本の線の上の1つの区間になる）。
			std::unordered_map<std::uint64_t, SharedEdge> edges;
			const auto addEdge = [&](int a, int b, bool isXLine, int line, int position) {
				const int low = (std::min)(a, b);
				const int high = (std::max)(a, b);
				const std::uint64_t key = (static_cast<std::uint64_t>(low) << 32) | static_cast<std::uint32_t>(high);
				SharedEdge& edge = edges[key];
				edge.IsXLine = isXLine;
				edge.Line = line;
				edge.Low = (std::min)(edge.Low, position);
				edge.High = (std::max)(edge.High, position + 1);
			};
			for (int z = 0; z < depth; ++z) {
				for (int x = 0; x < width; ++x) {
					const int here = outMesh.m_cellPolygons[static_cast<std::size_t>(z * width + x)];
					if (here < 0) {
						continue;
					}
					if (x + 1 < width) {
						const int right = outMesh.m_cellPolygons[static_cast<std::size_t>(z * width + x + 1)];
						if (right >= 0 && right != here) {
							addEdge(here, right, true, x + 1, z);
						}
					}
					if (z + 1 < depth) {
						const int up = outMesh.m_cellPolygons[static_cast<std::size_t>((z + 1) * width + x)];
						if (up >= 0 && up != here) {
							addEdge(here, up, false, z + 1, x);
						}
					}
				}
			}
			// 長方形ごとに、出入口を並べる（両方向に1つずつ）。
			std::vector<std::vector<NavMesh::Portal>> portalsByPolygon(outMesh.m_polygons.size());
			for (const auto& [key, edge] : edges) {
				const int low = static_cast<int>(key >> 32);
				const int high = static_cast<int>(key & 0xFFFFFFFFu);
				const float lineWorld = edge.IsXLine
					? minimum.x + static_cast<float>(edge.Line) * cellSize
					: minimum.y + static_cast<float>(edge.Line) * cellSize;
				const float origin = edge.IsXLine ? minimum.y : minimum.x;
				float startWorld = origin + static_cast<float>(edge.Low) * cellSize;
				float endWorld = origin + static_cast<float>(edge.High) * cellSize;
				const float inset = (std::min)(cellSize * PortalInsetRatio, (endWorld - startWorld) * 0.25f);
				startWorld += inset;
				endWorld -= inset;
				const Vector2 start = edge.IsXLine ? Vector2(lineWorld, startWorld) : Vector2(startWorld, lineWorld);
				const Vector2 end = edge.IsXLine ? Vector2(lineWorld, endWorld) : Vector2(endWorld, lineWorld);
				// 線より小さい側にある長方形から見ると、出る向きは+X（または+Z）。
				const NavMesh::Polygon& lowPolygon = outMesh.m_polygons[static_cast<std::size_t>(low)];
				const bool isLowBefore = edge.IsXLine ? lowPolygon.MaxX == edge.Line : lowPolygon.MaxZ == edge.Line;
				const Vector2 axis = edge.IsXLine ? Vector2(1.0f, 0.0f) : Vector2(0.0f, 1.0f);
				const Vector2 lowOutward = isLowBefore ? axis : -axis;
				portalsByPolygon[static_cast<std::size_t>(low)].push_back({ static_cast<std::uint32_t>(high), start, end, lowOutward });
				portalsByPolygon[static_cast<std::size_t>(high)].push_back({ static_cast<std::uint32_t>(low), start, end, -lowOutward });
			}
			for (std::size_t index = 0; index < outMesh.m_polygons.size(); ++index) {
				std::vector<NavMesh::Portal>& portals = portalsByPolygon[index];
				// 並べ方を毎回同じにする（unordered_mapを回した順に左右されない）。
				std::sort(portals.begin(), portals.end(), [](const NavMesh::Portal& a, const NavMesh::Portal& b) {
					return a.Neighbor < b.Neighbor;
				});
				NavMesh::Polygon& polygon = outMesh.m_polygons[index];
				polygon.FirstPortal = static_cast<std::uint32_t>(outMesh.m_portals.size());
				polygon.PortalCount = static_cast<std::uint32_t>(portals.size());
				outMesh.m_portals.insert(outMesh.m_portals.end(), portals.begin(), portals.end());
			}
			stats.PolygonCount = outMesh.m_polygons.size();
			stats.PortalCount = outMesh.m_portals.size();
		}

		//----------------------------------------------------------------------------
		//! 通れるマスの並びから、手順（3）・（4）だけでメッシュを組み立てる。
		//! @detail 当たり判定を使わずに、決まった形のメッシュで計算を確かめる（自己検証）ために使う。
		//! 床のあるマスの数は、すべてのマスの数とする。blockHeightsの数がwalkableと合わなければ、塞いだ物の高さは持たせない。
		//----------------------------------------------------------------------------
		bool NavMeshBuilder::BuildFromGrid(const std::vector<unsigned char>& walkable, int width, int depth,
			const Vector2& origin, float cellSize, float height, int maxPolygonCells, NavMesh& outMesh,
			const std::vector<float>* blockHeights)
		{
			outMesh.Clear();
			if (width <= 0 || depth <= 0 || !(cellSize > 0.0f) ||
				walkable.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(depth)) {
				return false;
			}
			NavMeshBuildStats stats;
			stats.Width = width;
			stats.Depth = depth;
			stats.FloorCellCount = walkable.size();
			stats.WalkableCellCount = static_cast<std::size_t>(std::count_if(walkable.begin(), walkable.end(), [](unsigned char cell) { return cell != 0; }));
			BuildPolygons(walkable, width, depth, origin, cellSize, height, maxPolygonCells, outMesh, stats);
			if (blockHeights && blockHeights->size() == walkable.size()) {
				outMesh.m_cellBlockHeights = *blockHeights;
			}
			return true;
		}

		//----------------------------------------------------------------------------
		//! 組み立てに使うColliderの置き方の「しるし」を求める。
		//! @detail 床と障害物のレイヤーの使うColliderそれぞれの、レイヤー・軸に沿った境界（箱は回り方も）を、FNV-1aの要領で混ぜる。
		//----------------------------------------------------------------------------
		std::uint64_t NavMeshBuilder::ComputeSourceSignature(const NavMeshBuildSettings& settings)
		{
			std::uint64_t hash = 1469598103934665603ull;
			const auto mix = [&hash](float value) {
				std::uint32_t bits = 0;
				std::memcpy(&bits, &value, sizeof(bits));
				hash = (hash ^ bits) * 1099511628211ull;
			};
			const LayerMask mask = settings.GroundMask | settings.ObstacleMask;
			for (Component::Collider* collider : Manager::ColliderManager::Instance().GetColliders()) {
				if (!IsSource(collider, mask) || !collider->SyncBounds()) {
					continue;
				}
				hash = (hash ^ static_cast<std::uint64_t>(collider->GetLayer())) * 1099511628211ull;
				const Component::AxisAlignedBoundingBox& bounds = collider->GetBroadPhaseBounds();
				for (const float value : { bounds.Min.x, bounds.Min.y, bounds.Min.z, bounds.Max.x, bounds.Max.y, bounds.Max.z }) {
					mix(value);
				}
				// 箱は、包む境界が同じでも回り方が違えば形が違う。
				if (collider->GetShapeType() == Component::ColliderShapeType::Box) {
					const Component::OrientedBoundingBox& box = static_cast<const Component::BoxCollider&>(*collider).GetWorldBounds();
					for (const Vector3& axis : box.Axis) {
						mix(axis.x);
						mix(axis.z);
					}
				}
			}
			return hash;
		}
	} // namespace Navigation
} // namespace Engine
