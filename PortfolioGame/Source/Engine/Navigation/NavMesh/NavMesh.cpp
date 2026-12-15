//! @file NavMesh.cpp
//! @brief NavMeshの実装（点の問い合わせ・A*とファンネルによる経路・距離の場）

#include "NavMesh.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <utility>

namespace Engine {
	namespace Navigation {
		namespace {
			//! 2点が同じとみなす距離の2乗（ファンネルで、頂点が動いていないかを見る）。
			constexpr float SamePointDistanceSquared = 1.0e-6f;
			//! マスの境目の上の点を通れるとみなす幅（マスの幅に対する割合）。
			//! @detail 境目の上の点は、隣のどちらかのマスが通れれば通れるとみなす。
			constexpr float BoundaryToleranceRatio = 1.0e-3f;
			//! 寄せた点を置く時に、マスの縁から内側へ離す量（マスの幅に対する割合）。
			//! @detail 境目の上に置くと、どのマスか決まらない。
			constexpr float SnapInsetRatio = 0.05f;

			//----------------------------------------------------------------------------
			//! 2次元の外積（a.x * b.y - a.y * b.x）を返す。
			//! @param [in] a 1つ目のベクトル
			//! @param [in] b 2つ目のベクトル
			//! @return 外積。bがaの反時計回りの側にあれば正
			//----------------------------------------------------------------------------
			float Cross(const Vector2& a, const Vector2& b) noexcept
			{
				return a.x * b.y - a.y * b.x;
			}

			//----------------------------------------------------------------------------
			//! a→bの線に対して、cがどちらの側にあるかを返す（ファンネルの左右の判定）。
			//! @param [in] a 線の始め
			//! @param [in] b 線の終わり
			//! @param [in] c 調べる点
			//! @return 3点の三角形の面積の2倍（符号つき）。cがa→bの線の上なら0
			//----------------------------------------------------------------------------
			float TriArea2(const Vector2& a, const Vector2& b, const Vector2& c) noexcept
			{
				const float ax = b.x - a.x;
				const float ay = b.y - a.y;
				const float bx = c.x - a.x;
				const float by = c.y - a.y;
				return bx * ay - ax * by;
			}

			//----------------------------------------------------------------------------
			//! 2点が同じとみなせるかを調べる。
			//! @param [in] a 1つ目の点
			//! @param [in] b 2つ目の点
			//! @retval true  距離の2乗がSamePointDistanceSquaredより小さい
			//! @retval false 離れている
			//----------------------------------------------------------------------------
			bool IsSamePoint(const Vector2& a, const Vector2& b) noexcept
			{
				return Vector2::DistanceSquared(a, b) < SamePointDistanceSquared;
			}

			//----------------------------------------------------------------------------
			//! 線分の上で、pointにいちばん近い点を返す。
			//! @param [in] start 線分の始め
			//! @param [in] end   線分の終わり
			//! @param [in] point 元の点
			//! @return 線分の上のいちばん近い点。線分の長さが0ならstart
			//----------------------------------------------------------------------------
			Vector2 ClosestPointOnSegment(const Vector2& start, const Vector2& end, const Vector2& point) noexcept
			{
				const Vector2 segment = end - start;
				const float lengthSquared = segment.LengthSquared();
				if (lengthSquared <= 0.0f) {
					return start;
				}
				const float ratio = std::clamp((point - start).Dot(segment) / lengthSquared, 0.0f, 1.0f);
				return start + segment * ratio;
			}

			//----------------------------------------------------------------------------
			//! 点のX・Y・Zがすべて有限かを調べる。
			//! @param [in] point 調べる点
			//! @retval true  すべて有限
			//! @retval false 無限か非数が含まれる
			//----------------------------------------------------------------------------
			bool IsFinitePoint(const Vector3& point) noexcept
			{
				return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
			}
		}

