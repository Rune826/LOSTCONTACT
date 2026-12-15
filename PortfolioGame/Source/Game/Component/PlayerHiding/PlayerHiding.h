//! @file PlayerHiding.h
//! @brief Playerが隠れ場所に出入りするPlayerHidingコンポーネント

#pragma once

#include <cstdint>
#include <vector>

#include "../../../Engine/Component/Component.h"

namespace Engine {
	namespace Component {
		class Collider;
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class CharacterFigure;
		class EnemyVision;
		class HidingSpot;
		class PlayerController;

		//! Playerが隠れ場所に出入りする。隠れ場所の正面から使える距離でEを押すと入り、もう一度Eで出る。
		//! @detail 入ると隠れ場所の正面へ立ち位置をそろえ、姿（CharacterFigure）と当たり判定（Collider）を消して操作を止める。
		//! 出ると正面に姿を戻す。入る瞬間にPlayerが見えていたEnemyには、視認係数を100にして見つかったことにする。
		//! 隠れ中は画面の端を暗くし、近くでは「E 隠れる」、中では「E 出る」を出す（ゲームUI）。
		//!
		//! 隠れ場所・Enemyの視界は別GameObjectの非所有参照。
		//! Sceneは、Playerをそれらより先に作り、作った逆順に破棄する（Playerはそれらより後に破棄される）。
		//! Uninitでは参照を手放すだけで、指す先には触らない。
		class PlayerHiding final : public Engine::Component::Component {
		public:
			//  同じGameObjectの操作・姿・当たり判定を受け取って作る。
			//! @param [in] controller 同じGameObjectのPlayerController。無いと、Initでこのコンポーネントを止める
			//! @param [in] figure     同じGameObjectのCharacterFigure（隠れている間は消す）。無いと、Initで止める
			//! @param [in] collider   同じGameObjectのCollider（隠れている間は止める）。無いと、Initで止める
			PlayerHiding(
				PlayerController* controller,
				CharacterFigure* figure,
				Engine::Component::Collider* collider) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void Uninit() override;

			//  使える隠れ場所を登録する。
			//! @param [in] spot 隠れ場所（所有しない）。nullptrなら何もしない
			void AddHidingSpot(HidingSpot* spot);
			//  入る瞬間を見ているかを調べる、Enemyの視界を登録する。
			//! @param [in] watcher Enemyの視界（所有しない）。nullptrなら何もしない
			void AddWatcher(EnemyVision* watcher);

			//  Eを押した時と同じく、隠れていれば出て、近くに隠れ場所があれば入る。
			//! @retval true  出た・入った
			//! @retval false 止まっている・出入りを止められている・操作を止められている・近くに隠れ場所が無い
			bool RequestToggle();
			//! 出入りできなくするかを設定する。決着した後にStageFlowが使う。
			//! @param [in] locked trueの間は出入りできない
			void SetLocked(bool locked) noexcept { m_isLocked = locked; }

			//! 隠れているかを返す。
			//! @retval true  隠れている
			//! @retval false 隠れていない
			bool IsHidden() const noexcept { return m_hiddenSpot != nullptr; }
			//! 隠れる瞬間をEnemyに見られていたかを返す。出るとfalseに戻る。
			//! @retval true  見られていた
			//! @retval false 見られていない・隠れていない
			bool IsExposed() const noexcept { return m_isExposed; }
			//  今の位置から使える、いちばん近い隠れ場所を返す。
			//! @return いちばん近い隠れ場所（正面の位置までの水平距離で比べる）。なければnullptr
			HidingSpot* FindUsableSpot() const;

		private:
			//  spotへ入る（Enemyに見られていたかを調べ、立ち位置をそろえ、姿と当たり判定を消して操作を止める）。
			//! @param [in] spot 入る隠れ場所
			void Enter(HidingSpot* spot);
			//  今の隠れ場所の正面に出て、姿と当たり判定と操作を戻す。
			void Exit();
			//  隠れ中の画面の端の暗さと、出入りの案内を描く。
			void DrawOverlay();

			PlayerController* m_controller = nullptr;				//!< Playerの操作。同じGameObjectが所有する。
			CharacterFigure* m_figure = nullptr;					//!< Playerの姿。同じGameObjectが所有する。
			Engine::Component::Collider* m_collider = nullptr;		//!< Playerの当たり判定。同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;	//!< Playerの位置。同じGameObjectが所有する。
			std::vector<HidingSpot*> m_spots;		//!< 隠れ場所。所有権は持たない。
			std::vector<EnemyVision*> m_watchers;	//!< Enemyの視界。所有権は持たない。
			HidingSpot* m_hiddenSpot = nullptr;		//!< 隠れている隠れ場所。隠れていなければnullptr。
			bool m_isExposed = false;				//!< 隠れる瞬間をEnemyに見られていたか
			bool m_isLocked = false;				//!< trueの間は出入りできない
			std::uint64_t m_uiFunctionId = 0;		//!< GameUIへ登録した描画の関数のID
		};
	} // namespace Component
} // namespace Game
