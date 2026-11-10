#pragma once

#include <memory>
#include <vector>

#include "../../Engine/GameObject/GameObject.h"
#include "../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class PlayerController;
		class PlayerHiding;
	}

	namespace Prefab {
		// 主人公と、主人公を追うカメラ。GameObjectは作った順に更新されるので、カメラを先に作る。
		struct PlayerParts {
			std::unique_ptr<Engine::GameObject> Camera;
			std::unique_ptr<Engine::GameObject> Player;
		};

		// 人型の主人公（当たり判定・操作・カバー・見た目・足音・隠れる・麻酔銃）と、肩越しに追うカメラを作る。
		// startは足元の位置。カメラはPlayerの足元のTransformを追うので、Playerより先に破棄する。
		PlayerParts CreatePlayer(const Engine::Vector3& start);

		// 巡回路を歩く鬼（角と光る目の付いた赤い人型）。視界で主人公を探し、頭上に気づきゲージを出す。
		// 位置と向きは巡回路の最初の地点から決まる。player・playerPosture・playerHidingは見る相手の非所有参照で、
		// 鬼は主人公より先に破棄する。
		std::unique_ptr<Engine::GameObject> CreateEnemy(
			std::vector<Engine::Vector3> waypoints,
			Engine::Component::Transform* player,
			const Game::Component::PlayerController* playerPosture,
			const Game::Component::PlayerHiding* playerHiding);
	} // namespace Prefab
} // namespace Game
