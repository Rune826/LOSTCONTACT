#pragma once

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class ModelRenderer;
	}
}

namespace Game {
	namespace Component {
		class EnemyController;

		// 麻酔銃で眠っている鬼の見た目を変える。体を暗い色にし、目（バイザー）を消す。
		// Transform・Colliderは変えないので、眠っていても当たり判定はそのまま残る。
		// 同じGameObjectのEnemyControllerと、体・目のModelRendererを使う。
		class EnemySleepVisual final : public Engine::Component::Component {
		public:
			EnemySleepVisual(
				const EnemyController* controller,
				Engine::Component::ModelRenderer* body,
				Engine::Component::ModelRenderer* visor,
				const Engine::Color& awakeColor,
				const Engine::Color& sleepingColor) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

		private:
			void Apply(bool sleeping) noexcept;

			const EnemyController* m_controller = nullptr;			// 同じGameObjectが所有する。
			Engine::Component::ModelRenderer* m_body = nullptr;		// 同じGameObjectが所有する。
			Engine::Component::ModelRenderer* m_visor = nullptr;	// 同じGameObjectが所有する。
			Engine::Color m_awakeColor;
			Engine::Color m_sleepingColor;
			bool m_isSleepingShown = false;
		};
	} // namespace Component
} // namespace Game