		//----------------------------------------------------------------------------
		//! 持っている物をすべて消し、組み立てる前の状態へ戻す。
		//! @detail A*の作業用の値も消す。寄せてよい距離の上限（SetMaxSnapDistanceの値）は残す。
		//----------------------------------------------------------------------------
		void NavMesh::Clear() noexcept
		{
			m_originX = 0.0f;
			m_originZ = 0.0f;
			m_cellSize = 1.0f;
			m_width = 0;
			m_depth = 0;
			m_height = 0.0f;
			m_walkableCellCount = 0;
			m_cellPolygons.clear();
			m_cellBlockHeights.clear();
			m_polygons.clear();
			m_portals.clear();
			m_searchNodes.clear();
			m_searchVisit = 0;
		}

		//----------------------------------------------------------------------------
		//! 始点・終点を通れる所へ寄せてよい距離の上限を設定する。
		//----------------------------------------------------------------------------
		void NavMesh::SetMaxSnapDistance(float distance) noexcept
		{
			if (std::isfinite(distance) && distance >= 0.0f) {
				m_maxSnapDistance = distance;
			}
		}

		//----------------------------------------------------------------------------
		//! ワールドの点(x, z)があるマスの番号を返す。
		//----------------------------------------------------------------------------
		int NavMesh::CellIndexAt(float x, float z) const noexcept
		{
			if (m_width <= 0 || m_depth <= 0 || !std::isfinite(x) || !std::isfinite(z)) {
				return -1;
			}
			const float cellX = std::floor((x - m_originX) / m_cellSize);
			const float cellZ = std::floor((z - m_originZ) / m_cellSize);
			if (cellX < 0.0f || cellZ < 0.0f ||
				cellX >= static_cast<float>(m_width) || cellZ >= static_cast<float>(m_depth)) {
				return -1;
			}
			return static_cast<int>(cellZ) * m_width + static_cast<int>(cellX);
		}

		//----------------------------------------------------------------------------
		//! 点がある長方形の番号を返す。
		//----------------------------------------------------------------------------
		int NavMesh::FindPolygon(const Vector3& point) const noexcept
		{
			const int cell = CellIndexAt(point.x, point.z);
			return cell >= 0 ? m_cellPolygons[static_cast<std::size_t>(cell)] : -1;
		}

		//----------------------------------------------------------------------------
		//! 点が通れる所（通れるマスの上）にあるかを調べる。
		//----------------------------------------------------------------------------
		bool NavMesh::IsWalkable(const Vector3& point) const noexcept
		{
			return FindPolygon(point) >= 0;
		}

		//----------------------------------------------------------------------------
		//! 長方形のワールドでの範囲（X・Z）を求める。
		//----------------------------------------------------------------------------
		void NavMesh::GetPolygonRect(const Polygon& polygon, Vector2& outMin, Vector2& outMax) const noexcept
		{
			outMin = Vector2(m_originX + static_cast<float>(polygon.MinX) * m_cellSize,
				m_originZ + static_cast<float>(polygon.MinZ) * m_cellSize);
			outMax = Vector2(m_originX + static_cast<float>(polygon.MaxX) * m_cellSize,
				m_originZ + static_cast<float>(polygon.MaxZ) * m_cellSize);
		}

		//----------------------------------------------------------------------------
		//! pointからmaxDistance以内で、いちばん近い通れる点を探す。
		//! @detail 見つけた点は、マスの縁から少し内側（SnapInsetRatio）へ離して置く。境目の上に置くと、どのマスか決まらないため。
		//----------------------------------------------------------------------------
		bool NavMesh::ClosestWalkable(const Vector3& point, float maxDistance, Vector3& outPoint) const
		{
			if (IsEmpty() || !IsFinitePoint(point) || !std::isfinite(maxDistance) || maxDistance < 0.0f) {
				return false;
			}
			if (IsWalkable(point)) {
				outPoint = point;
				return true;
			}
			// pointからmaxDistanceの四角に掛かるマスを調べ、マスの中でpointにいちばん近い点を比べる。
			const auto toCell = [this](float value, float origin, int count) {
				const float cell = std::floor((value - origin) / m_cellSize);
				return static_cast<int>(std::clamp(cell, 0.0f, static_cast<float>(count - 1)));
			};
			const int minX = toCell(point.x - maxDistance, m_originX, m_width);
			const int maxX = toCell(point.x + maxDistance, m_originX, m_width);
			const int minZ = toCell(point.z - maxDistance, m_originZ, m_depth);
			const int maxZ = toCell(point.z + maxDistance, m_originZ, m_depth);
			const float inset = m_cellSize * SnapInsetRatio;
			float bestDistanceSquared = maxDistance * maxDistance;
			bool found = false;
			for (int z = minZ; z <= maxZ; ++z) {
				for (int x = minX; x <= maxX; ++x) {
					if (m_cellPolygons[static_cast<std::size_t>(z * m_width + x)] < 0) {
						continue;
					}
					const float cellMinX = m_originX + static_cast<float>(x) * m_cellSize;
					const float cellMinZ = m_originZ + static_cast<float>(z) * m_cellSize;
					const Vector2 closest(
						std::clamp(point.x, cellMinX + inset, cellMinX + m_cellSize - inset),
						std::clamp(point.z, cellMinZ + inset, cellMinZ + m_cellSize - inset));
					const float distanceSquared = Vector2::DistanceSquared(closest, Vector2(point.x, point.z));
					if (distanceSquared <= bestDistanceSquared) {
						bestDistanceSquared = distanceSquared;
						outPoint = Vector3(closest.x, point.y, closest.y);
						found = true;
					}
				}
			}
			return found;
		}

