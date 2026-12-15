//! @file NavMesh.h
//! @brief 平らな床の通れる範囲（ナビゲーションメッシュ）と、経路の問い合わせを持つNavMesh

#pragma once

#include <cstdint>
#include <vector>

#include "../../Utility/CommonTypes.h"

namespace Engine {
	namespace Navigation {
		class NavMeshBuilder;

		//! 平らな床の上を歩く者のための、通れる範囲（ナビゲーションメッシュ）と経路の問い合わせ。
		//! @detail 床を一辺CellSizeのマス目に分けて、通れるマス（歩く者の中心が置ける所）を、軸に沿った長方形（凸多角形）へまとめて持つ。
		//! 隣り合う長方形は、共有する辺の重なり（出入口＝ポータル）でつながる。組み立てはNavMeshBuilderが行う。
		//! 高さは1つの床の高さだけを持ち、問い合わせの点は水平（X・Z）だけを見る。
		class NavMesh {
		public:
			//! 通れる長方形。
			//! @detail マスの範囲は Min 以上 Max 未満（Maxのマスは含まない）。
			struct Polygon {
				int MinX = 0;					//!< Xのマスの範囲の始め（含む）
				int MinZ = 0;					//!< Zのマスの範囲の始め（含む）
				int MaxX = 0;					//!< Xのマスの範囲の終わり（含まない）
				int MaxZ = 0;					//!< Zのマスの範囲の終わり（含まない）
				std::uint32_t FirstPortal = 0;	//!< m_portalsの、この長方形から出る出入口の先頭
				std::uint32_t PortalCount = 0;	//!< この長方形から出る出入口の数
			};

			//! 長方形から隣の長方形への出入口。
			//! @detail 共有する辺の重なりを、両端から少し内側へ縮めた線分（ワールドのX・Z）。
			struct Portal {
				std::uint32_t Neighbor = 0;		//!< 隣の長方形の番号
				Vector2 Start = Vector2::Zero;	//!< 辺に沿って小さい側の端
				Vector2 End = Vector2::Zero;	//!< 辺に沿って大きい側の端
				//! 自分から隣へ出る向き（軸に沿った単位ベクトル。X・Z）。
				Vector2 Outward = Vector2::Zero;
			};

			//! 1点から、つながった長方形それぞれへの長さ（ComputeDistanceFieldの結果）。
			//! @detail 並びはGetPolygonsと同じ。
			struct DistanceField {
				bool IsValid = false;				//!< 求められたか（始点を通れる所へ寄せられたか）
				int StartPolygon = -1;				//!< 始点がある長方形の番号
				Vector2 Start = Vector2::Zero;		//!< 始点（寄せた後。X・Z）
				std::vector<float> Cost;			//!< その長方形へ入った点までの長さ。届かない・打ち切った所は無限
				std::vector<Vector2> Entry;			//!< その長方形へ入った点（X・Z）
				std::vector<float> Scale;			//!< 長方形ごとの長さの倍率（空ならすべて1）
			};

			NavMesh() = default;

			//! 何も持っていない（組み立てていない・床が無い）かを返す。
			//! @retval true  長方形を1つも持っていない
			//! @retval false 通れる範囲を持っている
			bool IsEmpty() const noexcept { return m_polygons.empty(); }
			//  持っている物をすべて消し、組み立てる前の状態へ戻す。
			void Clear() noexcept;

			//  始点・終点を通れる所へ寄せてよい距離の上限を設定する。
			//! @param [in] distance 寄せてよい距離の上限。始点・終点が通れない所にあり、これより遠ければ経路は無い。有限でない・負なら何もしない
			void SetMaxSnapDistance(float distance) noexcept;
			//! 始点・終点を通れる所へ寄せてよい距離の上限を返す。
			//! @return 寄せてよい距離の上限
			float GetMaxSnapDistance() const noexcept { return m_maxSnapDistance; }

			//  点が通れる所（通れるマスの上）にあるかを調べる。
			//! @param [in] point 調べる点。水平（X・Z）だけを見る
			//! @retval true  通れるマスの上にある
			//! @retval false 通れない所・マス目の範囲の外にある
			bool IsWalkable(const Vector3& point) const noexcept;
			//  pointからmaxDistance以内で、いちばん近い通れる点を探す。
			//! @param [in]  point       探す元の点
			//! @param [in]  maxDistance 探す距離の上限
			//! @param [out] outPoint    見つけた点。pointが通れればそのまま。高さはpointのまま
			//! @retval true  見つけた
			//! @retval false 見つからなかった（何も持っていない・値が有限でない時も）
			bool ClosestWalkable(const Vector3& point, float maxDistance, Vector3& outPoint) const;
			//  fromからtoへ、まっすぐ歩いて通れない所を通らずに行けるかを調べる。
			//! @param [in] from 始点
			//! @param [in] to   終点
			//! @retval true  まっすぐ行ける
			//! @retval false 途中で通れないマスを通る（始点・終点が通れない時も）
			bool IsStraightWalkable(const Vector3& from, const Vector3& to) const;

