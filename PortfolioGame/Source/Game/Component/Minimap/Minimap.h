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

		// 画面左上の円いミニマップ（企画書「ミニマップ」）。中心が主人公で、カメラの向きがいつも上になるよう回る。
		// 壁・隠れ場所・目標地点・主人公の向きと視界・足音が届く範囲の輪を描き、警備兵は足音が届く距離にいる
		// 起きている者だけを、向きのない点で出す。点は少しずつ現れて消える（フェード）。
		// 壁と隠れ場所は、毎フレーム ColliderManager の動かない壁の Collider から集める（エディタで動かした物もそのまま映る）。
		// 一時停止の間と、決着した後は描かない。判定や状態は変えず、読むだけ。
		class Minimap final : public Engine::Component::Component {
		public:
			// 参照する物はどれも同じSceneが所有し、このComponentより先に壊れない。
			// enemies の中の nullptr は飛ばす。
			Minimap(const Engine::Component::Transform* player, const PlayerCamera* camera, const StageFlow* flow,
				const Engine::Vector3& goalCenter, const std::vector<const EnemyFootsteps*>& enemies) noexcept;

			void Init() override;
			// 警備兵の点のフェードと、目標地点の脈打ちの時間を進める（一時停止の間は呼ばれないので止まる）。
			void Update(float deltaTime) override;
			void Uninit() override;

			// 世界の水平な差（X・Z）を、カメラの左右角 viewYaw で回し、地図の上の向き（右が +X、上が -Y の画面の向き）へ直す。
			// 大きさは変えない（呼ぶ側で 1 単位あたりの画素を掛ける）。
			static Engine::Vector2 ToMapDirection(float deltaX, float deltaZ, float viewYaw) noexcept;

			// 警備兵の点の濃さ（0 で消えている、1 で出ている）。index は渡した順（nullptr を除く）。自己検証用。
			float GetEnemyMarkAlpha(std::size_t index) const noexcept;

		private:
			// 警備兵ごとの、点の濃さ。
			struct EnemyMark {
				const EnemyFootsteps* Footsteps = nullptr;	// 同じSceneが所有する。
				float Alpha = 0.0f;
			};

			void DrawOverlay();

			const Engine::Component::Transform* m_player = nullptr;	// 同じSceneが所有する。
			const PlayerCamera* m_camera = nullptr;					// 同じSceneが所有する。
			const StageFlow* m_flow = nullptr;						// 同じSceneが所有する。無ければ決着を見ない。
			Engine::Vector3 m_goalCenter = Engine::Vector3::Zero;
			std::vector<EnemyMark> m_enemies;
			float m_time = 0.0f;	// 目標地点の印を脈打たせる時刻
			std::uint64_t m_uiFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
