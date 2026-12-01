#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "../../Component/Collider/LayerMask.h"
#include "../NavMesh/NavMesh.h"

namespace Engine {
	namespace Navigation {
		// メッシュの組み立て方。値はワールドの単位。
		struct NavMeshBuildSettings {
			float CellSize = 5.0f;				// マス目の一辺
			float AgentRadius = 15.0f;			// 歩く者の体の半径
			float AgentMargin = 3.0f;			// 障害物から、体の半径に足して離す余裕
			float AgentHeight = 90.0f;			// 歩く者の背丈。床からこれより高い所にある物は障害物にしない
			float MinObstacleHeight = 0.5f;		// 床からこれより低い物（床に貼り付いた板など）は障害物にしない
			int MaxPolygonCells = 30;			// まとめる長方形の一辺のマスの数の上限（大きすぎるとA*の長さの見込みが粗くなる）
			// 床とみなすColliderのレイヤーと、障害物とみなすColliderのレイヤー。どちらも動かない（Static）物だけを使う。
			LayerMask GroundMask = LayerMask::FromLayer(CollisionLayer::Ground);
			LayerMask ObstacleMask = LayerMask::FromLayer(CollisionLayer::Wall);
		};

		// 組み立ての結果の規模（ログと検証用）。
		struct NavMeshBuildStats {
			int Width = 0;					// マス目の大きさ
			int Depth = 0;
			std::size_t FloorCellCount = 0;		// 床のあるマスの数
			std::size_t WalkableCellCount = 0;	// そのうち通れるマスの数
			std::size_t ObstacleCount = 0;		// 障害物として塗ったColliderの数
			std::size_t PolygonCount = 0;
			std::size_t PortalCount = 0;		// 出入口の数（向きごとに数える。つながりの数の2倍）
			double Milliseconds = 0.0;
		};

		// ColliderManagerに登録されている、有効で動かない（Static）・通り抜けられない（Triggerでない）Colliderから、
		// 平らな床のナビゲーションメッシュを組み立てる（Recastの流れを平面用に簡略化したもの）。
		//  1. 床（GroundMask）の範囲をマス目にし、床の上にあるマスだけを候補にする
		//  2. 障害物（ObstacleMask）を、歩く者の半径＋余裕だけ太らせて、掛かるマスを通れなくする
		//     （箱は回った箱の水平な形で調べる。各Colliderの周りのマスだけを調べる）
		//  3. 通れるマスを、大きな長方形へ貪欲にまとめる
		//  4. 隣り合う長方形を、共有する辺の重なり（出入口）でつなぐ
		// 床の高さは、床のColliderの上面のうち一番高い所とする（段差のある床は扱わない）。
		class NavMeshBuilder {
		public:
			// 組み立てる。床が1つも無ければ、空のメッシュにしてfalseを返す。
			static bool Build(const NavMeshBuildSettings& settings, NavMesh& outMesh, NavMeshBuildStats* outStats = nullptr);

			// 組み立てに使うColliderの置き方の「しるし」。前に組み立てた時と違えば、床や障害物が動いた・増えた・減った。
			static std::uint64_t ComputeSourceSignature(const NavMeshBuildSettings& settings);

			// 通れるマスの並び（walkable[z * width + x]が0でなければ通れる）から、手順3・4だけで組み立てる。
			// 当たり判定を使わずに、決まった形のメッシュで計算を確かめる（自己検証）ために使う。
			// blockHeightsを渡すと、塞がれたマスの塞いだ物の高さ（床から）として持たせる（並びはwalkableと同じ）。
			static bool BuildFromGrid(const std::vector<unsigned char>& walkable, int width, int depth,
				const Vector2& origin, float cellSize, float height, int maxPolygonCells, NavMesh& outMesh,
				const std::vector<float>* blockHeights = nullptr);

		private:
			// 手順3・4：通れるマスを長方形へまとめ、隣り合う長方形を出入口でつなぐ。
			static void BuildPolygons(const std::vector<unsigned char>& walkable, int width, int depth,
				const Vector2& minimum, float cellSize, float floorHeight, int maxPolygonCells, NavMesh& outMesh, NavMeshBuildStats& stats);
		};
	} // namespace Navigation
} // namespace Engine
