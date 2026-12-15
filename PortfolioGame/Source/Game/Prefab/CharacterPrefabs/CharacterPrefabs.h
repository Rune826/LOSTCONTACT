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
		class PlayerCamera;
		class PlayerController;
		class PlayerHealth;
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

		// 巡回路を歩く鬼（角と光る目の付いた赤い人型）。視界で主人公を探し、頭上に状態の印を出す（視認係数そのものは出さない）。
		// 位置と向きは巡回路の最初の地点から決まる。player・playerPosture・playerHiding・playerHealth（撃つ相手の体力）・
		// playerCamera（足音を左右へ振り分ける向き）は非所有参照で、鬼は主人公とカメラより先に破棄する。
		std::unique_ptr<Engine::GameObject> CreateEnemy(
			std::vector<Engine::Vector3> waypoints,
			Engine::Component::Transform* player,
			const Game::Component::PlayerController* playerPosture,
			const Game::Component::PlayerHiding* playerHiding,
			Game::Component::PlayerHealth* playerHealth,
			const Game::Component::PlayerCamera* playerCamera);

		// キャラクターのモデルとモーションの確認用（--charpreview）に置く、骨で動かすモデル1体。
		// 当たり判定も操作も持たず、その場でClipPathsのモーションをSecondsPerClip秒ごとに順に再生する。
		// Positionは足元の位置、Yawは体の向き（ラジアン。0で+Z向き）。背丈は主人公と同じ（PlayerHeight）に合わせる。
		// UpperBoneとUpperClipPathを渡すと、その骨から先（上半身）だけをUpperClipPathのモーションで上書きし、重みを往復させる。
		struct CharacterPreviewDesc {
			Engine::Vector3 Position = Engine::Vector3::Zero;
			float Yaw = 0.0f;
			const char* ModelPath = nullptr;
			std::vector<const char*> ClipPaths;
			float SecondsPerClip = 3.0f;
			const char* UpperBone = nullptr;
			const char* UpperClipPath = nullptr;
			// 上半身のレイヤーが、クリップを単独で再生した時の向きを保つか（Animator::AddLayerのkeepModelOrientation）。
			bool KeepUpperOrientation = false;
		};
		// 読み込めなかった時はnullptr（理由はログへ出す）。
		std::unique_ptr<Engine::GameObject> CreateCharacterPreview(const CharacterPreviewDesc& desc);
	} // namespace Prefab
} // namespace Game
