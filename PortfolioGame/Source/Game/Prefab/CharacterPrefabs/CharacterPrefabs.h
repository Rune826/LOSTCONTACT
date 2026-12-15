//! @file CharacterPrefabs.h
//! @brief 人型のキャラクター（Player・Enemy・確認用のモデル）の組み立て方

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
		//! Playerと、Playerを追うカメラ。
		//! @detail GameObjectは作った順に更新されるので、カメラを先に作る。
		struct PlayerParts {
			std::unique_ptr<Engine::GameObject> Camera;	//!< Playerを肩越しに追うカメラ
			std::unique_ptr<Engine::GameObject> Player;	//!< Player
		};

		//  人型のPlayerと、肩越しに追うカメラを作る。
		//! @param [in] start Playerの足元の位置
		//! @return Playerとカメラ。カメラはPlayerの足元のTransformを追うので、Playerより先に破棄する
		PlayerParts CreatePlayer(const Engine::Vector3& start);

		//  巡回路を歩くEnemyを作る。
		//! @param [in] waypoints     巡回路の地点。位置と向きは最初の地点から決まる
		//! @param [in] player        PlayerのTransform（非所有）
		//! @param [in] playerPosture PlayerのPlayerController（非所有。姿勢を読む）
		//! @param [in] playerHiding  PlayerのPlayerHiding（非所有）
		//! @param [in] playerHealth  PlayerのPlayerHealth（非所有。撃つ相手の体力）
		//! @param [in] playerCamera  PlayerのPlayerCamera（非所有。足音を左右へ振り分ける向き）
		//! @return EnemyのGameObject。EnemyはPlayerとカメラより先に破棄する
		std::unique_ptr<Engine::GameObject> CreateEnemy(
			std::vector<Engine::Vector3> waypoints,
			Engine::Component::Transform* player,
			const Game::Component::PlayerController* playerPosture,
			const Game::Component::PlayerHiding* playerHiding,
			Game::Component::PlayerHealth* playerHealth,
			const Game::Component::PlayerCamera* playerCamera);

		//! キャラクターのモデルとモーションの確認用（`--charpreview`）に置く、骨で動かすモデル1体の作り方。
		//! @detail 当たり判定も操作も持たず、その場でClipPathsのモーションをSecondsPerClip秒ごとに順に再生する。
		//! 背丈はPlayerと同じ（PlayerHeight）に合わせる。
		//! UpperBoneとUpperClipPathを渡すと、その骨から先（上半身）だけをUpperClipPathのモーションで上書きし、重みを往復させる。
		struct CharacterPreviewDesc {
			Engine::Vector3 Position = Engine::Vector3::Zero;	//!< 足元の位置
			float Yaw = 0.0f;									//!< 体の向き（ラジアン。0で+Z向き）
			const char* ModelPath = nullptr;					//!< 骨で動かすモデルのパス。nullptrなら作らない
			std::vector<const char*> ClipPaths;					//!< 順に再生するモーションのパス
			float SecondsPerClip = 3.0f;						//!< 1つのモーションを再生する秒数
			const char* UpperBone = nullptr;					//!< 上半身として上書きする骨の名前（この骨から先）
			const char* UpperClipPath = nullptr;				//!< 上半身へ重ねるモーションのパス
			//! 上半身のレイヤーが、クリップを単独で再生した時の向きを保つか（Animator::AddLayerのkeepModelOrientation）。
			bool KeepUpperOrientation = false;
		};
		//  キャラクターのモデルとモーションの確認用に、骨で動かすモデル1体を作る。
		//! @param [in] desc 作り方
		//! @return 確認用のモデルのGameObject。読み込めなかった時はnullptr（理由はログへ出す）
		std::unique_ptr<Engine::GameObject> CreateCharacterPreview(const CharacterPreviewDesc& desc);
	} // namespace Prefab
} // namespace Game
