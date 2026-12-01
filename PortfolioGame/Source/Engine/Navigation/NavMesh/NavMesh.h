#pragma once

#include <cstdint>
#include <vector>

#include "../../Utility/CommonTypes.h"

namespace Engine {
	namespace Navigation {
		class NavMeshBuilder;

		// 平らな床の上を歩く者のための、通れる範囲（ナビゲーションメッシュ）と経路の問い合わせ。
		// 床を一辺CellSizeのマス目に分けて、通れるマス（歩く者の中心が置ける所）を、軸に沿った長方形（凸多角形）へまとめて持つ。
		// 隣り合う長方形は、共有する辺の重なり（出入口＝ポータル）でつながる。組み立てはNavMeshBuilderが行う。
		// 高さは1つの床の高さだけを持ち、問い合わせの点は水平（X・Z）だけを見る。
		class NavMesh {
		public:
			// 通れる長方形。マスの範囲は [Min, Max)（Maxのマスは含まない）。
			struct Polygon {
				int MinX = 0;
				int MinZ = 0;
				int MaxX = 0;
				int MaxZ = 0;
				std::uint32_t FirstPortal = 0;	// m_portalsの、この長方形から出る出入口の先頭
				std::uint32_t PortalCount = 0;
			};

			// 長方形から隣の長方形への出入口。共有する辺の重なりを、両端から少し内側へ縮めた線分（ワールドのX・Z）。
			struct Portal {
				std::uint32_t Neighbor = 0;
				Vector2 Start = Vector2::Zero;	// 辺に沿って小さい側の端
				Vector2 End = Vector2::Zero;	// 辺に沿って大きい側の端
				// 自分から隣へ出る向き（軸に沿った単位ベクトル。X・Z）。
				Vector2 Outward = Vector2::Zero;
			};

			// 1点から、つながった長方形それぞれへの長さ（ComputeDistanceFieldの結果）。並びはGetPolygonsと同じ。
			struct DistanceField {
				bool IsValid = false;
				int StartPolygon = -1;
				Vector2 Start = Vector2::Zero;		// 始点（寄せた後。X・Z）
				std::vector<float> Cost;			// その長方形へ入った点までの長さ。届かない・打ち切った所は無限
				std::vector<Vector2> Entry;			// その長方形へ入った点（X・Z）
				std::vector<float> Scale;			// 長方形ごとの長さの倍率（空ならすべて1）
			};

			NavMesh() = default;

			// 何も持っていない（組み立てていない・床が無い）か。
			bool IsEmpty() const noexcept { return m_polygons.empty(); }
			void Clear() noexcept;

			// 経路の始点・終点が通れない所にある時に、通れる所へ寄せてよい距離の上限。これより遠ければ経路は無い。
			void SetMaxSnapDistance(float distance) noexcept;
			float GetMaxSnapDistance() const noexcept { return m_maxSnapDistance; }

			// 点が通れる所（通れるマスの上）にあるか。水平だけを見る。
			bool IsWalkable(const Vector3& point) const noexcept;
			// pointからmaxDistance以内で、いちばん近い通れる点。pointが通れればそのまま。見つからなければfalse。
			// 返す点の高さはpointのまま。
			bool ClosestWalkable(const Vector3& point, float maxDistance, Vector3& outPoint) const;
			// fromからtoへ、まっすぐ歩いて通れない所を通らずに行けるか（線分の上を細かくたどって調べる）。
			bool IsStraightWalkable(const Vector3& from, const Vector3& to) const;

			// fromからtoまでの経路。長方形の上でA*を行い、通った出入口の並びから、角だけで曲がる折れ線を作る（ファンネル）。
			// outPointsへ、始点を含まず、曲がる角と終点を順に入れる（まっすぐ行ければ終点の1つだけ）。
			// 始点・終点が通れない所にあれば、GetMaxSnapDistance以内のいちばん近い通れる点へ寄せる（終点が寄った時は、
			// 最後の点が寄せた点になり、toとは違う）。寄せられない・つながっていなければfalseで、outPointsは空。
			// 点の高さは、始点の高さにそろえる。
			bool FindPath(const Vector3& from, const Vector3& to, std::vector<Vector3>& outPoints) const;

