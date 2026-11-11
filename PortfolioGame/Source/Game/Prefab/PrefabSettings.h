#pragma once

#include "../../Engine/Utility/CommonTypes.h"

namespace Game {
	namespace Prefab {
		// 物の組み立て方（Prefab）とSceneが共有する、寸法と企画書の初版値。
		// 1つのファイルでしか使わない値は、そのファイルに置く。
		// ここの値はコードの初期値で、調整値として持つ物はその上からAssets/Prefabs/Prefabs.jsonが読み込まれる。

		// 壁・床の当たり判定は幅200、高さ240（以前のBuilding Kitのモデルの大きさ）。0.75倍で区画幅150、高さ180に揃える。
		constexpr float KitScale = 0.75f;
		constexpr float CellSize = 200.0f * KitScale;
		// 床モデルの厚み。原点から上へこれだけあるので、その分下げて置くと上面がY=0に揃う。
		constexpr float FloorThickness = 10.0f * KitScale;
		inline const Engine::Vector3 KitPieceScale(KitScale, KitScale, KitScale);
		inline const Engine::Vector3 PillarScale(0.2f, KitScale, 0.2f);

		// 主人公の背丈（企画書「見た目（初版の値）」）と、しゃがんだ時の背丈（企画書「走る・しゃがむ（初版の値）」）、体の半径。
		// しゃがんだ背丈は見た目と鬼の視線の高さに使い、当たり判定は変えない。鬼も同じ大きさの体を持つ。
		constexpr float PlayerHeight = 90.0f;
		constexpr float PlayerCrouchHeight = 55.0f;
		constexpr float PlayerRadius = 15.0f;
		// 胴の高さ（足元から、背丈の半分）。鬼が主人公や眠った仲間へ視線を通す高さ、壁を探すレイの高さに使う。
		constexpr float PlayerChestHeight = PlayerHeight * 0.5f;
		// 主人公を置く時に、床から浮かせる高さ（落ちて着地する）。
		constexpr float PlayerStartHeight = 5.0f;

		// 目標地点（企画書「クリア条件（初版の値）」）。幅60の光る床の印に、主人公の体が触れたらクリア。
		constexpr float GoalHalfSize = 30.0f;

		// 追跡で止まる距離。主人公と鬼の体（半径15ずつ）が触れる手前。
		constexpr float EnemyChaseStopDistance = PlayerRadius * 2.0f + 5.0f;
		// 企画書「捕獲とリトライ（初版の値）」。追跡で止まる距離より大きくし、追いつけば必ず捕まるようにする。
		constexpr float CaptureDistance = 40.0f;
		static_assert(CaptureDistance >= EnemyChaseStopDistance, "捕獲距離は追跡で止まる距離以上にしてください。");
	} // namespace Prefab
} // namespace Game
