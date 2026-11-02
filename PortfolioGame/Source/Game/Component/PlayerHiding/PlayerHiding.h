#pragma once

#include <cstdint>
#include <vector>

#include "../../../Engine/Component/Component.h"

namespace Engine {
	namespace Component {
		class Collider;
		class ModelRenderer;
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class EnemyVision;
		class HidingSpot;
		class PlayerController;

		// 主人公が隠れ場所に出入りする。隠れ場所の正面から使える距離でEを押すと入り、もう一度Eで出る。
		// 入ると隠れ場所の正面へ立ち位置をそろえ、姿（ModelRenderer）と当たり判定（Collider）を消して操作を止める。
		// 出ると正面に姿を戻す。入る瞬間に主人公が見えていた鬼には、気づきゲージを満タンにして見つかったことにする。
		// 隠れ中は画面の端を暗くし、近くでは「E 隠れる」、中では「E 出る」を出す（製品表示）。
		// 隠れ場所・鬼の視界は別GameObjectの非所有参照。Sceneは主人公をそれらより先に、鬼より後に破棄する。
		class PlayerHiding final : public Engine::Component::Component {
		public:
			// controller・model・colliderは同じGameObjectのComponent。
			PlayerHiding(
				PlayerController* controller,
				Engine::Component::ModelRenderer* model,
				Engine::Component::Collider* collider) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void Uninit() override;

			// 使える隠れ場所と、入る瞬間を見ているかを調べる鬼の視界を登録する。
			void AddHidingSpot(HidingSpot* spot);
			void AddWatcher(EnemyVision* watcher);

			// Eを押した時と同じく、隠れていれば出て、近くに隠れ場所があれば入る。出入りしたらtrue。
			// キーボードの代わりに自己検証から呼ぶこともできる。
			bool RequestToggle();
			// trueの間は出入りできない。捕まった後にStageFlowが使う。
			void SetLocked(bool locked) noexcept { m_isLocked = locked; }

			bool IsHidden() const noexcept { return m_hiddenSpot != nullptr; }
			// 隠れる瞬間を鬼に見られていたか。出るとfalseに戻る。
			bool IsExposed() const noexcept { return m_isExposed; }
			// 今の位置から使える、いちばん近い隠れ場所。なければnullptr。
			HidingSpot* FindUsableSpot() const;

		private:
			void Enter(HidingSpot* spot);
			void Exit();
			void DrawOverlay();

			PlayerController* m_controller = nullptr;				// 同じGameObjectが所有する。
			Engine::Component::ModelRenderer* m_model = nullptr;	// 同じGameObjectが所有する。
			Engine::Component::Collider* m_collider = nullptr;		// 同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			std::vector<HidingSpot*> m_spots;		// 隠れ場所。所有権は持たない。
			std::vector<EnemyVision*> m_watchers;	// 鬼の視界。所有権は持たない。
			HidingSpot* m_hiddenSpot = nullptr;		// 隠れている隠れ場所。隠れていなければnullptr。
			bool m_isExposed = false;
			bool m_isLocked = false;
			std::uint64_t m_overlayFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
