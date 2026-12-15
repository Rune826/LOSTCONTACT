//! @file Minimap.h
//! @brief 画面左上の円いミニマップを描くMinimapコンポーネント

#pragma once

#include <cstdint>
#include <vector>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class EnemyFootsteps;
		class PlayerCamera;
		class StageFlow;

		//! 画面左上の円いミニマップ（企画書「ミニマップ」）。中心がPlayerで、カメラの向きがいつも上になるよう回る。
		//! @detail 壁・隠れ場所・目標地点・Playerの向きと視界・足音が届く範囲の輪を描き、
		//! Enemyは足音が届く距離にいる起きている者だけを、向きのない点で出す。点は少しずつ現れて消える（フェード）。
		//! 壁と隠れ場所は、毎フレームColliderManagerの動かない壁のColliderから集める（エディタで動かした物もそのまま映る）。
		//! 一時停止の間と、決着した後は描かない。判定や状態は変えず、読むだけ。
		class Minimap final : public Engine::Component::Component {
		public:
			//  地図に出す物を受け取って作る。参照する物はどれも同じSceneが所有し、このComponentより先に壊れない。
			//! @param [in] player     PlayerのTransform。無いと、Initでこのコンポーネントを止める
			//! @param [in] camera     Playerのカメラ（地図を回す向き）。無いと、Initでこのコンポーネントを止める
			//! @param [in] flow       ステージの進行。無ければ決着を見ない
			//! @param [in] goalCenter 目標地点の中心
			//! @param [in] enemies    全てのEnemyの足音。中のnullptrは飛ばす
			Minimap(const Engine::Component::Transform* player, const PlayerCamera* camera, const StageFlow* flow,
				const Engine::Vector3& goalCenter, const std::vector<const EnemyFootsteps*>& enemies) noexcept;

			void Init() override;
			//  Enemyの点のフェードと、目標地点の脈打ちの時間を進める（一時停止の間は呼ばれないので止まる）。
			void Update(float deltaTime) override;
			void Uninit() override;

			//  世界の水平な差（X・Z）を、カメラの左右角viewYawで回し、地図の上の向きへ直す。
			//! @param [in] deltaX  世界のXの差
			//! @param [in] deltaZ  世界のZの差
			//! @param [in] viewYaw カメラの左右角（ラジアン）
			//! @return 地図の上の向き（右が+X、上が-Yの画面の向き）。大きさは変えない（呼ぶ側で1単位あたりの画素を掛ける）
			static Engine::Vector2 ToMapDirection(float deltaX, float deltaZ, float viewYaw) noexcept;

			//  Enemyの点の濃さを返す。自己検証用。
			//! @param [in] index 渡した順の番号（nullptrを除く）
			//! @return 点の濃さ（0で消えている、1で出ている）。番号が範囲の外なら0
			float GetEnemyMarkAlpha(std::size_t index) const noexcept;

		private:
			//! Enemyごとの、点の濃さ。
			struct EnemyMark {
				const EnemyFootsteps* Footsteps = nullptr;	//!< Enemyの足音（聞こえる距離と位置を読む）。同じSceneが所有する。
				float Alpha = 0.0f;							//!< 点の濃さ（0〜1）
			};

			//  ミニマップを描く。
			void DrawOverlay();

			const Engine::Component::Transform* m_player = nullptr;	//!< PlayerのTransform。同じSceneが所有する。
			const PlayerCamera* m_camera = nullptr;					//!< Playerのカメラ。同じSceneが所有する。
			const StageFlow* m_flow = nullptr;						//!< ステージの進行。同じSceneが所有する。無ければ決着を見ない。
			Engine::Vector3 m_goalCenter = Engine::Vector3::Zero;	//!< 目標地点の中心
			std::vector<EnemyMark> m_enemies;						//!< Enemyごとの点
			float m_time = 0.0f;									//!< 目標地点の印を脈打たせる時刻
			std::uint64_t m_uiFunctionId = 0;						//!< GameUIへ登録した描画の関数のID
		};
	} // namespace Component
} // namespace Game
