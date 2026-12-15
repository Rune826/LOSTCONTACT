//! @file PlayerHealth.h
//! @brief Playerの体力（撃たれると減り、時間で戻る）を持つPlayerHealthコンポーネント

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
		class PlayerHiding;

		//! Playerの体力（企画書「体力とリトライ」）。Enemyの弾が当たると減り、時間で戻る。
		//! @detail 戻る速さは「どれだけ動いているか」で決まる：止まっているほど速く、走っている間はほとんど戻らない。
		//! 撃たれた直後の数秒は戻らない。
		//!
		//! どれだけ動いているかは、実際に動いた速さ（押し戻し後の位置の差）と、入力どおりに進めた時の速さの大きい方で見る。
		//! 入力だけだと、カバーの横移動が0になる。実際の速さだけだと、壁へ走り続けている間が「止まっている」扱いになる。
		//! 隠れ場所の中は、止まっている扱い。
		//!
		//! 体力が尽きたかどうかはStageFlowが読み、倒れた後（SetDown）は減りも戻りもしない。
		//! 画面には数字もゲージも出さない（PlayerDamageScreenが、画面の端の血と赤みで示す）。
		//!
		//! 押し戻し後の位置で速さを測るためLateUpdateで動く。PlayerControllerの後に追加する。
		class PlayerHealth final : public Engine::Component::Component {
		public:
			//! 直前に受けたダメージ（画面の効果・自己検証用）。
			struct Damage {
				float Amount = 0.0f;									//!< 減った量
				Engine::Vector3 Source = Engine::Vector3::Zero;		//!< 撃った相手の位置（ワールド）
				std::uint32_t Count = 0;								//!< これまでにダメージを受けた回数（Initで0に戻る）
			};

			//  同じGameObjectのPlayerControllerとPlayerHidingを受け取って作る。
			//! @param [in] controller 同じGameObjectのPlayerController。無いと、Initでこのコンポーネントを止める
			//! @param [in] hiding     同じGameObjectのPlayerHiding。無くてもよい
			PlayerHealth(const PlayerController* controller, const PlayerHiding* hiding) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			//  amountだけ体力を減らす。
			//! @param [in] amount         減らす量
			//! @param [in] sourcePosition 撃った相手の位置（撃たれた向きを画面に出すのに使う）
			//! @retval true  体力を減らした
			//! @retval false 倒れた後・無敵の間・体力が尽きている時・0以下か有限でない量で、何もしなかった
			bool ApplyDamage(float amount, const Engine::Vector3& sourcePosition) noexcept;

			//! 今の体力を返す。
			//! @return 今の体力（0〜最大）
			float GetHealth() const noexcept { return m_health; }
			//! 体力の最大を返す。
			//! @return 体力の最大
			float GetMaxHealth() const noexcept { return m_maxHealth; }
			//! 体力の割合を返す。
			//! @return 体力の割合（0〜1）
			float GetRatio() const noexcept { return m_maxHealth > 0.0f ? m_health / m_maxHealth : 0.0f; }
			//! 体力が尽きたかを返す。
			//! @retval true  体力が0以下
			//! @retval false 体力が残っている
			bool IsDepleted() const noexcept { return m_health <= 0.0f; }
			//! 倒れた（StageFlowが決着させた）かを設定する。
			//! @detail 倒れた後は、減りも戻りもしない。
			//! @param [in] down trueで倒れた状態にする
			void SetDown(bool down) noexcept { m_isDown = down; }
			//! 倒れた（StageFlowが決着させた）かを返す。
			//! @retval true  倒れた。減りも戻りもしない
			//! @retval false 倒れていない
			bool IsDown() const noexcept { return m_isDown; }

			//! 直前のLateUpdateで測った、実際に動いた水平の速度を返す。
			//! @detail 短い時間で均してある。Enemyの銃が、横への動きを見るのに使う。
			//! @return 水平の速度（ワールド単位/秒。Yは0）
			const Engine::Vector3& GetHorizontalVelocity() const noexcept { return m_velocity; }
			//! 直前のLateUpdateで、戻る速さを決めるのに使った「動いている速さ」を返す。
			//! @return 動いている速さ（ワールド単位/秒）
			float GetMotionSpeed() const noexcept { return m_motionSpeed; }
			//! 直前のLateUpdateでの、戻る速さを返す。
			//! @return 戻る速さ（体力/秒）。戻していない時は0
			float GetRegenRate() const noexcept { return m_regenRate; }
			//! 撃たれてから、まだ戻り始めていないかを返す。
			//! @retval true  戻り始めるまでの待ちの間
			//! @retval false 待ちは終わっている
			bool IsRegenDelayed() const noexcept { return m_regenDelayTimer > 0.0f; }
			//! 直前に受けたダメージを返す。
			//! @return 直前に受けたダメージ。まだ受けていなければCountが0
			const Damage& GetLastDamage() const noexcept { return m_lastDamage; }

			//  体力を直接決め、倒れた状態と、戻り始めるまでの待ちを解く。
			//! @param [in] health 体力。0〜最大に収める。有限でなければ何もしない
			void SetHealth(float health) noexcept;
			//  体力を最大まで戻し、倒れた状態と、戻り始めるまでの待ちを解く。
			void ResetHealth() noexcept;
			//! ダメージを受けないかを設定する。
			//! @detail trueの間はダメージを受けない（自己検証でEnemyの動きだけを見る時・性能の計測・クリアした後）。
			//! @param [in] invulnerable trueでダメージを受けなくする
			void SetInvulnerable(bool invulnerable) noexcept { m_isInvulnerable = invulnerable; }
			//! ダメージを受けない状態かを返す。
			//! @retval true  ダメージを受けない
			//! @retval false ダメージを受ける
			bool IsInvulnerable() const noexcept { return m_isInvulnerable; }

			//  動いている速さspeedの時に、1秒で戻る体力を返す。
			//! @param [in] speed 動いている速さ（ワールド単位/秒）
			//! @return 1秒で戻る体力
			float ComputeRegenRate(float speed) const noexcept;

			//! 型名「PlayerHealth」を返す。
			//! @return "PlayerHealth"
			const char* GetTypeName() const noexcept override { return "PlayerHealth"; }
			//  体力の最大・戻り始めるまでの秒数・戻る速さを、Playerの調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			const PlayerController* m_controller = nullptr;			//!< Playerの操作。同じGameObjectが所有する。
			const PlayerHiding* m_hiding = nullptr;					//!< 隠れ場所の出入り。同じGameObjectが所有する。無くてもよい
			Engine::Component::Transform* m_transform = nullptr;	//!< Playerの位置。同じGameObjectが所有する。

			//--------------------------------------------------------------
			//! @name 調整値
			//! @detail 企画書には数値を載せない。正本はPrefabs.json、無いキーはここの初期値。
			//--------------------------------------------------------------
			//!@{

			float m_maxHealth = 100.0f;			//!< 体力の最大
			float m_regenDelaySeconds = 4.0f;	//!< 撃たれてから戻り始めるまでの秒数
			float m_regenStill = 12.0f;			//!< 止まっている時に1秒で戻る体力
			float m_regenWalk = 5.0f;			//!< 歩いている時に1秒で戻る体力
			float m_regenRun = 0.5f;			//!< 走っている時に1秒で戻る体力

			//!@}

			float m_health = 100.0f;									//!< 今の体力
			float m_regenDelayTimer = 0.0f;								//!< 戻り始めるまでの残り秒数
			float m_motionSpeed = 0.0f;									//!< 直前のLateUpdateで使った「動いている速さ」（ワールド単位/秒）
			float m_regenRate = 0.0f;									//!< 直前のLateUpdateでの戻る速さ（体力/秒）
			Engine::Vector3 m_velocity = Engine::Vector3::Zero;			//!< 実際に動いた水平の速度（短い時間で均した値）
			Engine::Vector3 m_previousPosition = Engine::Vector3::Zero;	//!< 前のLateUpdateでの位置
			bool m_hasPreviousPosition = false;							//!< m_previousPositionが使えるか
			bool m_isDown = false;										//!< 倒れたか
			bool m_isInvulnerable = false;								//!< trueの間はダメージを受けない
			//! 起動引数 `--health=` で固定した体力（確認用）。固定していなければ負。
			float m_fixedHealth = -1.0f;
			Damage m_lastDamage;										//!< 直前に受けたダメージ
		};
	} // namespace Component
} // namespace Game
