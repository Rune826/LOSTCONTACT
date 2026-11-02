#pragma once

#include "../../../Engine/Component/Component.h"

namespace Engine {
	namespace Component {
		class ModelRenderer;
	}
}

namespace Game {
	namespace Component {
		class PlayerController;

		// しゃがみに合わせて、仮プレイヤーの箱の見た目だけを低くする。立ち⇔しゃがみの間は滑らかに伸縮する。
		// 原点中心の立方体モデルを、底面が足元（Transform位置）に来る縦長の箱へModelRendererの追加行列で変形する。
		// Transform・Collider・カメラは変えない。同じGameObjectのPlayerControllerとModelRendererを使う。
		class PlayerPostureVisual final : public Engine::Component::Component {
		public:
			// modelSizeは立方体モデルの一辺、widthは箱の幅と奥行き、heightは立ち・しゃがみの背丈。
			PlayerPostureVisual(
				PlayerController* controller,
				Engine::Component::ModelRenderer* model,
				float modelSize,
				float width,
				float standingHeight,
				float crouchingHeight) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 背丈が変わる速さ（units/s）。
			void SetHeightChangeSpeed(float speed) noexcept;
			float GetCurrentHeight() const noexcept { return m_currentHeight; }

		private:
			void ApplyPose() noexcept;

			PlayerController* m_controller = nullptr;				// 同じGameObjectが所有する。
			Engine::Component::ModelRenderer* m_model = nullptr;	// 同じGameObjectが所有する。
			float m_modelSize = 1.0f;
			float m_width = 1.0f;
			float m_standingHeight = 1.0f;
			float m_crouchingHeight = 1.0f;
			float m_currentHeight = 1.0f;
			float m_heightChangeSpeed = 300.0f;
		};
	} // namespace Component
} // namespace Game