		//----------------------------------------------------------------------------
		//! fromからtoへ、まっすぐ歩いて通れない所を通らずに行けるかを調べる。
		//! @detail 水平（X・Z）だけを見る。線分の上を細かくたどって調べる（たどり方は関数の中）。
		//----------------------------------------------------------------------------
		bool NavMesh::IsStraightWalkable(const Vector3& from, const Vector3& to) const
		{
			if (IsEmpty() || !IsFinitePoint(from) || !IsFinitePoint(to)) {
				return false;
			}
			// 境目の上の点は、隣のどちらかのマスが通れれば通れる（角を曲がる点はマスの縁の上に来る）。
			const float tolerance = m_cellSize * BoundaryToleranceRatio;
			const auto isWalkableNear = [this, tolerance](float x, float z) {
				for (const float offsetX : { -tolerance, tolerance }) {
					for (const float offsetZ : { -tolerance, tolerance }) {
						const int cell = CellIndexAt(x + offsetX, z + offsetZ);
						if (cell >= 0 && m_cellPolygons[static_cast<std::size_t>(cell)] >= 0) {
							return true;
						}
					}
				}
				return false;
			};
			const Vector2 start(from.x, from.z);
			const Vector2 end(to.x, to.z);
			if (!isWalkableNear(start.x, start.y) || !isWalkableNear(end.x, end.y)) {
				return false;
			}
			// 線分が通るマスを、端から順に1つずつたどる（マスの縦横の境目を越える所で次のマスへ移る）。
			// 線分がマスの中を通る区間ごとに、その区間の真ん中の点を調べる（境目に沿って通る区間は、隣のどちらかが通れれば通れる）。
			// 以前は線分の上を一定の間隔（マスの幅の1/4）の点で調べていたので、通れないマスの角を点と点の間でかすめると見落とし、
			// Enemyが柱の角をかすめて通れないマスへ1フレーム入る事があった（コマの長さで、かすめるかどうかが変わった）。
			const float gridStartX = (start.x - m_originX) / m_cellSize;
			const float gridStartZ = (start.y - m_originZ) / m_cellSize;
			const float gridDeltaX = (end.x - start.x) / m_cellSize;
			const float gridDeltaZ = (end.y - start.y) / m_cellSize;
			const float length = Vector2::Distance(start, end);
			// 次の縦の境目（x）・横の境目（z）を越える所までの割合と、境目1つぶん進む割合。動かない向きは越えない。
			const auto firstCrossing = [](float position, float delta) {
				if (delta > 0.0f) {
					return (std::floor(position) + 1.0f - position) / delta;
				}
				if (delta < 0.0f) {
					return (position - std::ceil(position) + 1.0f) / -delta;
				}
				return std::numeric_limits<float>::infinity();
			};
			float nextX = firstCrossing(gridStartX, gridDeltaX);
			float nextZ = firstCrossing(gridStartZ, gridDeltaZ);
			const float stepX = gridDeltaX != 0.0f ? 1.0f / std::abs(gridDeltaX) : std::numeric_limits<float>::infinity();
			const float stepZ = gridDeltaZ != 0.0f ? 1.0f / std::abs(gridDeltaZ) : std::numeric_limits<float>::infinity();
			// 越える境目の数より多くは回らない（計算の誤差で止まらなくなるのを防ぐ）。
			const int maxCrossings = static_cast<int>(std::ceil(std::abs(gridDeltaX)) + std::ceil(std::abs(gridDeltaZ))) + 2;
			float enter = 0.0f;
			for (int crossing = 0; crossing <= maxCrossings && enter < 1.0f; ++crossing) {
				const float exit = (std::min)({ nextX, nextZ, 1.0f });
				// マスの角だけに触れる区間（長さがほとんど無い）は、境目の上の点と同じく、隣のマスで足りる。
				if ((exit - enter) * length > tolerance) {
					const Vector2 middle = Vector2::Lerp(start, end, (enter + exit) * 0.5f);
					if (!isWalkableNear(middle.x, middle.y)) {
						return false;
					}
				}
				// 縦と横の境目を同時に越える（マスの頂点を通る）時は、両方を進める。
				if (nextX <= exit) {
					nextX += stepX;
				}
				if (nextZ <= exit) {
					nextZ += stepZ;
				}
				enter = exit;
			}
			return true;
		}

