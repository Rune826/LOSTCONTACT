//! @file EnemyAwarenessHud.h
//! @brief Enemyの頭上へ状態の印を描くEnemyAwarenessHudコンポーネント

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

		//! Enemyの頭上へ、状態の印を描くゲームUI。
		//! @detail 捜索の間は黄色い「？」、発見の反応中は赤い「！」、眠っている間は「Zz」。
		//! 視認係数そのものは内部の値なので、画面には出さない（企画書「画面表示（HUD）」）。
		//!
		//! 同じGameObjectのEnemyControllerを読むだけで、判定や状態は変えない。
		//! 同じGameObjectへEnemyControllerを先に追加しておく。
		class EnemyAwarenessHud final : public Engine::Component::Component {
		public:
			//  印を出す高さを受け取って作る。
			//! @param [in] gaugeHeight Enemyの足元から印の中心までの高さ
			explicit EnemyAwarenessHud(float gaugeHeight) noexcept;

			void Init() override;
			void Uninit() override;

			//! 型名「EnemyAwarenessHud」を返す。
			//! @return "EnemyAwarenessHud"
			const char* GetTypeName() const noexcept override { return "EnemyAwarenessHud"; }
			//  印を出す高さを、Enemyの調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			//  Enemyの状態に合う印を、頭上の画面の位置へ描く。
			void DrawOverlay();

			Engine::Component::Transform* m_transform = nullptr;	//!< Enemyの位置。同じGameObjectが所有する。
			EnemyController* m_controller = nullptr;				//!< Enemyの状態を読む相手。同じGameObjectが所有する。
			float m_gaugeHeight = 0.0f;								//!< Enemyの足元から印の中心までの高さ
			std::uint64_t m_uiFunctionId = 0;						//!< ゲームUIへ登録した描画の番号（解除に使う）
		};
	} // namespace Component
} // namespace Game
