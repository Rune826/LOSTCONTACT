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

		// 鬼の頭上へ、状態の印を描くゲームUI。捜索の間は黄色い「？」、発見の反応中は赤い「！」、眠っている間は「Zz」。
		// 視認係数そのものは内部の値なので、画面には出さない（企画書「画面表示（HUD）」）。
		// 同じGameObjectのEnemyControllerを読むだけで、判定や状態は変えない。
		// 同じGameObjectへEnemyControllerを先に追加しておく。
		class EnemyAwarenessHud final : public Engine::Component::Component {
		public:
			// gaugeHeightは鬼の足元から印の中心までの高さ。
			explicit EnemyAwarenessHud(float gaugeHeight) noexcept;

			void Init() override;
			void Uninit() override;

			// 印を出す高さを、鬼の調整値として出す。
			const char* GetTypeName() const noexcept override { return "EnemyAwarenessHud"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			void DrawOverlay();

			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			EnemyController* m_controller = nullptr;				// 同じGameObjectが所有する。
			float m_gaugeHeight = 0.0f;
			std::uint64_t m_uiFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
