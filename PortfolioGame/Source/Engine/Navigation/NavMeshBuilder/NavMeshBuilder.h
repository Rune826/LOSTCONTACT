//! @file NavMeshBuilder.h
//! @brief 動かないColliderから平らな床のNavMeshを組み立てるNavMeshBuilderと、その設定・結果の規模

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "../../Component/Collider/LayerMask.h"
#include "../NavMesh/NavMesh.h"

namespace Engine {
	namespace Navigation {
		//! メッシュの組み立て方。
		//! @detail 値はワールドの単位。
		struct NavMeshBuildSettings {
			float CellSize = 5.0f;				//!< マス目の一辺
			float AgentRadius = 15.0f;			//!< 歩く者の体の半径
			float AgentMargin = 3.0f;			//!< 障害物から、体の半径に足して離す余裕
			float AgentHeight = 90.0f;			//!< 歩く者の背丈。床からこれより高い所にある物は障害物にしない
			float MinObstacleHeight = 0.5f;		//!< 床からこれより低い物（床に貼り付いた板など）は障害物にしない
			//! まとめる長方形の一辺のマスの数の上限（大きすぎるとA*の長さの見込みが粗くなる）。
			int MaxPolygonCells = 30;
			//! 床とみなすColliderのレイヤー。動かない（Static）物だけを使う。
			LayerMask GroundMask = LayerMask::FromLayer(CollisionLayer::Ground);
			//! 障害物とみなすColliderのレイヤー。動かない（Static）物だけを使う。
			LayerMask ObstacleMask = LayerMask::FromLayer(CollisionLayer::Wall);
		};

		//! 組み立ての結果の規模（ログと検証用）。
		struct NavMeshBuildStats {
			int Width = 0;						//!< マス目の大きさ（Xのマスの数）
			int Depth = 0;						//!< マス目の大きさ（Zのマスの数）
			std::size_t FloorCellCount = 0;		//!< 床のあるマスの数
			std::size_t WalkableCellCount = 0;	//!< そのうち通れるマスの数
			std::size_t ObstacleCount = 0;		//!< 障害物として塗ったColliderの数
			std::size_t PolygonCount = 0;		//!< まとめた長方形の数
			std::size_t PortalCount = 0;		//!< 出入口の数（向きごとに数える。つながりの数の2倍）
			double Milliseconds = 0.0;			//!< 組み立てに掛かった時間（ミリ秒。Buildだけが測る）
		};

		//! 動かないColliderから、平らな床のナビゲーションメッシュを組み立てる。
		//! @detail 使うのは、ColliderManagerに登録されている、有効で動かない（Static）・通り抜けられない（Triggerでない）Collider。
		//! Recastの流れを平面用に簡略化したもので、次の手順で組み立てる。
		//! （1）床（GroundMask）の範囲をマス目にし、床の上にあるマスだけを候補にする。
		//! （2）障害物（ObstacleMask）を、歩く者の半径＋余裕だけ太らせて、掛かるマスを通れなくする
		//! （箱は回った箱の水平な形で調べる。各Colliderの周りのマスだけを調べる）。
		//! （3）通れるマスを、大きな長方形へ貪欲にまとめる。
		//! （4）隣り合う長方形を、共有する辺の重なり（出入口）でつなぐ。
		//!
		//! 床の高さは、床のColliderの上面のうち一番高い所とする（段差のある床は扱わない）。
		class NavMeshBuilder {
		public:
			//  Colliderからメッシュを組み立てる。
			//! @param [in]  settings 組み立て方
			//! @param [out] outMesh  組み立てたメッシュ。組み立てられなければ空になる
			//! @param [out] outStats 結果の規模。要らなければnullptr
			//! @retval true  組み立てた
			//! @retval false 床が1つも無い・マスの大きさが正しくない・マス目が多すぎる。outMeshは空
			static bool Build(const NavMeshBuildSettings& settings, NavMesh& outMesh, NavMeshBuildStats* outStats = nullptr);

			//  組み立てに使うColliderの置き方の「しるし」を求める。
			//! @param [in] settings 組み立て方（床と障害物のレイヤーを使う）
			//! @return しるし。前に組み立てた時と違えば、床や障害物が動いた・増えた・減った
			static std::uint64_t ComputeSourceSignature(const NavMeshBuildSettings& settings);

			//  通れるマスの並びから、手順（3）・（4）だけでメッシュを組み立てる。
			//! @param [in]  walkable        通れるマスの並び（walkable[z * width + x]が0でなければ通れる）
			//! @param [in]  width           Xのマスの数
			//! @param [in]  depth           Zのマスの数
			//! @param [in]  origin          マス目の-X・-Zの角（ワールドのX・Z）
			//! @param [in]  cellSize        マスの一辺
			//! @param [in]  height          床の高さ
			//! @param [in]  maxPolygonCells まとめる長方形の一辺のマスの数の上限
			//! @param [out] outMesh         組み立てたメッシュ
			//! @param [in]  blockHeights    塞がれたマスの塞いだ物の高さ（床から。並びはwalkableと同じ）。無ければnullptr
			//! @retval true  組み立てた
			//! @retval false 大きさが正しくない・walkableの数が合わない。outMeshは空
			static bool BuildFromGrid(const std::vector<unsigned char>& walkable, int width, int depth,
				const Vector2& origin, float cellSize, float height, int maxPolygonCells, NavMesh& outMesh,
				const std::vector<float>* blockHeights = nullptr);

		private:
			//  手順（3）・（4）：通れるマスを長方形へまとめ、隣り合う長方形を出入口でつなぐ。
			//! @param [in]     walkable        通れるマスの並び（0でなければ通れる）
			//! @param [in]     width           Xのマスの数
			//! @param [in]     depth           Zのマスの数
			//! @param [in]     minimum         マス目の-X・-Zの角（ワールドのX・Z）
			//! @param [in]     cellSize        マスの一辺
			//! @param [in]     floorHeight     床の高さ
			//! @param [in]     maxPolygonCells まとめる長方形の一辺のマスの数の上限（1より小さければ1）
			//! @param [in,out] outMesh         マス目・長方形・出入口を書き込むメッシュ（空にしてから渡す）
			//! @param [in,out] stats           WalkableCellCountを読み、PolygonCount・PortalCountを書く
			static void BuildPolygons(const std::vector<unsigned char>& walkable, int width, int depth,
				const Vector2& minimum, float cellSize, float floorHeight, int maxPolygonCells, NavMesh& outMesh, NavMeshBuildStats& stats);
		};
	} // namespace Navigation
} // namespace Engine
