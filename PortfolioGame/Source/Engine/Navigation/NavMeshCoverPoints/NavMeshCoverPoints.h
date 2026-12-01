#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "../../Utility/CommonTypes.h"

namespace Engine {
	namespace Navigation {
		class NavMesh;
		class NavMeshRegions;

		// 物陰の候補点の作り方。値はワールドの単位。
		struct NavMeshCoverSettings {
			float LowMinHeight = 45.0f;		// これより低い物は物陰にしない（しゃがんでも隠れない）
			float HighMinHeight = 80.0f;	// これ以上の高さの物は「高い物陰」（立ったまま隠れる）。それより下は「低い物陰」（しゃがんで隠れる）
			float MinRunLength = 60.0f;		// 物陰の脇の通れる所が、物陰に沿ってこれより短い物（柱など細い物）は使わない
			float Spacing = 30.0f;			// 同じ物陰の脇に並べる点の間隔
			float PeekEdgeDistance = 45.0f;	// 高い物陰は、物陰の端からこれ以内の点だけ使う（端から横へ身を出して撃つため）
			float PeekOffset = 35.0f;		// 高い物陰の端から、物陰に沿ってこれだけ外へ出た点を「身を出す点」にする
		};

		// ナビゲーションメッシュの縁（通れるマスの隣が、障害物で塞がれたマス）から、警備兵が身を隠す点を作る。
		// 組み立てた時に1回だけ作る（NavigationManager）。点は体の中心を置ける所で、守る向き（障害物と反対の向き）を持つ。
		// 障害物の高さで「低い物陰」（しゃがんで隠れ、立って撃つ）と「高い物陰」（立ったまま隠れ、端から横へ身を出して撃つ）に分ける。
		// 乱数・ポインターの値の並びは使わず、マスの番号順に調べるので、同じメッシュからは毎回同じ結果になる。
		class NavMeshCoverPoints {
		public:
			enum class Kind {
				Low,	// しゃがんで隠れ、立って撃つ
				High,	// 立ったまま隠れ、横の点へ身を出して撃つ
			};

			struct Point {
				Vector3 Position = Vector3::Zero;	// 体の中心を置く所（床の高さ）
				Vector3 Normal = Vector3::Zero;		// 守る向き：障害物から離れる向き（軸に沿った単位ベクトル）。この逆の側から来る弾・視線を防ぐ
				Kind CoverKind = Kind::Low;
				float Height = 0.0f;				// 障害物の高さ（床から）
				std::vector<Vector3> PeekPoints;	// 高い物陰で身を出す点（端の外。低い物陰は空＝その場で立つ）
				int Room = -1;						// 部屋の番号（NavMeshRegions。無ければ-1）
			};

			void Build(const NavMesh& mesh, const NavMeshRegions* regions, const NavMeshCoverSettings& settings);
			void Clear() noexcept { m_points.clear(); }
			bool IsEmpty() const noexcept { return m_points.empty(); }
			const std::vector<Point>& GetPoints() const noexcept { return m_points; }

			// 種類ごとの数（調査用）。
			std::size_t CountKind(Kind kind) const noexcept;

		private:
			std::vector<Point> m_points;
		};
	} // namespace Navigation
} // namespace Engine