		//----------------------------------------------------------------------------
		//! fromからtoまでの経路を求める。
		//! @detail 長方形の上でA*を行い、通った出入口の並びから、角だけで曲がる折れ線を作る（ファンネル。StringPull）。
		//----------------------------------------------------------------------------
		bool NavMesh::FindPath(const Vector3& from, const Vector3& to, std::vector<Vector3>& outPoints) const
		{
			outPoints.clear();
			Vector3 start;
			Vector3 goal;
			if (!ClosestWalkable(from, m_maxSnapDistance, start) || !ClosestWalkable(to, m_maxSnapDistance, goal)) {
				return false;
			}
			const int startPolygon = FindPolygon(start);
			const int goalPolygon = FindPolygon(goal);
			if (startPolygon < 0 || goalPolygon < 0) {
				return false;
			}
			const Vector2 start2(start.x, start.z);
			const Vector2 goal2(goal.x, goal.z);
			if (startPolygon == goalPolygon) {
				// 同じ長方形（凸）の中なら、まっすぐ行ける。
				outPoints.push_back(Vector3(goal.x, from.y, goal.z));
				return true;
			}

			// 長方形の上のA*。各長方形へは、出入口の上で手前の点にいちばん近い所から入ったとして長さを測る。
			if (m_searchNodes.size() != m_polygons.size()) {
				m_searchNodes.assign(m_polygons.size(), SearchNode{});
				m_searchVisit = 0;
			}
			if (++m_searchVisit == 0) {
				for (SearchNode& node : m_searchNodes) {
					node.Visit = 0;
				}
				m_searchVisit = 1;
			}
			using OpenEntry = std::pair<float, int>;
			std::priority_queue<OpenEntry, std::vector<OpenEntry>, std::greater<OpenEntry>> open;
			{
				SearchNode& node = m_searchNodes[static_cast<std::size_t>(startPolygon)];
				node.Visit = m_searchVisit;
				node.Cost = 0.0f;
				node.Total = Vector2::Distance(start2, goal2);
				node.Parent = -1;
				node.Position = start2;
				node.IsClosed = false;
				open.push({ node.Total, startPolygon });
			}
			bool isFound = false;
			while (!open.empty()) {
				const OpenEntry entry = open.top();
				open.pop();
				SearchNode& node = m_searchNodes[static_cast<std::size_t>(entry.second)];
				if (node.IsClosed || entry.first > node.Total) {
					continue;
				}
				node.IsClosed = true;
				if (entry.second == goalPolygon) {
					isFound = true;
					break;
				}
				const Polygon& polygon = m_polygons[static_cast<std::size_t>(entry.second)];
				for (std::uint32_t index = 0; index < polygon.PortalCount; ++index) {
					const Portal& portal = m_portals[polygon.FirstPortal + index];
					SearchNode& next = m_searchNodes[portal.Neighbor];
					if (next.Visit != m_searchVisit) {
						next.Visit = m_searchVisit;
						next.Cost = (std::numeric_limits<float>::max)();
						next.IsClosed = false;
					}
					if (next.IsClosed) {
						continue;
					}
					const Vector2 entryPoint = ClosestPointOnSegment(portal.Start, portal.End, node.Position);
					const float cost = node.Cost + Vector2::Distance(node.Position, entryPoint);
					if (cost < next.Cost) {
						next.Cost = cost;
						next.Total = cost + Vector2::Distance(entryPoint, goal2);
						next.Parent = entry.second;
						next.Position = entryPoint;
						open.push({ next.Total, static_cast<int>(portal.Neighbor) });
					}
				}
			}
			if (!isFound) {
				return false;
			}

			// 終点の長方形から親をたどって、通る長方形の並びを作る。
			std::vector<int> corridor;
			for (int polygon = goalPolygon; polygon >= 0; polygon = m_searchNodes[static_cast<std::size_t>(polygon)].Parent) {
				corridor.push_back(polygon);
				if (corridor.size() > m_polygons.size()) {
					return false;	// 親のつながりが輪になっている（起きないはず）
				}
			}
			std::reverse(corridor.begin(), corridor.end());
			StringPull(corridor, start2, goal2, from.y, outPoints);
			return !outPoints.empty();
		}

