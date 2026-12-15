//! @file NavMeshCoverPoints.h
//! @brief ナビゲーションメッシュの縁から、Enemyが身を隠す点（物陰の候補点）を作るNavMeshCoverPoints

#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "../../Utility/CommonTypes.h"

namespace Engine {
	namespace Navigation {
		class NavMesh;
		class NavMeshRegions;

		//! 物陰の候補点の作り方。
		//! @detail 値はワールドの単位。
		struct NavMeshCoverSettings {
			float LowMinHeight = 45.0f;		//!< これより低い物は物陰にしない（しゃがんでも隠れない）
			//! これ以上の高さの物は「高い物陰」（立ったまま隠れる）。それより下は「低い物陰」（しゃがんで隠れる）。
			float HighMinHeight = 80.0f;
			//! 物陰の脇の通れる所が、物陰に沿ってこれより短い物（柱など細い物）は使わない。
			float MinRunLength = 60.0f;
			float Spacing = 30.0f;			//!< 同じ物陰の脇に並べる点の間隔
			//! 高い物陰は、物陰の端からこれ以内の点だけ使う（端から横へ身を出して撃つため）。
			float PeekEdgeDistance = 45.0f;
			//! 高い物陰の端から、物陰に沿ってこれだけ外へ出た点を「身を出す点」にする。
			float PeekOffset = 35.0f;
		};

		//! ナビゲーションメッシュの縁（通れるマスの隣が、障害物で塞がれたマス）から、Enemyが身を隠す点を作る。
		//! @detail 組み立てた時に1回だけ作る（NavigationManager）。点は体の中心を置ける所で、守る向き（障害物と反対の向き）を持つ。
		//! 障害物の高さで「低い物陰」（しゃがんで隠れ、立って撃つ）と「高い物陰」（立ったまま隠れ、端から横へ身を出して撃つ）に分ける。
		//! 乱数・ポインターの値の並びは使わず、マスの番号順に調べるので、同じメッシュからは毎回同じ結果になる。
		class NavMeshCoverPoints {
		public:
			//! 物陰の種類。
			enum class Kind {
				Low,	//!< しゃがんで隠れ、立って撃つ
				High,	//!< 立ったまま隠れ、横の点へ身を出して撃つ
			};

			//! 物陰の候補点1つ。
			struct Point {
				Vector3 Position = Vector3::Zero;	//!< 体の中心を置く所（床の高さ）
				//! 守る向き：障害物から離れる向き（軸に沿った単位ベクトル）。この逆の側から来る弾・視線を防ぐ。
				Vector3 Normal = Vector3::Zero;
				Kind CoverKind = Kind::Low;			//!< 物陰の種類
				float Height = 0.0f;				//!< 障害物の高さ（床から）
				std::vector<Vector3> PeekPoints;	//!< 高い物陰で身を出す点（端の外。低い物陰は空＝その場で立つ）
				int Room = -1;						//!< 部屋の番号（NavMeshRegions。無ければ-1）
			};

			//  meshの縁から、物陰の候補点を作り直す。
			//! @param [in] mesh     組み立てたナビゲーションメッシュ
			//! @param [in] regions  部屋の見分け。点に部屋の番号を付けるのに使う。無ければnullptr
			//! @param [in] settings 候補点の作り方
			void Build(const NavMesh& mesh, const NavMeshRegions* regions, const NavMeshCoverSettings& settings);
			//! 候補点をすべて消す。
			void Clear() noexcept { m_points.clear(); }
			//! 候補点が1つも無いかを返す。
			//! @retval true  1つも無い
			//! @retval false 1つ以上ある
			bool IsEmpty() const noexcept { return m_points.empty(); }
			//! 候補点の一覧を返す。
			//! @return 候補点の一覧
			const std::vector<Point>& GetPoints() const noexcept { return m_points; }

			//  種類ごとの数を数える（調査用）。
			//! @param [in] kind 数える種類
			//! @return その種類の候補点の数
			std::size_t CountKind(Kind kind) const noexcept;

		private:
			std::vector<Point> m_points;	//!< 物陰の候補点の一覧
		};
	} // namespace Navigation
} // namespace Engine
