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

		// 主人公の体力（企画書「体力とリトライ」）。警備兵の弾が当たると減り、時間で戻る。
		// 戻る速さは「どれだけ動いているか」で決まる：止まっているほど速く、走っている間はほとんど戻らない。撃たれた直後の数秒は戻らない。
		// どれだけ動いているかは、実際に動いた速さ（押し戻し後の位置の差）と、入力どおりに進めた時の速さの大きい方で見る
		// （入力だけだと、カバーの横移動が0になる。実際の速さだけだと、壁へ走り続けている間が「止まっている」扱いになる）。
		// 隠れ場所の中は、止まっている扱い。体力が尽きたかどうかはStageFlowが読み、倒れた後（SetDown）は減りも戻りもしない。
		// 画面には数字もゲージも出さない（PlayerDamageScreenが、画面の端の血と赤みで示す）。
		// 押し戻し後の位置で速さを測るためLateUpdateで動く。PlayerControllerの後に追加する。
		class PlayerHealth final : public Engine::Component::Component {
		public:
			// 直前に受けたダメージ（画面の効果・自己検証用）。
			struct Damage {
				float Amount = 0.0f;									// 減った量
				Engine::Vector3 Source = Engine::Vector3::Zero;		// 撃った相手の位置（ワールド）
				std::uint32_t Count = 0;								// これまでにダメージを受けた回数
			};

			// controllerとhidingは同じGameObjectのComponent（hidingは無くてもよい）。
			PlayerHealth(const PlayerController* controller, const PlayerHiding* hiding) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// amountだけ体力を減らす。sourcePositionは撃った相手の位置（撃たれた向きを画面に出すのに使う）。
			// 倒れた後・無敵の間・0以下の量は何もしない。減らしたらtrue。
			bool ApplyDamage(float amount, const Engine::Vector3& sourcePosition) noexcept;

			float GetHealth() const noexcept { return m_health; }
			float GetMaxHealth() const noexcept { return m_maxHealth; }
			// 体力の割合（0〜1）。
			float GetRatio() const noexcept { return m_maxHealth > 0.0f ? m_health / m_maxHealth : 0.0f; }
			// 体力が尽きたか。
			bool IsDepleted() const noexcept { return m_health <= 0.0f; }
			// 倒れた（StageFlowが決着させた）か。倒れた後は、減りも戻りもしない。
			void SetDown(bool down) noexcept { m_isDown = down; }
			bool IsDown() const noexcept { return m_isDown; }

			// 直前のLateUpdateで測った、実際に動いた水平の速さ（ワールド単位/秒。短い時間で均してある）。警備兵の銃が、横への動きを見るのに使う。
			const Engine::Vector3& GetHorizontalVelocity() const noexcept { return m_velocity; }
			// 直前のLateUpdateで、戻る速さを決めるのに使った「動いている速さ」（ワールド単位/秒）と、その時の戻る速さ（体力/秒）。
			float GetMotionSpeed() const noexcept { return m_motionSpeed; }
			float GetRegenRate() const noexcept { return m_regenRate; }
			// 撃たれてから、まだ戻り始めていないか。
			bool IsRegenDelayed() const noexcept { return m_regenDelayTimer > 0.0f; }
			const Damage& GetLastDamage() const noexcept { return m_lastDamage; }

			// 体力を直接決める・最大まで戻す（リトライ・自己検証・確認用のキー）。倒れた状態と、戻り始めるまでの待ちも解く。
			void SetHealth(float health) noexcept;
			void ResetHealth() noexcept;
			// trueの間はダメージを受けない（自己検証で警備兵の動きだけを見る時・性能の計測・クリアした後）。
			void SetInvulnerable(bool invulnerable) noexcept { m_isInvulnerable = invulnerable; }
			bool IsInvulnerable() const noexcept { return m_isInvulnerable; }

			// 動いている速さspeedの時に、1秒で戻る体力。止まる・歩き・走りの3点を、速さで直線に補間する。
			float ComputeRegenRate(float speed) const noexcept;

			// 体力の最大・戻り始めるまでの秒数・戻る速さを、主人公の調整値として出す。
			const char* GetTypeName() const noexcept override { return "PlayerHealth"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			const PlayerController* m_controller = nullptr;			// 同じGameObjectが所有する。
			const PlayerHiding* m_hiding = nullptr;					// 同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。

			// 調整値（企画書には数値を載せない。正本はPrefabs.json、無いキーはここの初期値）。
			float m_maxHealth = 100.0f;
			// 撃たれてから戻り始めるまでの秒数。
			float m_regenDelaySeconds = 4.0f;
			// 1秒で戻る体力：止まっている時・歩いている時・走っている時。
			float m_regenStill = 12.0f;
			float m_regenWalk = 5.0f;
			float m_regenRun = 0.5f;

			float m_health = 100.0f;
			float m_regenDelayTimer = 0.0f;
			float m_motionSpeed = 0.0f;
			float m_regenRate = 0.0f;
			Engine::Vector3 m_velocity = Engine::Vector3::Zero;
			Engine::Vector3 m_previousPosition = Engine::Vector3::Zero;
			bool m_hasPreviousPosition = false;
			bool m_isDown = false;
			bool m_isInvulnerable = false;
			// 起動引数 --health= で固定した体力（確認用）。固定していなければ負。
			float m_fixedHealth = -1.0f;
			Damage m_lastDamage;
		};
	} // namespace Component
} // namespace Game