		//----------------------------------------------------------------------------
		//! fromから、maxDistance以内の長方形すべてへの長さを、長方形の上のダイクストラで求める。
		//! @detail A*と同じ測り方（出入口の上で、手前の点にいちばん近い所から入る）をする。
		//! 何人ものEnemyの行き先の候補を比べる時に、経路を1本ずつ引かずに済む。
		//! costScaleの倍率は、有限でなければ1、1より小さければ1にそろえてoutField.Scaleへ写す。
		//----------------------------------------------------------------------------
		bool NavMesh::ComputeDistanceField(const Vector3& from, float maxDistance, DistanceField& outField,
			const std::vector<float>* costScale) const
		{
			constexpr float Infinite = (std::numeric_limits<float>::max)();
			outField.IsValid = false;
			outField.StartPolygon = -1;
			outField.Cost.assign(m_polygons.size(), Infinite);
			outField.Entry.assign(m_polygons.size(), Vector2::Zero);
			outField.Scale.clear();
			if (costScale && costScale->size() == m_polygons.size()) {
				outField.Scale = *costScale;
				for (float& scale : outField.Scale) {
					scale = std::isfinite(scale) ? (std::max)(scale, 1.0f) : 1.0f;
				}
			}
			const auto scaleOf = [&outField](std::size_t polygon) {
				return outField.Scale.empty() ? 1.0f : outField.Scale[polygon];
			};
			Vector3 start;
			if (!std::isfinite(maxDistance) && maxDistance != Infinite) {
				maxDistance = Infinite;
			}
			if (!ClosestWalkable(from, m_maxSnapDistance, start)) {
				return false;
			}
			const int startPolygon = FindPolygon(start);
			if (startPolygon < 0) {
				return false;
			}
			outField.IsValid = true;
			outField.StartPolygon = startPolygon;
			outField.Start = Vector2(start.x, start.z);
			outField.Cost[static_cast<std::size_t>(startPolygon)] = 0.0f;
			outField.Entry[static_cast<std::size_t>(startPolygon)] = outField.Start;

			// 長さの短い順に広げる。同じ長さなら番号の小さい順（std::pairの比べ方）で、毎回同じ結果になる。
			using OpenEntry = std::pair<float, int>;
			std::priority_queue<OpenEntry, std::vector<OpenEntry>, std::greater<OpenEntry>> open;
			open.push({ 0.0f, startPolygon });
			while (!open.empty()) {
				const OpenEntry entry = open.top();
				open.pop();
				const std::size_t current = static_cast<std::size_t>(entry.second);
				if (entry.first > outField.Cost[current]) {
					continue;	// もっと短く入れると分かった後の、古い候補
				}
				const Vector2 position = outField.Entry[current];
				const Polygon& polygon = m_polygons[current];
				for (std::uint32_t index = 0; index < polygon.PortalCount; ++index) {
					const Portal& portal = m_portals[polygon.FirstPortal + index];
					const Vector2 entryPoint = ClosestPointOnSegment(portal.Start, portal.End, position);
					// 入った点から出入口までは、今の長方形の中を進む。
					const float cost = entry.first + Vector2::Distance(position, entryPoint) * scaleOf(current);
					if (cost < outField.Cost[portal.Neighbor] && cost <= maxDistance) {
						outField.Cost[portal.Neighbor] = cost;
						outField.Entry[portal.Neighbor] = entryPoint;
						open.push({ cost, static_cast<int>(portal.Neighbor) });
					}
				}
			}
			return true;
		}

