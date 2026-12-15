//! @file PrefabSettings.h
//! @brief 物の組み立て方（Prefab）とSceneが共有する、寸法と企画書の初版値
//! @detail 1つのファイルでしか使わない値は、そのファイルに置く。
//! ここの値はコードの初期値で、調整値として持つ物はその上から `Assets/Prefabs/Prefabs.json` が読み込まれる。

#pragma once

#include "../../Engine/Utility/CommonTypes.h"

namespace Game {
	namespace Prefab {
		//! 壁・床のモデルの拡大率。
		//! @detail 壁・床の当たり判定は幅200、高さ240（以前のBuilding Kitのモデルの大きさ）。0.75倍で区画幅150、高さ180に揃える。
		constexpr float KitScale = 0.75f;
		//! 区画1つの幅（壁・床の当たり判定の幅200に、KitScaleを掛けた物）。
		constexpr float CellSize = 200.0f * KitScale;
		//! 床モデルの厚み。
		//! @detail 原点から上へこれだけあるので、その分下げて置くと上面がY=0に揃う。
		constexpr float FloorThickness = 10.0f * KitScale;
		//! 壁・床のモデルを置く時の拡大率（3軸ともKitScale）。
		inline const Engine::Vector3 KitPieceScale(KitScale, KitScale, KitScale);
		//! 柱を置く時の拡大率（高さだけKitScale、幅と奥行きは細くする）。
		inline const Engine::Vector3 PillarScale(0.2f, KitScale, 0.2f);

		//! Playerの背丈（企画書「見た目（初版の値）」）。Enemyも同じ大きさの体を持つ。
		constexpr float PlayerHeight = 90.0f;
		//! しゃがんだ時の背丈（企画書「走る・しゃがむ（初版の値）」）。
		//! @detail しゃがんだ背丈は見た目とEnemyの視線の高さに使い、当たり判定は変えない。
		constexpr float PlayerCrouchHeight = 55.0f;
		//! Playerの体の半径。Enemyも同じ大きさの体を持つ。
		constexpr float PlayerRadius = 15.0f;
		//! 胴の高さ（足元から、背丈の半分）。
		//! @detail EnemyがPlayerや眠った仲間へ視線を通す高さ、壁を探すレイの高さに使う。
		constexpr float PlayerChestHeight = PlayerHeight * 0.5f;
		//! Playerを置く時に、床から浮かせる高さ（落ちて着地する）。
		constexpr float PlayerStartHeight = 5.0f;

		//! 目標地点の半分の幅（企画書「クリア条件（初版の値）」）。
		//! @detail 幅60の光る床の印に、Playerの体が触れたらクリア。
		constexpr float GoalHalfSize = 30.0f;

		//! 追跡で止まる距離。PlayerとEnemyの体（半径15ずつ）が触れる手前。
		constexpr float EnemyChaseStopDistance = PlayerRadius * 2.0f + 5.0f;
	} // namespace Prefab
} // namespace Game
