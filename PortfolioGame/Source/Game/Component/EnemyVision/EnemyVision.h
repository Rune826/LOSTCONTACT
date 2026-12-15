//! @file EnemyVision.h
//! @brief Enemyの視界（前方の扇形と視線）でPlayerを見て、視認係数を上げ下げするEnemyVisionコンポーネント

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

		//! Enemyの頭が向いている前方の扇形にPlayerが見えているかを調べ、見えている間だけ視認係数（0～100）を上げる。
		//! @detail 押し戻し後の位置で判定するためLateUpdateで動き、結果は次フレームのEnemyController::Updateが使う。
		//!
		//! 見えているかは、目の高さからPlayerの頭と胴への視線が壁・床に遮られないかをレイで確かめる。
		//! Playerの姿勢（しゃがみ・走り）が分かれば、視線を通す高さと視認係数の上がる速さを変える。
		//!
		//! Playerが隠れ場所に隠れている間は見えない（隠れる瞬間を見られていた時は、隠れ場所の中でも見えている扱いにする）。
		//! Enemyが眠っている間（SetBlinded）は何も見ない。
		class EnemyVision final : public Engine::Component::Component {
		public:
			//  見る相手を受け取って作る。
			//! @param [in] target PlayerのTransform（足元）。Sceneが所有し、このComponentより長く生存させる
			explicit EnemyVision(Engine::Component::Transform* target) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			//  見る相手を差し替える。
			//! @param [in] target 見る相手のTransform。nullptrにすると何も見えず、視認係数は下がっていく
			void SetTarget(Engine::Component::Transform* target) noexcept;

			//  見える水平距離を設定する。
			//! @param [in] distance 見える水平距離。0以下か有限でなければ何もしない
			void SetViewDistance(float distance) noexcept;
			//! 見える水平距離を返す。
			//! @return 見える水平距離
			float GetViewDistance() const noexcept { return m_viewDistance; }
			//  正面から左右それぞれの角度を設定する。
			//! @param [in] radians 正面から左右それぞれの角度（ラジアン）。0以下・180度以上・有限でなければ何もしない
			void SetHalfAngle(float radians) noexcept;
			//! 正面から左右それぞれの角度を返す。
			//! @return 正面から左右それぞれの角度（ラジアン）
			float GetHalfAngle() const noexcept { return m_halfAngle; }

			//  頭の向きを設定する。扇形はこの向きを正面にする。
			//! @param [in] radians 頭の向き（体＝Transformの向きからのずれ。ラジアン。+Xの側へ向くと正）。有限でなければ何もしない
			void SetLookYaw(float radians) noexcept;
			//! 頭の向きを返す。
			//! @return 頭の向き（体＝Transformの向きからのずれ。ラジアン。+Xの側へ向くと正）
			float GetLookYaw() const noexcept { return m_lookYaw; }

			//  目の高さを設定する。
			//! @param [in] height Enemyの足元から目までの高さ。有限でなければ何もしない
			void SetEyeHeight(float height) noexcept;
			//! 目の高さを返す。
			//! @return Enemyの足元から目までの高さ
			float GetEyeHeight() const noexcept { return m_eyeHeight; }
			//  Playerが立っている時に視線を通す高さを設定する。
			//! @param [in] headHeight  Playerの足元から、視線を通す頭までの高さ
			//! @param [in] chestHeight Playerの足元から、視線を通す胴までの高さ
			void SetTargetSightHeights(float headHeight, float chestHeight) noexcept;
			//  Playerがしゃがんでいる時に視線を通す高さを設定する。
			//! @param [in] headHeight  Playerの足元から、視線を通す頭までの高さ
			//! @param [in] chestHeight Playerの足元から、視線を通す胴までの高さ
			void SetTargetCrouchSightHeights(float headHeight, float chestHeight) noexcept;
			//  Playerが伏せている時に視線を通す高さを設定する。
			//! @param [in] headHeight  Playerの足元から、視線を通す頭までの高さ
			//! @param [in] chestHeight Playerの足元から、視線を通す胴までの高さ
			void SetTargetProneSightHeights(float headHeight, float chestHeight) noexcept;

			//! Playerの姿勢を読むPlayerControllerを設定する。
			//! @detail Sceneが所有し、このComponentより長く生存させる。
			//! @param [in] posture Playerの姿勢を読むPlayerController。nullptrなら常に立って歩いているものとして扱う
			void SetTargetPosture(const PlayerController* posture) noexcept { m_targetPosture = posture; }
			//! Playerが隠れているかを読むPlayerHidingを設定する。
			//! @param [in] hiding Playerが隠れているかを読むPlayerHiding。nullptrなら常に隠れていないものとして扱う
			void SetTargetHiding(const PlayerHiding* hiding) noexcept { m_targetHiding = hiding; }
			//  しゃがみ・走りの時の、視認係数の上がる速さの倍率を設定する。
			//! @param [in] crouching しゃがみの倍率（立って歩く時を1倍とする）
			//! @param [in] running   走りの倍率（立って歩く時を1倍とする）
			void SetPostureFillMultipliers(float crouching, float running) noexcept;
			//  伏せている時（匍匐）の、視認係数の上がる速さの倍率を設定する。
			//! @param [in] prone 匍匐の倍率（立って歩く時を1倍とする）
			void SetProneFillMultiplier(float prone) noexcept;

			//  視認係数が0から100になる秒数を、距離ごとに設定する。
			//! @param [in] nearDistance    これ以内ならnearFillSecondsで100になる距離
			//! @param [in] nearFillSeconds 近い時に0から100になる秒数
			//! @param [in] farFillSeconds  見える距離いっぱいの時に0から100になる秒数（間の距離は秒数を直線補間する）
			void SetFillSeconds(float nearDistance, float nearFillSeconds, float farFillSeconds) noexcept;
			//  視認係数の上がる倍率と、見えていない間に1秒で下がる量を設定する。
			//! @param [in] riseMultiplier 視認係数の上がる倍率
			//! @param [in] decayPerSecond 見えていない間に1秒で下がる量
			void SetVisibilityRates(float riseMultiplier, float decayPerSecond) noexcept;

			//! 視認係数の上限。
			static constexpr float MaxVisibility = 100.0f;
			//! 視認係数を返す。
			//! @return 視認係数（0～100）。Playerにどれだけ気づいたか。100で発見
			float GetVisibility() const noexcept { return m_visibility; }
			//  視認係数を0にし、見えていた記録も消す。
			void ResetVisibility() noexcept;
			//  視認係数を100にし、lastSeenPositionで見つけたことにする。
			//! @param [in] lastSeenPosition 見つけた位置（最後に見た位置にする）
			void ForceFullVisibility(const Engine::Vector3& lastSeenPosition) noexcept;
			//  視認係数を少なくともlevelまで上げ、lookPositionを最後に見た位置にする。
			//! @param [in] level        上げる先の視認係数。有限でなければ何もしない
			//! @param [in] lookPosition 最後に見た位置にする位置
			void RaiseVisibility(float level, const Engine::Vector3& lookPosition) noexcept;
			//  視認係数を少なくともlevelまで上げる（最後に見た位置は変えない）。
			//! @param [in] level 上げる先の視認係数。有限でなければ何もしない
			void RaiseVisibility(float level) noexcept;
			//  視認係数をlevelにする。
			//! @param [in] level 視認係数。0～100に収める。有限でなければ何もしない
			void SetVisibility(float level) noexcept;
			//  何も見ない状態にするかを設定する。
			//! @param [in] blinded trueの間は何も見ず、視認係数を0のままにする
			void SetBlinded(bool blinded) noexcept;
			//! 止めるかを設定する（決着した後）。
			//! @detail 止めている間は見ず、視認係数も今の値のまま動かさない。
			//! @param [in] paused trueで止める
			void SetPaused(bool paused) noexcept { m_isPaused = paused; }
			//! 何も見ない状態かを返す。
			//! @retval true  何も見ない（Enemyが眠っている）
			//! @retval false 見ている
			bool IsBlinded() const noexcept { return m_isBlinded; }
			//  Player以外の点が、扇形の範囲内で視線も通るかを返す。
			//! @param [in] point 調べる点（眠っているEnemyなど）
			//! @retval true  扇形の範囲内で、目の高さから視線が通る
			//! @retval false 範囲の外・視線が遮られる・眠っている
			bool CanSeePoint(const Engine::Vector3& point);
			//! 直前のLateUpdateでPlayerが見えていたかを返す。
			//! @retval true  見えていた
			//! @retval false 見えていなかった
			bool CanSeeTarget() const noexcept { return m_canSeeTarget; }
			//  今のEnemyとPlayerの位置・向き・姿勢で、Playerが見えるかを返す。
			//! @retval true  扇形の範囲内で、頭か胴へ視線が通る
			//! @retval false 見えない（眠っている間・隠れた後も）
			bool CanSeeTargetNow();
			//  今の位置関係で、Playerのどこを狙えるかを返す。
			//! @param [out] outPoint    狙う点（胴か頭）
			//! @param [out] outHeadOnly 胴が物陰で、頭だけ見えている時にtrue
			//! @retval true  狙える所がある
			//! @retval false どこも見えない
			bool FindAimPoint(Engine::Vector3& outPoint, bool& outHeadOnly);
			//! 一度でもPlayerを見たか（最後に見えた位置があるか）を返す。
			//! @retval true  最後に見えた位置がある
			//! @retval false 一度も見ていない
			bool HasLastSeenPosition() const noexcept { return m_hasLastSeenPosition; }
			//! 最後に見えたPlayerの足元の位置を返す。
			//! @return 最後に見えた位置。HasLastSeenPositionがfalseの時は意味を持たない
			const Engine::Vector3& GetLastSeenPosition() const noexcept {
				return m_lastSeenPosition;
			}

			//  視界の扇形を、エディタのギズモとして床の上に描く。
			void OnDrawGizmos() override;

			//! 型名「EnemyVision」を返す。
			//! @return "EnemyVision"
			const char* GetTypeName() const noexcept override { return "EnemyVision"; }
			//  視界の広さ・視線の高さ・視認係数の上がる速さを、Enemyの調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			//  同じGameObjectのTransformを探して覚える。
			void ResolveTransform() noexcept;
			//  扇形の範囲と視線の両方を満たすかを返す。
			//! @param [out] outDistance 見えていれば、水平距離
			//! @retval true  見えている
			//! @retval false 見えていない
			bool CheckSight(float& outDistance);
			//  pointが扇形の範囲（水平の距離と角度）に入っているかを返す。
			//! @param [in]  point       調べる点
			//! @param [out] outDistance 入っていれば、水平距離
			//! @retval true  入っている
			//! @retval false 入っていない
			bool IsInViewFan(const Engine::Vector3& point, float& outDistance) const noexcept;
			//  fromからtoまでの間に、壁・床が無いかを返す。
			//! @param [in] from 視線の始まり
			//! @param [in] to   視線の終わり
			//! @retval true  壁・床が無い
			//! @retval false 遮られている
			bool IsLineClear(const Engine::Vector3& from, const Engine::Vector3& to);
			//  距離distanceで、視認係数が0から100になる秒数を返す。
			//! @param [in] distance Playerまでの水平距離
			//! @return 0から100になる秒数
			float GetFillSeconds(float distance) const noexcept;
			//  Playerの姿勢による、視認係数の上がる速さの倍率を返す。
			//! @return 倍率（立って歩く時を1倍とする）
			float GetPostureFillMultiplier() const noexcept;
			//  Playerがしゃがんでいるかを返す。
			//! @retval true  しゃがんでいる
			//! @retval false しゃがんでいない（姿勢が分からない時も）
			bool IsTargetCrouching() const noexcept;
			//  扇形の正面の向きを返す。
			//! @return 体の向きへ頭の向きのずれを足した、水平の単位ベクトル
			Engine::Vector3 GetForward() const noexcept;

			Engine::Component::Transform* m_transform = nullptr;	//!< Enemyの位置と向き。同じGameObjectが所有する。
			Engine::Component::Transform* m_target = nullptr;		//!< PlayerのTransform。所有権は持たない。
			const PlayerController* m_targetPosture = nullptr;		//!< Playerの姿勢。所有権は持たない。
			const PlayerHiding* m_targetHiding = nullptr;			//!< Playerが隠れているか。所有権は持たない。
			float m_lookYaw = 0.0f;		//!< 頭の向き（体からのずれ）

			//--------------------------------------------------------------
			//! @name 調整値
			//! @detail 企画書には数値を載せない。正本はPrefabs.json、無いキーはここの初期値。
			//--------------------------------------------------------------
			//!@{

			float m_viewDistance = 600.0f;	//!< 見える水平距離
			float m_halfAngle = DirectX::XMConvertToRadians(45.0f);	//!< 正面から左右それぞれの角度（ラジアン）
			float m_eyeHeight = 80.0f;		//!< Enemyの足元から目までの高さ
			float m_targetHeadHeight = 80.0f;	//!< 視線を通すPlayerの頭の高さ（立ち）
			float m_targetChestHeight = 45.0f;	//!< 視線を通すPlayerの胴の高さ（立ち）
			float m_targetCrouchHeadHeight = 50.0f;		//!< 視線を通すPlayerの頭の高さ（しゃがみ）
			//! 視線を通すPlayerの胴の高さ（しゃがみ）。しゃがんだ背丈55の半分（組み立てと Prefabs.json も同じ）
			float m_targetCrouchChestHeight = 27.5f;
			float m_crouchingFillMultiplier = 0.5f;	//!< 視認係数の上がる倍率（しゃがみ）
			//! 視線を通すPlayerの頭の高さ（匍匐）。
			//! @detail 伏せた体の高さ（企画書「匍匐（初版の値）」の仮の高さ25）に合わせる。胴の高さ・倍率も同じ。
			float m_targetProneHeadHeight = 20.0f;
			float m_targetProneChestHeight = 12.0f;	//!< 視線を通すPlayerの胴の高さ（匍匐）
			float m_proneFillMultiplier = 0.25f;	//!< 視認係数の上がる倍率（匍匐）
			float m_runningFillMultiplier = 1.5f;	//!< 視認係数の上がる倍率（走り）
			float m_nearDistance = 150.0f;	//!< 近いとみなす距離
			float m_nearFillSeconds = 0.9f;	//!< 近い時に0から100になる秒数
			float m_farFillSeconds = 3.6f;	//!< 見える距離いっぱいの時に0から100になる秒数

			//!@}

			//! 視認係数の上がる倍率。EnemyControllerが渡すまでは、巡回・警戒と同じ値。
			float m_riseMultiplier = 1.0f;
			//! 見えていない間に1秒で下がる視認係数。EnemyControllerが渡すまでは、巡回・警戒と同じ値。
			float m_decayPerSecond = 12.5f;

			float m_visibility = 0.0f;	//!< 視認係数（0～100）
			Engine::Vector3 m_lastSeenPosition = Engine::Vector3::Zero;	//!< 最後に見えたPlayerの足元の位置
			bool m_canSeeTarget = false;		//!< 直前のLateUpdateでPlayerが見えていたか
			bool m_hasLastSeenPosition = false;	//!< m_lastSeenPositionが使えるか
			bool m_isBlinded = false;	//!< 何も見ないか（Enemyが眠っている間）
			bool m_isPaused = false;	//!< 決着して止めているか

		};
	} // namespace Component
} // namespace Game
