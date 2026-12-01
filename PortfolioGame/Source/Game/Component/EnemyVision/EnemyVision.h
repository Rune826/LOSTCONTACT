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

		// 鬼の頭が向いている前方の扇形に主人公が見えているかを調べ、見えている間だけ視認係数（0～100）を上げる。
		// 押し戻し後の位置で判定するためLateUpdateで動き、結果は次フレームのEnemyController::Updateが使う。
		// 見えているかは、目の高さから主人公の頭と胴への視線が壁・床に遮られないかをレイで確かめる。
		// 主人公の姿勢（しゃがみ・走り）が分かれば、視線を通す高さと視認係数の上がる速さを変える。
		// 主人公が隠れ場所に隠れている間は見えない（隠れる瞬間を見られていた時は、隠れ場所の中でも見えている扱いにする）。
		// 鬼が眠っている間（SetBlinded）は何も見ない。
		class EnemyVision final : public Engine::Component::Component {
		public:
			// targetは主人公のTransform（足元）。Sceneが所有し、このComponentより長く生存させる。
			explicit EnemyVision(Engine::Component::Transform* target) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 見る相手を差し替える。nullptrにすると何も見えず、視認係数は下がっていく。
			void SetTarget(Engine::Component::Transform* target) noexcept;

			// 見える水平距離と、正面から左右それぞれの角度（ラジアン）。
			void SetViewDistance(float distance) noexcept;
			float GetViewDistance() const noexcept { return m_viewDistance; }
			void SetHalfAngle(float radians) noexcept;
			float GetHalfAngle() const noexcept { return m_halfAngle; }

			// 頭の向き（体＝Transformの向きからのずれ。ラジアン。+Xの側へ向くと正）。扇形はこの向きを正面にする。
			// EnemyControllerが毎フレーム渡す（見回しは体を止めて頭だけで見るので、見える範囲も頭に付いて動く）。
			void SetLookYaw(float radians) noexcept;
			float GetLookYaw() const noexcept { return m_lookYaw; }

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
			// 立って歩く時を1倍とした視認係数の上がる速さの倍率（しゃがみ・走り）。
			void SetPostureFillMultipliers(float crouching, float running) noexcept;
			// 伏せている時（匍匐）の視認係数の上がる速さの倍率。
			void SetProneFillMultiplier(float prone) noexcept;

			// nearDistance以内ならnearFillSeconds、見える距離いっぱいならfarFillSecondsで0から100になる。
			// 間の距離は秒数を直線補間する。
			void SetFillSeconds(float nearDistance, float nearFillSeconds, float farFillSeconds) noexcept;
			// 視認係数の上がる倍率と、見えていない間に1秒で下がる量。EnemyControllerが状態に合わせて毎フレーム渡す。
			void SetVisibilityRates(float riseMultiplier, float decayPerSecond) noexcept;

			// 視認係数の上限。
			static constexpr float MaxVisibility = 100.0f;
			// 視認係数（0～100）。主人公にどれだけ気づいたか。100で発見。
			float GetVisibility() const noexcept { return m_visibility; }
			// 視認係数を0にし、見えていた記録も消す。自己検証で条件をそろえる時などに使う。
			void ResetVisibility() noexcept;
			// 視認係数を100にし、lastSeenPositionで見つけたことにする。隠れる瞬間を見られた時に使う。
			void ForceFullVisibility(const Engine::Vector3& lastSeenPosition) noexcept;
			// 視認係数を少なくともlevelまで上げ、lookPositionを最後に見た位置にする。眠りから覚めた時に使う。
			void RaiseVisibility(float level, const Engine::Vector3& lookPosition) noexcept;
			// 視認係数を少なくともlevelまで上げる（最後に見た位置は変えない）。捜索に入った時に使う。
			void RaiseVisibility(float level) noexcept;
			// 視認係数をlevelにする。発見・戦闘態勢で100に保つ時に使う。
			void SetVisibility(float level) noexcept;
			// trueの間は何も見ず、視認係数を0のままにする。鬼が麻酔銃で眠っている間に使う。
			void SetBlinded(bool blinded) noexcept;
			// 止める（決着した後）。止めている間は見ず、視認係数も今の値のまま動かさない。
			void SetPaused(bool paused) noexcept { m_isPaused = paused; }
			bool IsBlinded() const noexcept { return m_isBlinded; }
			// 主人公以外の点（眠っている鬼など）が、扇形の範囲内で視線も通るか。眠っている間は見えない。
			bool CanSeePoint(const Engine::Vector3& point);
			// 直前のLateUpdateで主人公が見えていたか。
			bool CanSeeTarget() const noexcept { return m_canSeeTarget; }
			// 今の鬼と主人公の位置・向き・姿勢で、主人公が見えるか（扇形と視線。視認係数や見えていた記録は変えない）。
			// 隠れる瞬間を見られたかを、その場で確かめる時に使う。眠っている間・隠れた後は見えない。
			bool CanSeeTargetNow();
			// 今の位置関係で、主人公のどこを狙えるか（警備兵の銃が、撃つ瞬間に呼ぶ）。扇形の範囲と視線は、見えているかの判定と同じ。
			// 胴へ視線が通れば胴、胴が物陰で頭だけ見えていれば頭（outHeadOnlyがtrue）。どこも見えなければfalse。
			bool FindAimPoint(Engine::Vector3& outPoint, bool& outHeadOnly);
			// 最後に見えた主人公の足元の位置。一度も見ていなければfalse。
			bool HasLastSeenPosition() const noexcept { return m_hasLastSeenPosition; }
			const Engine::Vector3& GetLastSeenPosition() const noexcept {
				return m_lastSeenPosition;
			}

			// 視界の扇形を、エディタのギズモとして床の上に描く。
			void OnDrawGizmos() override;

			// 視界の広さ・視線の高さ・視認係数の上がる速さを、鬼の調整値として出す。
			const char* GetTypeName() const noexcept override { return "EnemyVision"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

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
			float m_lookYaw = 0.0f;		// 頭の向き（体からのずれ）
			float m_viewDistance = 600.0f;
			float m_halfAngle = DirectX::XMConvertToRadians(45.0f);
			float m_eyeHeight = 80.0f;
			float m_targetHeadHeight = 80.0f;
			float m_targetChestHeight = 45.0f;
			float m_targetCrouchHeadHeight = 50.0f;
			float m_targetCrouchChestHeight = 27.5f;	// しゃがんだ背丈55の半分（組み立てと Prefabs.json も同じ）
			float m_crouchingFillMultiplier = 0.5f;
			// 伏せた体の高さ（企画書「匍匐（初版の値）」の仮の高さ25）に合わせた、視線を通す高さと、視認係数の倍率。
			float m_targetProneHeadHeight = 20.0f;
			float m_targetProneChestHeight = 12.0f;
			float m_proneFillMultiplier = 0.25f;
			float m_runningFillMultiplier = 1.5f;
			float m_nearDistance = 150.0f;
			float m_nearFillSeconds = 0.9f;
			float m_farFillSeconds = 3.6f;
			// 上がる倍率と、見えていない間に1秒で下がる量。EnemyControllerが渡すまでは、巡回・警戒と同じ値。
			float m_riseMultiplier = 1.0f;
			float m_decayPerSecond = 12.5f;

			float m_visibility = 0.0f;
			Engine::Vector3 m_lastSeenPosition = Engine::Vector3::Zero;
			bool m_canSeeTarget = false;
			bool m_hasLastSeenPosition = false;
			bool m_isBlinded = false;
			bool m_isPaused = false;	// 決着して止めているか

		};
	} // namespace Component
} // namespace Game