		//----------------------------------------------------------------------------
		//! fieldの始点からpointまでの長さを返す。
		//! @detail pointの長方形へは、隣の長方形それぞれの入った点からpointへの線が出入口を横切る所を通ったとして、いちばん短い物を採る
		//! （入る点を行き先に合わせて選び直すので、広い部屋の奥の点でも長く出過ぎない）。
		//----------------------------------------------------------------------------
		float NavMesh::GetFieldDistance(const DistanceField& field, const Vector3& point) const
		{
			constexpr float Infinite = (std::numeric_limits<float>::max)();
			if (!field.IsValid || field.Cost.size() != m_polygons.size()) {
				return Infinite;
			}
			Vector3 snapped;
			if (!ClosestWalkable(point, m_maxSnapDistance, snapped)) {
				return Infinite;
			}
			const int polygon = FindPolygon(snapped);
			if (polygon < 0) {
				return Infinite;
			}
			const Vector2 point2(snapped.x, snapped.z);
			const auto scaleOf = [&field](std::size_t index) {
				return field.Scale.empty() ? 1.0f : field.Scale[index];
			};
			const std::size_t index = static_cast<std::size_t>(polygon);
			// 長方形は凸なので、入った点（始点の長方形なら始点）からはまっすぐ行ける。
			if (polygon == field.StartPolygon) {
				return Vector2::Distance(field.Start, point2) * scaleOf(index);
			}
			float best = field.Cost[index] == Infinite
				? Infinite
				: field.Cost[index] + Vector2::Distance(field.Entry[index], point2) * scaleOf(index);
			// 隣の長方形の入った点から、出入口を通ってpointへ（隣も凸なので、入った点から出入口まではまっすぐ行ける）。
			// 出入口は軸に沿っているので、入った点→pointの線が出入口の線を横切る所を、出入口の両端の内側へ収めて通る。
			const Polygon& target = m_polygons[index];
			for (std::uint32_t portalIndex = 0; portalIndex < target.PortalCount; ++portalIndex) {
				const Portal& portal = m_portals[target.FirstPortal + portalIndex];
				const float neighborCost = field.Cost[portal.Neighbor];
				if (neighborCost == Infinite) {
					continue;
				}
				const Vector2 from = portal.Neighbor == static_cast<std::uint32_t>(field.StartPolygon)
					? field.Start
					: field.Entry[portal.Neighbor];
				Vector2 crossing;
				const bool alongX = std::fabs(portal.End.y - portal.Start.y) <= std::fabs(portal.End.x - portal.Start.x);
				const float lineFrom = alongX ? from.y : from.x;
				const float lineTo = alongX ? point2.y : point2.x;
				const float linePosition = alongX ? portal.Start.y : portal.Start.x;
				if (std::fabs(lineTo - lineFrom) > 1.0e-6f) {
					const float ratio = std::clamp((linePosition - lineFrom) / (lineTo - lineFrom), 0.0f, 1.0f);
					crossing = from + (point2 - from) * ratio;
				}
				else {
					crossing = point2;
				}
				crossing = ClosestPointOnSegment(portal.Start, portal.End, crossing);
				const float cost = neighborCost + Vector2::Distance(from, crossing) * scaleOf(portal.Neighbor) +
					Vector2::Distance(crossing, point2) * scaleOf(index);
				best = (std::min)(best, cost);
			}
			return best;
		}