			//  fromからtoまでの経路を求める。
			//! @param [in]  from      始点。通れない所にあれば、GetMaxSnapDistance以内のいちばん近い通れる点へ寄せる
			//! @param [in]  to        終点。通れない所にあれば同じく寄せる（寄った時は、最後の点が寄せた点になり、toとは違う）
			//! @param [out] outPoints 始点を含まず、曲がる角と終点を順に入れる（まっすぐ行ければ終点の1つだけ）。点の高さは、始点の高さにそろえる
			//! @retval true  経路が見つかった
			//! @retval false 寄せられない・つながっていない。outPointsは空
			bool FindPath(const Vector3& from, const Vector3& to, std::vector<Vector3>& outPoints) const;

			//  fromから、maxDistance以内の長方形すべてへの長さを、長方形の上のダイクストラで求める。
			//! @param [in]  from        始点。通れない所なら寄せる
			//! @param [in]  maxDistance これより長い所へは広げない（打ち切った所は無限）。有限でなければ打ち切らない
			//! @param [out] outField    求めた長さ
			//! @param [in]  costScale   長方形の中を進む長さに掛ける倍率（1以上。並びはGetPolygonsと同じ）。仲間の通る道を避ける時に使う。無ければnullptr
			//! @retval true  求めた
			//! @retval false 始点を寄せられなかった（outFieldは無効）
			bool ComputeDistanceField(const Vector3& from, float maxDistance, DistanceField& outField,
				const std::vector<float>* costScale = nullptr) const;
			//  fieldの始点からpointまでの長さを返す。
			//! @param [in] field ComputeDistanceFieldで求めた長さ
			//! @param [in] point 行き先。通れなければ寄せる
			//! @return 始点からpointまでの長さ。届かない・打ち切った所・寄せられない時は無限
			float GetFieldDistance(const DistanceField& field, const Vector3& point) const;

			//--------------------------------------------------------------
			//! @name 調べる・描くための値
			//--------------------------------------------------------------
			//!@{

			//! マスの一辺の長さを返す。
			//! @return マスの一辺の長さ（ワールド単位）
			float GetCellSize() const noexcept { return m_cellSize; }
			//! 床の高さを返す。
			//! @return 床の高さ（ワールドのY）
			float GetHeight() const noexcept { return m_height; }
			//! Xのマスの数を返す。
			//! @return Xのマスの数
			int GetWidth() const noexcept { return m_width; }
			//! Zのマスの数を返す。
			//! @return Zのマスの数
			int GetDepth() const noexcept { return m_depth; }
			//! 通れるマスの数を返す。
			//! @return 通れるマスの数
			std::size_t GetWalkableCellCount() const noexcept { return m_walkableCellCount; }
			//! 通れる長方形の一覧を返す。
			//! @return 通れる長方形の一覧
			const std::vector<Polygon>& GetPolygons() const noexcept { return m_polygons; }
			//! 出入口の一覧を返す。
			//! @return 出入口の一覧（長方形ごとに、FirstPortalから PortalCount 個が並ぶ）
			const std::vector<Portal>& GetPortals() const noexcept { return m_portals; }

			//!@}

