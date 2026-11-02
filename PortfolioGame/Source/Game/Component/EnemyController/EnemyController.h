#pragma once

#include <cstddef>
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
		class EnemyVision;

		// 鬼の巡回と状態を受け持つ。同じGameObjectのEnemyVisionが溜めた気づきゲージから状態を決め、
		// 通常は巡回路を歩き、不審・発見中は立ち止まって主人公を最後に見た位置へ向く。
		// 追跡と捜索は未実装で、発見中もゲージが空になるまでその場で向き続ける。
		class EnemyController final : public Engine::Component::Component {
		public:
			enum class State {
				Patrol,		// 巡回路を歩いている。
				Suspicious,	// 気づきかけ。立ち止まって確かめている。
				Alerted,	// 発見した。ゲージが空になるまで続く。
			};

			// waypointsは巡回する地点（足元の高さ）。先頭の地点から2番目の地点へ向かって歩き始める。
			// 同じGameObjectへEnemyVisionを先に追加しておく。
			explicit EnemyController(std::vector<Engine::Vector3> waypoints) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void Uninit() override;

			State GetState() const noexcept { return m_state; }

			// 歩く速さ（units/s）、向きを変える速さ（ラジアン/秒）、各地点で立ち止まる秒数。
			void SetMoveSpeed(float speed) noexcept;
			float GetMoveSpeed() const noexcept { return m_moveSpeed; }
			void SetTurnSpeed(float radiansPerSecond) noexcept;
			void SetWaitSeconds(float seconds) noexcept;

		private:
			void ResolveComponents() noexcept;
			void UpdateState() noexcept;
			void UpdatePatrol(float deltaTime) noexcept;
			// 水平方向directionへ、1フレームの上限内で向きを変える。向き終わっていればtrue。
			bool TurnTowards(const Engine::Vector3& direction, float deltaTime) noexcept;
			void FaceDirectionImmediately(const Engine::Vector3& direction) noexcept;

			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			EnemyVision* m_vision = nullptr;						// 同じGameObjectが所有する。
			std::vector<Engine::Vector3> m_waypoints;
			std::size_t m_targetIndex = 1;	// 次に向かう地点。
			float m_waitTimer = 0.0f;		// 0より大きい間は地点で立ち止まっている。
			float m_moveSpeed = 40.0f;
			float m_turnSpeed = DirectX::XMConvertToRadians(270.0f);
			float m_waitSeconds = 1.0f;
			State m_state = State::Patrol;
		};
	} // namespace Component
} // namespace Game