		//----------------------------------------------------------------------------
		//! 長方形の番号の並び（A*の結果）と始点・終点から、角だけで曲がる折れ線を作る。
		//! @detail 並びの隣どうしをつなぐ出入口が見つからない所は飛ばす。
		//----------------------------------------------------------------------------
		void NavMesh::StringPull(const std::vector<int>& corridor, const Vector2& start, const Vector2& goal,
			float height, std::vector<Vector3>& outPoints) const
		{
			// 通る出入口を、進む向きから見た左右の端の組にする。最初は始点、最後は終点（幅0の出入口）。
			struct Gate {
				Vector2 Left;
				Vector2 Right;
			};
			std::vector<Gate> gates;
			gates.reserve(corridor.size() + 1);
			gates.push_back({ start, start });
			for (std::size_t index = 0; index + 1 < corridor.size(); ++index) {
				const Polygon& polygon = m_polygons[static_cast<std::size_t>(corridor[index])];
				const Portal* found = nullptr;
				for (std::uint32_t portalIndex = 0; portalIndex < polygon.PortalCount; ++portalIndex) {
					const Portal& portal = m_portals[polygon.FirstPortal + portalIndex];
					if (static_cast<int>(portal.Neighbor) == corridor[index + 1]) {
						found = &portal;
						break;
					}
				}
				if (!found) {
					continue;
				}
				// 出る向きから見て左（X・Zの平面で反時計回りの側）にある端を左とする。
				const Vector2 middle = (found->Start + found->End) * 0.5f;
				if (Cross(found->Outward, found->Start - middle) > 0.0f) {
					gates.push_back({ found->Start, found->End });
				}
				else {
					gates.push_back({ found->End, found->Start });
				}
			}
			gates.push_back({ goal, goal });

			// ファンネル（糸を引く要領）。始点を頂点に、出入口を順に通しながら左右の端で漏斗を狭め、
			// 片側がもう片側を越えたら、その端を曲がる角として頂点を移す。
			const auto emit = [&](const Vector2& point) {
				outPoints.push_back(Vector3(point.x, height, point.y));
			};
			Vector2 apex = start;
			Vector2 left = gates[0].Left;
			Vector2 right = gates[0].Right;
			std::size_t apexIndex = 0;
			std::size_t leftIndex = 0;
			std::size_t rightIndex = 0;
			// 頂点を移すと、その出入口から数え直す。頂点は必ず前へ進むが、念のため回る回数に上限を置く。
			std::size_t guard = gates.size() * gates.size() + 16;
			for (std::size_t index = 1; index < gates.size() && guard > 0; ++index, --guard) {
				const Vector2& nextLeft = gates[index].Left;
				const Vector2& nextRight = gates[index].Right;

				// 右の端を寄せる。
				if (TriArea2(apex, right, nextRight) <= 0.0f) {
					if (IsSamePoint(apex, right) || TriArea2(apex, left, nextRight) > 0.0f) {
						right = nextRight;
						rightIndex = index;
					}
					else {
						// 右が左を越えた。左の端が曲がる角になる。
						emit(left);
						apex = left;
						apexIndex = leftIndex;
						left = apex;
						right = apex;
						leftIndex = apexIndex;
						rightIndex = apexIndex;
						index = apexIndex;
						continue;
					}
				}

				// 左の端を寄せる。
				if (TriArea2(apex, left, nextLeft) >= 0.0f) {
					if (IsSamePoint(apex, left) || TriArea2(apex, right, nextLeft) < 0.0f) {
						left = nextLeft;
						leftIndex = index;
					}
					else {
						// 左が右を越えた。右の端が曲がる角になる。
						emit(right);
						apex = right;
						apexIndex = rightIndex;
						left = apex;
						right = apex;
						leftIndex = apexIndex;
						rightIndex = apexIndex;
						index = apexIndex;
						continue;
					}
				}
			}
			// 最後は終点。
			if (outPoints.empty() || !IsSamePoint(Vector2(outPoints.back().x, outPoints.back().z), goal)) {
				emit(goal);
			}
		}
	} // namespace Navigation
} // namespace Engine
