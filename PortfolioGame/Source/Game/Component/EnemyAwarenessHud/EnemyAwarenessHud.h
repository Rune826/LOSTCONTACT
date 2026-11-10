#pragma once

#include <cstdint>

#include "../../../Engine/Component/Component.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class EnemyController;
		class EnemyVision;

		// 鬼の頭上へ気づきゲージを描く製品表示。追跡中は赤、それ以外（不審・捜索）は黄色で示し、空の間は描かない。
		// 物音を調べに行っている間は、ゲージの上に黄色い「？」を出す。
		// 同じGameObjectのEnemyVisionとEnemyControllerを読むだけで、判定や状態は変えない。
		// 同じGameObjectへEnemyVisionとEnemyControllerを先に追加しておく。
		class EnemyAwarenessHud final : public Engine::Component::Component {
		public:
			// gaugeHeightは鬼の足元からゲージの中心までの高さ。
			explicit EnemyAwarenessHud(float gaugeHeight) noexcept;

			void Init() override;
			void Uninit() override;

			// 気づきゲージを出す高さを、鬼の調整値として出す。
			const char* GetTypeName() const noexcept override { return "EnemyAwarenessHud"; }
			void Reflect(Engine::Editor::PropertyVisitor& visitor) override;

		private:
			void DrawOverlay();

			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			EnemyVision* m_vision = nullptr;						// 同じGameObjectが所有する。
			EnemyController* m_controller = nullptr;				// 同じGameObjectが所有する。
			float m_gaugeHeight = 0.0f;
			std::uint64_t m_overlayFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