			// fromから、maxDistance以内の長方形すべてへの長さを、長方形の上のダイクストラで求める（A*と同じ測り方：
			// 出入口の上で、手前の点にいちばん近い所から入る）。何人もの警備兵の行き先の候補を比べる時に、経路を1本ずつ引かずに済む。
			// fromが通れない所なら寄せる。寄せられなければfalse（outFieldは無効）。
			// costScaleを渡すと、長方形の中を進む長さにその倍率（1以上。並びはGetPolygonsと同じ）を掛ける（仲間の通る道を避ける時に使う）。
			bool ComputeDistanceField(const Vector3& from, float maxDistance, DistanceField& outField,
				const std::vector<float>* costScale = nullptr) const;
			// fieldの始点からpoint（通れなければ寄せる）までの長さ。届かない・打ち切った所・寄せられない時は無限。
			// pointの長方形へは、隣の長方形それぞれの入った点からpointへの線が出入口を横切る所を通ったとして、いちばん短い物を採る
			// （入る点を行き先に合わせて選び直すので、広い部屋の奥の点でも長く出過ぎない）。
			float GetFieldDistance(const DistanceField& field, const Vector3& point) const;

			// 調べる・描くための値。
			float GetCellSize() const noexcept { return m_cellSize; }
			float GetHeight() const noexcept { return m_height; }
			int GetWidth() const noexcept { return m_width; }
			int GetDepth() const noexcept { return m_depth; }
			std::size_t GetWalkableCellCount() const noexcept { return m_walkableCellCount; }
			const std::vector<Polygon>& GetPolygons() const noexcept { return m_polygons; }
			const std::vector<Portal>& GetPortals() const noexcept { return m_portals; }
			// 長方形のワールドでの範囲（X・Z）。
			void GetPolygonRect(const Polygon& polygon, Vector2& outMin, Vector2& outMax) const noexcept;
			// 点がある長方形の番号。通れない所なら-1。
			int FindPolygon(const Vector3& point) const noexcept;
			// マス目の-X・-Zの角（ワールド）と、マス(x, z)が通れるか（範囲の外は通れない）。部屋の見分け（NavMeshRegions）が使う。
			float GetOriginX() const noexcept { return m_originX; }
			float GetOriginZ() const noexcept { return m_originZ; }
			bool IsCellWalkable(int x, int z) const noexcept
			{
				return x >= 0 && z >= 0 && x < m_width && z < m_depth &&
					m_cellPolygons[static_cast<std::size_t>(z) * static_cast<std::size_t>(m_width) + static_cast<std::size_t>(x)] >= 0;
			}
			// マス(x, z)を塞いだ物のうち一番高い上面の、床からの高さ。障害物で塞がれていない・床が無い・範囲の外は0。
			// 物陰の高さ（しゃがめば隠れるか、立っても隠れるか）を見分けるのに使う。
			float GetCellBlockHeight(int x, int z) const noexcept
			{
				if (x < 0 || z < 0 || x >= m_width || z >= m_depth || m_cellBlockHeights.empty()) {
					return 0.0f;
				}
				return m_cellBlockHeights[static_cast<std::size_t>(z) * static_cast<std::size_t>(m_width) + static_cast<std::size_t>(x)];
			}

		private:
			friend class NavMeshBuilder;

			// マスの番号。範囲の外なら-1。
			int CellIndexAt(float x, float z) const noexcept;
			// 長方形の番号の並び（A*の結果）と始点・終点から、角だけで曲がる折れ線を作る。
			void StringPull(const std::vector<int>& corridor, const Vector2& start, const Vector2& goal,
				float height, std::vector<Vector3>& outPoints) const;

			float m_originX = 0.0f;		// マス目の-X・-Zの角
			float m_originZ = 0.0f;
			float m_cellSize = 1.0f;
			int m_width = 0;			// Xのマスの数
			int m_depth = 0;			// Zのマスの数
			float m_height = 0.0f;		// 床の高さ
			float m_maxSnapDistance = 75.0f;
			std::size_t m_walkableCellCount = 0;
			std::vector<int> m_cellPolygons;	// マスごとの長方形の番号。通れないマスは-1
			std::vector<float> m_cellBlockHeights;	// マスごとの塞いだ物の高さ（床から）。塞がれていなければ0
			std::vector<Polygon> m_polygons;
			std::vector<Portal> m_portals;

			// A*の作業用（問い合わせごとに作り直さないよう持ち回る。1本のスレッドからだけ使う）。
			struct SearchNode {
				float Cost = 0.0f;			// 始点からここまでの長さ
				float Total = 0.0f;			// Cost ＋ 終点までの見込み
				int Parent = -1;
				Vector2 Position = Vector2::Zero;	// この長方形へ入った点
				std::uint32_t Visit = 0;	// この問い合わせで触れたか（m_searchVisitと同じなら触れた）
				bool IsClosed = false;
			};
			mutable std::vector<SearchNode> m_searchNodes;
			mutable std::uint32_t m_searchVisit = 0;
		};
	} // namespace Navigation
} // namespace Engine
