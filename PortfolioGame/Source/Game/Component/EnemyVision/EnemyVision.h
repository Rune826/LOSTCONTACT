#pragma once

#include <cstdint>
#include <string>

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

		// 鬼の前方の扇形に主人公が見えているかを調べ、見えている間だけ気づきゲージを溜める。
		// 押し戻し後の位置で判定するためLateUpdateで動き、結果は次フレームのEnemyController::Updateが使う。
		// 見えているかは、目の高さから主人公の頭と胴への視線が壁・床に遮られないかをレイで確かめる。
		// 主人公の姿勢（しゃがみ・走り）が分かれば、視線を通す高さとゲージの溜まる速さを変える。
		// 主人公が隠れ場所に隠れている間は見えない。鬼が眠っている間（SetBlinded）は何も見ない。
		class EnemyVision final : public Engine::Component::Component {
		public:
			// targetは主人公のTransform（足元）。Sceneが所有し、このComponentより長く生存させる。
			explicit EnemyVision(Engine::Component::Transform* target) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 見る相手を差し替える。nullptrにすると何も見えず、ゲージは減っていく。
			void SetTarget(Engine::Component::Transform* target) noexcept;

			// 見える水平距離と、正面から左右それぞれの角度（ラジアン）。
			void SetViewDistance(float distance) noexcept;
			float GetViewDistance() const noexcept { return m_viewDistance; }
			void SetHalfAngle(float radians) noexcept;
			float GetHalfAngle() const noexcept { return m_halfAngle; }

			// 鬼の足元から目までの高さ。
			void SetEyeHeight(float height) noexcept;
			float GetEyeHeight() const noexcept { return m_eyeHeight; }
			// 主人公の足元から、視線を通す頭と胴までの高さ。立っている時・しゃがんでいる時・伏せている時で別に持つ。
			void SetTargetSightHeights(float headHeight, float chestHeight) noexcept;
			void SetTargetCrouchSightHeights(float headHeight, float chestHeight) noexcept;
			void SetTargetProneSightHeights(float headHeight, float chestHeight) noexcept;

			// 主人公の姿勢を読むPlayerController。Sceneが所有し、このComponentより長く生存させる。
			// nullptrなら常に立って歩いているものとして扱う。
			void SetTargetPosture(const PlayerController* posture) noexcept { m_targetPosture = posture; }
			// 主人公が隠れているかを読むPlayerHiding。nullptrなら常に隠れていないものとして扱う。
			void SetTargetHiding(const PlayerHiding* hiding) noexcept { m_targetHiding = hiding; }
			// 立って歩く時を1倍としたゲージの溜まる速さの倍率（しゃがみ・走り）。
			void SetPostureFillMultipliers(float crouching, float running) noexcept;
			// 伏せている時（匍匐）のゲージの溜まる速さの倍率。
			void SetProneFillMultiplier(float prone) noexcept;

			// nearDistance以内ならnearFillSeconds、見える距離いっぱいならfarFillSecondsで満タンになる。
			// 間の距離は秒数を直線補間する。
			void SetFillSeconds(float nearDistance, float nearFillSeconds, float farFillSeconds) noexcept;
			// 視界から外れたとき、満タンから空になるまでの秒数。
			void SetDrainSeconds(float seconds) noexcept;

			// 気づきゲージ（0～1）。1で発見。
			float GetAwareness() const noexcept { return m_awareness; }
			// ゲージを空にし、見えていた記録も消す。自己検証で条件をそろえる時などに使う。
			void ResetAwareness() noexcept;
			// ゲージを満タンにし、lastSeenPositionで見つけたことにする。隠れる瞬間を見られた時に使う。
			void ForceFullAwareness(const Engine::Vector3& lastSeenPosition) noexcept;
			// ゲージを少なくともlevelまで上げ、lookPositionを最後に見た位置にする（不審にする）。眠りから覚めた時に使う。
			void SetSuspicion(float level, const Engine::Vector3& lookPosition) noexcept;
			// trueの間は何も見ず、ゲージを空のままにする。鬼が麻酔銃で眠っている間に使う。
			void SetBlinded(bool blinded) noexcept;
			// 止める（決着した後）。止めている間は見ず、ゲージも今の値のまま動かさない。
			void SetPaused(bool paused) noexcept { m_isPaused = paused; }
			bool IsBlinded() const noexcept { return m_isBlinded; }
			// 主人公以外の点（眠っている鬼など）が、扇形の範囲内で視線も通るか。眠っている間は見えない。
			bool CanSeePoint(const Engine::Vector3& point);
			// 直前のLateUpdateで主人公が見えていたか。
			bool CanSeeTarget() const noexcept { return m_canSeeTarget; }
			// 今の鬼と主人公の位置・向き・姿勢で、主人公が見えるか（扇形と視線。ゲージや見えていた記録は変えない）。
			// 隠れる瞬間を見られたかを、その場で確かめる時に使う。眠っている間・隠れた後は見えない。
			bool CanSeeTargetNow();
			// 最後に見えた主人公の足元の位置。一度も見ていなければfalse。
			bool HasLastSeenPosition() const noexcept { return m_hasLastSeenPosition; }
			const Engine::Vector3& GetLastSeenPosition() const noexcept {
				return m_lastSeenPosition;
			}

			// 視界の扇形を、エディタのギズモとして床の上に描く。
			void OnDrawGizmos() override;

			// 視界の広さ・視線の高さ・気づきゲージの速さを、鬼の調整値として出す。
			const char* GetTypeName() const noexcept override { return "EnemyVision"; }
			void Reflect(Engine::Editor::PropertyVisitor& visitor) override;

		private:
			void ResolveTransform() noexcept;
			// 扇形の範囲と視線の両方を満たすか。見えていれば水平距離を返す。
			bool CheckSight(float& outDistance);
			// pointが扇形の範囲（水平の距離と角度）に入っているか。入っていれば水平距離を返す。
			bool IsInViewFan(const Engine::Vector3& point, float& outDistance) const noexcept;
			// fromからtoまでの間に、壁・床がなければtrue。
			bool IsLineClear(const Engine::Vector3& from, const Engine::Vector3& to);
			float GetFillSeconds(float distance) const noexcept;
			float GetPostureFillMultiplier() const noexcept;
			bool IsTargetCrouching() const noexcept;
			Engine::Vector3 GetForward() const noexcept;

			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			Engine::Component::Transform* m_target = nullptr;		// 主人公のTransform。所有権は持たない。
			const PlayerController* m_targetPosture = nullptr;		// 主人公の姿勢。所有権は持たない。
			const PlayerHiding* m_targetHiding = nullptr;			// 主人公が隠れているか。所有権は持たない。
			float m_viewDistance = 600.0f;
			float m_halfAngle = DirectX::XMConvertToRadians(45.0f);
			float m_eyeHeight = 80.0f;
			float m_targetHeadHeight = 80.0f;
			float m_targetChestHeight = 45.0f;
			float m_targetCrouchHeadHeight = 50.0f;
			float m_targetCrouchChestHeight = 27.5f;	// しゃがんだ背丈55の半分（組み立てと Prefabs.json も同じ）
			float m_crouchingFillMultiplier = 0.5f;
			// 伏せた体の高さ（企画書「匍匐（初版の値）」の仮の高さ25）に合わせた、視線を通す高さと、ゲージの倍率。
			float m_targetProneHeadHeight = 20.0f;
			float m_targetProneChestHeight = 12.0f;
			float m_proneFillMultiplier = 0.25f;
			float m_runningFillMultiplier = 1.5f;
			float m_nearDistance = 150.0f;
			float m_nearFillSeconds = 0.5f;
			float m_farFillSeconds = 2.0f;
			float m_drainSeconds = 2.0f;

			float m_awareness = 0.0f;
			Engine::Vector3 m_lastSeenPosition = Engine::Vector3::Zero;
			bool m_canSeeTarget = false;
			bool m_hasLastSeenPosition = false;
			bool m_isBlinded = false;
			bool m_isPaused = false;	// 決着して止めているか

		};
	} // namespace Component
} // namespace Game
