//! @file StagePrefabs.h
//! @brief 部屋の物（床・壁・柱・箱・隠れ場所・明かり・小物・ステージの決着など）の組み立て方
//! @detail どれも原点に、その種類の初期の拡大率で作る。位置・向き・拡大率は、作った後にマップの値（Transform）で決まる。
//! 見た目は、SFのモジュールキット（`Assets/Stage/SciFiKit`）の部品。当たり判定の大きさは、以前のBuilding Kitの時と同じ。

#pragma once

#include <memory>
#include <vector>

#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class EnemyController;
		class PlayerController;
		class PlayerHealth;
		class PlayerHiding;
	}

	namespace Prefab {
		struct PropDefinition;

		//  床を作る。
		//! @return 床のGameObject
		std::unique_ptr<Engine::GameObject> CreateFloor();
		//  壁を作る。
		//! @param [in] hasWindow trueなら窓のある壁
		//! @return 壁のGameObject
		std::unique_ptr<Engine::GameObject> CreateWall(bool hasWindow);
		//  壁の接合部に立てる細い柱を作る。
		//! @return 柱のGameObject
		std::unique_ptr<Engine::GameObject> CreatePillar();
		//  目標地点の見た目（床の印と、半透明の柱）を作る。
		//! @return 目標地点の見た目のGameObject
		std::unique_ptr<Engine::GameObject> CreateGoalMarker();
		//  物陰の箱（企画書「ステージ（初版の値）」：腰の高さの箱、高さ60）を作る。
		//! @return 箱のGameObject
		std::unique_ptr<Engine::GameObject> CreateCrate();
		//  隠れ場所（ロッカー）を作る。
		//! @return 隠れ場所のGameObject
		std::unique_ptr<Engine::GameObject> CreateHidingSpot();
		//  平行光源を作る。
		//! @return 平行光源のGameObject
		std::unique_ptr<Engine::GameObject> CreateLight();
		//  小物（PrefabKind.hの表の1行）を作る。
		//! @param [in] definition 作る小物の表の行
		//! @return 小物のGameObject。部品を読めなかった時は、見た目も当たり判定も無い物
		std::unique_ptr<Engine::GameObject> CreateProp(const PropDefinition& definition);
		//  照明（場所ごとの明かり）を作る。
		//! @return 照明のGameObject
		std::unique_ptr<Engine::GameObject> CreateLamp();
		//  反射のプローブ（IBL）を作る。
		//! @return 反射のプローブのGameObject
		std::unique_ptr<Engine::GameObject> CreateReflectionProbe();

		//  ステージの決着（StageFlow）と結果表示・リトライを作る。
		//! @param [in] player           PlayerのTransform（非所有）
		//! @param [in] playerController PlayerのPlayerController（非所有）
		//! @param [in] playerHiding     PlayerのPlayerHiding（非所有）
		//! @param [in] playerHealth     PlayerのPlayerHealth（非所有）
		//! @param [in] goalCenter       目標地点の印の中心
		//! @param [in] goalHalfSize     目標地点の印の半分の幅
		//! @param [in] enemies          EnemyのEnemyController（どれも非所有）
		//! @return ステージの決着のGameObject
		std::unique_ptr<Engine::GameObject> CreateStageFlow(
			Engine::Component::Transform* player,
			Game::Component::PlayerController* playerController,
			Game::Component::PlayerHiding* playerHiding,
			Game::Component::PlayerHealth* playerHealth,
			const Engine::Vector3& goalCenter,
			float goalHalfSize,
			const std::vector<Game::Component::EnemyController*>& enemies);

		//  SFのモジュールキットの確認用の小部屋（`--kitpreview`）を組む。
		//! @param [in] origin 部屋の床の中心
		//! @return 小部屋を作るGameObjectの一覧。床の部品を読めなかった時は空
		std::vector<std::unique_ptr<Engine::GameObject>> CreateSciFiKitTrialRoom(const Engine::Vector3& origin);

#ifdef _DEBUG
		//  自己検証で使う低い物陰（幅80・高さ60・厚さ10）を作る。
		//! @return 低い物陰のGameObject（床の下へ退かしてある）
		std::unique_ptr<Engine::GameObject> CreateSelfTestLowCover();
		//  カバーで角を回り込む確認用の高い箱（60×110×60）を作る。
		//! @return 高い箱のGameObject（床の下へ退かしてある）
		std::unique_ptr<Engine::GameObject> CreateSelfTestCornerBox();
		//  自己検証で使う仮の壁を、大きさを決めて作る。
		//! @param [in] size 壁の大きさ（幅・高さ・奥行き）。高さはEnemyの背丈より高くする
		//! @return 仮の壁のGameObject（床の下へ退かしてある）
		std::unique_ptr<Engine::GameObject> CreateSelfTestWallPiece(const Engine::Vector3& size);
#endif
	} // namespace Prefab
} // namespace Game
