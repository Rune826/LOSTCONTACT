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

		// 主人公のカバー（企画書「カバー（初版の値）」。操作感はメタルギアソリッドVが手本）。
		// 壁・柱・箱・ロッカー（Wallレイヤー）へ向かって移動入力を押し続けると（走っている間は除く）、肩を壁に付けてカバーに入る。
		// カバー中はPlayerControllerが壁に沿って動かして進む向きを向かせ、このComponentが体が全部壁の陰に入る所で止める。
		// 壁の端で構えると端の外へ体を出し、腰の高さの箱で構えると立ち上がって狙える。構えを離すと元のカバーへ戻る。
		// 壁の途中で構えた時、離れる方へ入力した時、操作が止まった時（隠れる・決着）は抜ける。カバー中は画面下に「カバー中」を出す。
		// 入る判定は同じフレームのPlayerController::Updateが決めた入力の向きを読むので、PlayerControllerの直後に追加する。
		class PlayerCover final : public Engine::Component::Component {
		public:
			// カバーから構えている時の様子。
			enum class AimState {
				None,		// 構えていない（または壁の途中で構えて抜けた）
				LeanOut,	// 壁の端から体を外へ出して構えている
				PopUp,		// 低い物陰から立ち上がって構えている
			};

			// controllerは同じGameObjectのPlayerController。playerRadiusは体の半径。
			PlayerCover(PlayerController* controller, float playerRadius) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 壁へ届く距離（体の表面から）、押し続ける秒数、壁へ向かう向きとのずれの許容（ラジアン）。
			void SetEnterParameters(float reach, float pushSeconds, float maxAngle) noexcept;
			// 壁に沿って動く速さ（低い物陰ではしゃがみの速さと小さい方）。
			void SetSideSpeed(float speed) noexcept;
			// 端から体を出す距離と、出す・戻すのにかける秒数。
			void SetLeanParameters(float distance, float seconds) noexcept;

			bool IsInCover() const noexcept;
			// 低い物陰でしゃがんでカバーしているか。
			bool IsLowCover() const noexcept { return m_isLowCover; }
			AimState GetAimState() const noexcept { return m_aimState; }
			// 今の位置で、進む向きの先に壁が無い（壁の端にいる）か。
			bool IsAtEdge() const;

		private:
			// 位置positionから向きdirectionへ、高さheightで壁を探す。見つかれば壁の外向きの水平な法線と距離を返す。
			bool FindWall(
				const Engine::Vector3& position, const Engine::Vector3& direction, float height, float length,
				Engine::Vector3& outNormal, float& outDistance) const;
			// 体の中心と両脇の3か所すべてで、背中側（-coverNormal）に同じ向きの壁があるか（体が全部壁の陰か）。
			bool IsBodyCovered(const Engine::Vector3& position, const Engine::Vector3& coverNormal) const;
			float GetFollowHeight() const noexcept;
			void Enter(const Engine::Vector3& wallNormal, const Engine::Vector3& input);
			void Exit();
			void UpdateAim(float deltaTime);
			void DrawOverlay();

			PlayerController* m_controller = nullptr;				// 同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			float m_playerRadius = 15.0f;
			float m_reach = 12.0f;
			float m_pushSeconds = 0.2f;
			float m_maxAngle = DirectX::XMConvertToRadians(35.0f);
			float m_sideSpeed = 40.0f;
			float m_leanDistance = 32.0f;
			float m_leanSeconds = 0.15f;

			float m_pushTimer = 0.0f;
			bool m_isLowCover = false;
			bool m_wasCrouching = false;
			Engine::Vector3 m_lastValidPosition = Engine::Vector3::Zero;
			// 構えの様子。端から出る前のカバーの位置と、出している度合い（0〜1）。
			AimState m_aimState = AimState::None;
			Engine::Vector3 m_coverPosition = Engine::Vector3::Zero;
			float m_leanBlend = 0.0f;
			std::uint64_t m_overlayFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