			//  長方形のワールドでの範囲（X・Z）を求める。
			//! @param [in]  polygon 長方形
			//! @param [out] outMin  範囲の-X・-Zの角（X・Z）
			//! @param [out] outMax  範囲の+X・+Zの角（X・Z）
			void GetPolygonRect(const Polygon& polygon, Vector2& outMin, Vector2& outMax) const noexcept;
			//  点がある長方形の番号を返す。
			//! @param [in] point 調べる点。水平（X・Z）だけを見る
			//! @return 長方形の番号。通れない所なら-1
			int FindPolygon(const Vector3& point) const noexcept;
			//! マス目の-Xの角（ワールドのX）を返す。
			//! @detail 部屋の見分け（NavMeshRegions）が使う。
			//! @return マス目の-Xの角
			float GetOriginX() const noexcept { return m_originX; }
			//! マス目の-Zの角（ワールドのZ）を返す。
			//! @detail 部屋の見分け（NavMeshRegions）が使う。
			//! @return マス目の-Zの角
			float GetOriginZ() const noexcept { return m_originZ; }
			//! マス(x, z)が通れるかを返す。
			//! @detail 部屋の見分け（NavMeshRegions）が使う。
			//! @param [in] x Xのマスの番号
			//! @param [in] z Zのマスの番号
			//! @retval true  通れる
			//! @retval false 通れない・範囲の外
			bool IsCellWalkable(int x, int z) const noexcept
			{
				return x >= 0 && z >= 0 && x < m_width && z < m_depth &&
					m_cellPolygons[static_cast<std::size_t>(z) * static_cast<std::size_t>(m_width) + static_cast<std::size_t>(x)] >= 0;
			}
			//! マス(x, z)を塞いだ物のうち一番高い上面の、床からの高さを返す。
			//! @detail 物陰の高さ（しゃがめば隠れるか、立っても隠れるか）を見分けるのに使う。
			//! @param [in] x Xのマスの番号
			//! @param [in] z Zのマスの番号
			//! @return 床からの高さ。障害物で塞がれていない・床が無い・範囲の外は0
			float GetCellBlockHeight(int x, int z) const noexcept
			{
				if (x < 0 || z < 0 || x >= m_width || z >= m_depth || m_cellBlockHeights.empty()) {
					return 0.0f;
				}
				return m_cellBlockHeights[static_cast<std::size_t>(z) * static_cast<std::size_t>(m_width) + static_cast<std::size_t>(x)];
			}

		private:
			friend class NavMeshBuilder;

			//  ワールドの点(x, z)があるマスの番号を返す。
			//! @param [in] x ワールドのX
			//! @param [in] z ワールドのZ
			//! @return マスの番号。範囲の外・値が有限でない時は-1
			int CellIndexAt(float x, float z) const noexcept;
			//  長方形の番号の並び（A*の結果）と始点・終点から、角だけで曲がる折れ線を作る。
			//! @param [in]  corridor  通る長方形の番号の並び（始点の長方形から終点の長方形まで）
			//! @param [in]  start     始点（X・Z）
			//! @param [in]  goal      終点（X・Z）
			//! @param [in]  height    入れる点の高さ
			//! @param [out] outPoints 始点を含まず、曲がる角と終点を順に足す
			void StringPull(const std::vector<int>& corridor, const Vector2& start, const Vector2& goal,
				float height, std::vector<Vector3>& outPoints) const;

			float m_originX = 0.0f;					//!< マス目の-Xの角（ワールドのX）
			float m_originZ = 0.0f;					//!< マス目の-Zの角（ワールドのZ）
			float m_cellSize = 1.0f;				//!< マスの一辺の長さ
			int m_width = 0;						//!< Xのマスの数
			int m_depth = 0;						//!< Zのマスの数
			float m_height = 0.0f;					//!< 床の高さ
			float m_maxSnapDistance = 75.0f;		//!< 始点・終点を通れる所へ寄せてよい距離の上限
			std::size_t m_walkableCellCount = 0;	//!< 通れるマスの数
			std::vector<int> m_cellPolygons;		//!< マスごとの長方形の番号。通れないマスは-1
			std::vector<float> m_cellBlockHeights;	//!< マスごとの塞いだ物の高さ（床から）。塞がれていなければ0
			std::vector<Polygon> m_polygons;		//!< 通れる長方形の一覧
			std::vector<Portal> m_portals;			//!< 出入口の一覧（長方形ごとにまとめて並ぶ）

			//! A*の1つの長方形の作業用の値。
			//! @detail 問い合わせごとに作り直さないよう持ち回る。1本のスレッドからだけ使う。
			struct SearchNode {
				float Cost = 0.0f;					//!< 始点からここまでの長さ
				float Total = 0.0f;					//!< Cost ＋ 終点までの見込み
				int Parent = -1;					//!< 1つ手前の長方形の番号。始点の長方形は-1
				Vector2 Position = Vector2::Zero;	//!< この長方形へ入った点
				std::uint32_t Visit = 0;			//!< この問い合わせで触れたか（m_searchVisitと同じなら触れた）
				bool IsClosed = false;				//!< 長さが決まったか
			};
			//! A*の作業用（長方形ごと。並びはm_polygonsと同じ）。問い合わせごとに作り直さないよう持ち回る。1本のスレッドからだけ使う。
			mutable std::vector<SearchNode> m_searchNodes;
			//! 問い合わせごとに1つ進める番号。SearchNode::Visitと比べ、作業用の値を消さずに使い回す。
			mutable std::uint32_t m_searchVisit = 0;
		};
	} // namespace Navigation
} // namespace Engine
