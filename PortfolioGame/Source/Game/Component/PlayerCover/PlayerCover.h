#pragma once

#include <cstdint>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class PlayerController;

		// 主人公のカバー（企画書「カバー（初版の値）」）。壁・柱・箱・ロッカー（Wallレイヤー）へ向かって
		// 移動入力を押し続けると（走っている間は除く）、背中を壁に付けてカバーに入る。カバー中はPlayerControllerが壁に沿って横にだけ動かし、
		// このComponentが壁の端で止め、壁から離れる方への入力・構え・操作停止（隠れる・決着）で抜けさせる。
		// 腰の高さの箱（目の高さより低い物陰）では自動でしゃがみ、抜けると元の姿勢へ戻す。カバー中は画面下に「カバー中」を出す。
		// 入る判定は同じフレームのPlayerController::Updateが決めた入力の向きを読むので、PlayerControllerの直後に追加する。
		class PlayerCover final : public Engine::Component::Component {
		public:
			// controllerは同じGameObjectのPlayerController。playerRadiusは体の半径。
			PlayerCover(PlayerController* controller, float playerRadius) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 壁へ届く距離（体の表面から）、押し続ける秒数、壁へ向かう向きとのずれの許容（ラジアン）。
			void SetEnterParameters(float reach, float pushSeconds, float maxAngle) noexcept;
			// 横に動く速さ（低い物陰ではしゃがみの速さと小さい方）。
			void SetSideSpeed(float speed) noexcept;

			bool IsInCover() const noexcept;
			// 低い物陰でしゃがんでカバーしているか。
			bool IsLowCover() const noexcept { return m_isLowCover; }

		private:
			// 位置positionから向きdirectionへ、高さheightで壁を探す。見つかれば壁の外向きの水平な法線と距離を返す。
			bool FindWall(
				const Engine::Vector3& position, const Engine::Vector3& direction, float height, float length,
				Engine::Vector3& outNormal, float& outDistance) const;
			void Enter(const Engine::Vector3& wallNormal);
			void Exit();
			void DrawOverlay();

			PlayerController* m_controller = nullptr;				// 同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			float m_playerRadius = 15.0f;
			float m_reach = 12.0f;
			float m_pushSeconds = 0.2f;
			float m_maxAngle = DirectX::XMConvertToRadians(35.0f);
			float m_sideSpeed = 40.0f;

			float m_pushTimer = 0.0f;
			bool m_isLowCover = false;
			bool m_wasCrouching = false;
			Engine::Vector3 m_lastValidPosition = Engine::Vector3::Zero;
			std::uint64_t m_overlayFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
