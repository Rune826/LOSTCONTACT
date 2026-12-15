//! @file EnemyGun.h
//! @brief Enemyの銃（いつ撃つか・当たるか・ダメージ・弾倉）を受け持つEnemyGunコンポーネント

#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
	namespace Resource {
		class EffectResource;
		class SoundResource;
	}
}

namespace Game {
	namespace Component {
		class CharacterFigure;
		class EnemyController;
		class EnemyVision;
		class PlayerController;
		class PlayerHealth;

		//! Enemyの銃（企画書「警備兵の捜索と戦闘態勢（初版の値）」の命中・威力・仲間・弾倉）。
		//! @detail EnemyControllerが「止まって構えていて、Playerの方を向いている」（IsReadyToFire）間だけ撃つ。
		//! いつ・どれだけ当たるかは、ここが決める。
		//!
		//! - 撃ち方：構えてから最初の1発まで間を置く → 数発の連射 → 小休止 → …。弾倉を撃ち切ると替える（その間は撃たない）。
		//!   仲間が射線にいる間は撃たない。物陰で視線が通らなければ撃たない。
		//! - 当たるかどうか：1発ごとの「狙いの良さ」（0〜1。近い・止まっている・立っている・胴が見えている・長く狙っているほど高い）を
		//!   ためていき、1を超えた発が当たる。乱数を使わないので、同じ条件なら毎回同じ結果になり（自己検証が安定する）、
		//!   長い目で見た命中率は「狙いの良さ」と同じになる。ため始めの値はEnemyごとにずらす（全員が同じ発で当てない）。
		//! - 当たった時のダメージ：基本の値 × 距離（近いほど大きい）× 当たり方（狙いの良さが低ければかすり傷、高ければ急所）× ばらつき。
		//!
		//! 撃つたびに、銃声を物音として出す（離れた仲間が調べに来る）。
		//! 弾の線・銃口の光・火花は、持ち主の居ない粒子（EffectManager）と一瞬の明かり（FlashLightManager）で短く出す。
		//!
		//! 押し戻し後の位置と、そのフレームの視界の結果で撃つためLateUpdateで動く。
		//! EnemyController・EnemyVision・CharacterFigureの後に追加する。
		class EnemyGun final : public Engine::Component::Component {
		public:
			//! 直前の1発の結果（自己検証・表示用）。
			struct ShotResult {
				bool Hit = false;				//!< Playerに当たった
				float Quality = 0.0f;			//!< その発の「狙いの良さ」（0〜1）
				float Damage = 0.0f;			//!< 与えたダメージ（外れは0）
				Engine::Vector3 From = Engine::Vector3::Zero;	//!< 銃口
				Engine::Vector3 To = Engine::Vector3::Zero;		//!< 弾の行き先（当たった所か、外れた先）
				bool HitSurface = false;						//!< 外れた弾が壁・床に当たった（火花を出す）
				Engine::Vector3 SurfaceNormal = Engine::Vector3::Zero;	//!< その面の向き
			};

			//! 音のファイル（無ければ鳴らさない）。
			struct Sounds {
				std::filesystem::path Shot;			//!< 銃声
				std::filesystem::path MagazineOut;	//!< 弾倉を外す音
				std::filesystem::path MagazineIn;	//!< 弾倉を入れる音
			};

			//  同じGameObjectのComponentと、Playerの物と、音のファイルを受け取って作る。
			//! @param [in] controller    同じGameObjectのEnemyController
			//! @param [in] vision        同じGameObjectのEnemyVision
			//! @param [in] figure        同じGameObjectの見た目（無くてもよい）
			//! @param [in] target        PlayerのTransform。Sceneが所有し、このComponentより長く生存させる
			//! @param [in] targetPosture Playerの姿勢。Sceneが所有し、このComponentより長く生存させる
			//! @param [in] targetHealth  Playerの体力。Sceneが所有し、このComponentより長く生存させる
			//! @param [in] sounds        音のファイル（無ければ鳴らさない）
			EnemyGun(
				const EnemyController* controller,
				EnemyVision* vision,
				const CharacterFigure* figure,
				const Engine::Component::Transform* target,
				const PlayerController* targetPosture,
				PlayerHealth* targetHealth,
				Sounds sounds) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			//! 連射の途中かを返す。
			//! @detail 見た目が、撃つモーションを再生するのに使う。
			//! @retval true  連射の途中（最初の1発から、その連射の最後の1発の少し後まで）
			//! @retval false 撃っていない
			bool IsFiring() const noexcept { return m_fireVisualTimer > 0.0f; }
			//! 弾倉を替えている途中かを返す。
			//! @retval true  替えている途中
			//! @retval false 替えていない
			bool IsReloading() const noexcept { return m_reloadTimer > 0.0f; }
			//  弾倉を替える進み具合を返す。
			//! @return 進み具合（0〜1）。替えていない時は0
			float GetReloadProgress() const noexcept;
			//! 弾倉を替えるのにかかる秒数を返す。
			//! @return 弾倉を替えるのにかかる秒数
			float GetReloadSeconds() const noexcept { return m_reloadSeconds; }
			//! 弾倉の残りの弾数を返す。
			//! @return 弾倉の残りの弾数
			int GetMagazine() const noexcept { return m_magazine; }

			//! これまでに撃った回数を返す。
			//! @return これまでに撃った回数
			std::uint32_t GetShotCount() const noexcept { return m_shotCount; }
			//! これまでに当てた回数を返す。
			//! @return これまでに当てた回数
			std::uint32_t GetHitCount() const noexcept { return m_hitCount; }
			//! 仲間が射線にいて見送った回数を返す。
			//! @return 仲間が射線にいて見送った回数
			std::uint32_t GetHeldForAllyCount() const noexcept { return m_heldForAllyCount; }
			//! 直前の1発の結果を返す。
			//! @return 直前の1発の結果
			const ShotResult& GetLastShot() const noexcept { return m_lastShot; }
			//! 銃声を鳴らそうとした回数を返す。
			//! @return 銃声を鳴らそうとした回数（消音中も数える）
			std::uint32_t GetShotSoundCount() const noexcept { return m_shotSoundCount; }

			//  今の位置関係・Playerの動きで、aimSeconds秒狙い続けた時の「狙いの良さ」を返す。
			//! @param [in] distance     Playerまでの水平距離
			//! @param [in] lateralSpeed Playerが射線に対して横へ動いている速さ
			//! @param [in] crouching    Playerがしゃがんでいるか
			//! @param [in] prone        Playerが伏せているか
			//! @param [in] headOnly     頭だけ見えているか
			//! @param [in] aimSeconds   狙い続けた秒数
			//! @return 狙いの良さ（0〜1）
			float ComputeQuality(float distance, float lateralSpeed, bool crouching, bool prone, bool headOnly, float aimSeconds) const noexcept;
			//  狙いの良さqualityで当たった時の、距離distanceでのダメージを返す。
			//! @param [in] distance Playerまでの水平距離
			//! @param [in] quality  その発の狙いの良さ
			//! @return ダメージ（ばらつきを掛ける前）
			float ComputeDamage(float distance, float quality) const noexcept;

			//  まだ弾が残っていても、弾倉を替え始める。
			void RequestReload();
			//  弾倉を替える間の、弾倉を外す音・入れる音を鳴らす時を設定する。
			//! @param [in] outRatio 弾倉を外す音を鳴らす時（替える秒数に対する割合 0～1）
			//! @param [in] inRatio  弾倉を入れる音を鳴らす時（替える秒数に対する割合 0～1）
			void SetMagazineSoundRatios(float outRatio, float inRatio) noexcept;
			//! 弾倉を外す音を鳴らす時を返す。
			//! @return 替える秒数に対する割合（0～1）
			float GetMagazineOutRatio() const noexcept { return m_magazineOutRatio; }
			//! 弾倉を入れる音を鳴らす時を返す。
			//! @return 替える秒数に対する割合（0～1）
			float GetMagazineInRatio() const noexcept { return m_magazineInRatio; }
			//! 弾倉を外す音を鳴らそうとした回数を返す（自己検証用）。
			//! @return 鳴らそうとした回数（消音中・音が無い時も数える）
			std::uint32_t GetMagazineOutSoundCount() const noexcept { return m_magazineOutSoundCount; }
			//! 弾倉を入れる音を鳴らそうとした回数を返す（自己検証用）。
			//! @return 鳴らそうとした回数（消音中・音が無い時も数える）
			std::uint32_t GetMagazineInSoundCount() const noexcept { return m_magazineInSoundCount; }
			//  撃った回数・狙い・弾倉を、作った直後の状態へ戻す。
			void ResetState() noexcept;

			//! 連射の中の1発ごとの間隔を返す。
			//! @return 連射の中の1発ごとの間隔（秒）
			float GetShotInterval() const noexcept { return m_shotInterval; }
			//! 構えてから最初の1発までの秒数を返す。
			//! @return 構えてから最初の1発までの秒数
			float GetAimSeconds() const noexcept { return m_aimSeconds; }
			//! 1回の連射の発数を返す。
			//! @return 1回の連射の発数
			int GetBurstCount() const noexcept { return m_burstCount; }
			//! 連射と連射の間の小休止を返す。
			//! @return 連射と連射の間の小休止（秒）
			float GetBurstPause() const noexcept { return m_burstPause; }
			//! 弾倉の発数を返す。
			//! @return 弾倉の発数
			int GetMagazineSize() const noexcept { return m_magazineSize; }
			//! 銃声が物音として届く半径を返す。
			//! @return 銃声が物音として届く半径
			float GetGunshotNoiseRadius() const noexcept { return m_gunshotNoiseRadius; }

			//! 型名「EnemyGun」を返す。
			//! @return "EnemyGun"
			const char* GetTypeName() const noexcept override { return "EnemyGun"; }
			//  撃ち方・当たりやすさ・ダメージの値を、Enemyの調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			//  1発撃つ。
			//! @retval true  撃てた
			//! @retval false 仲間が射線にいる・視線が通らないので、撃たなかった
			bool Fire();
			//  銃口の位置を返す。
			//! @return 見た目の銃口の位置。分からなければ、胸の前
			Engine::Vector3 GetMuzzlePosition() const noexcept;
			//  fromからtoまでの間に、自分以外のEnemyの体があるかを返す。
			//! @param [in] from 調べる線の始まり（銃口）
			//! @param [in] to   調べる線の終わり（狙う点）
			//! @retval true  自分以外のEnemyの体がある
			//! @retval false 無い
			bool IsAllyInLine(const Engine::Vector3& from, const Engine::Vector3& to) const;
			//  狙う点の向こう（外れた弾が飛ぶ先）に、仲間の体があるかを返す。
			//! @param [in] muzzle   銃口の位置
			//! @param [in] aimPoint 狙う点
			//! @retval true  仲間の体がある
			//! @retval false 無い
			bool IsAllyBeyondTarget(const Engine::Vector3& muzzle, const Engine::Vector3& aimPoint) const;
			//  弾倉を替え始める。
			void StartReload();
			//  弾倉を替える進み具合が、外す音・入れる音を鳴らす時を過ぎていたら鳴らす（それぞれ1回）。
			void PlayMagazineSounds();
			//  撃った1発の見た目を出す。
			//! @param [in] direction 撃った向き（銃口から弾の行き先への単位ベクトル）
			void SpawnShotEffects(const Engine::Vector3& direction);

			const EnemyController* m_controller = nullptr;				//!< Enemyの状態を読む相手。同じGameObjectが所有する。
			EnemyVision* m_vision = nullptr;							//!< 狙う点を探す視界。同じGameObjectが所有する。
			const CharacterFigure* m_figure = nullptr;					//!< 見た目（銃口の位置）。同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;		//!< Enemyの位置と向き。同じGameObjectが所有する。
			const Engine::Component::Transform* m_target = nullptr;		//!< Player。所有権は持たない。
			const PlayerController* m_targetPosture = nullptr;			//!< Playerの姿勢。所有権は持たない。
			PlayerHealth* m_targetHealth = nullptr;						//!< Playerの体力。所有権は持たない。
			Sounds m_soundPaths;										//!< 音のファイル
			std::shared_ptr<Engine::Resource::SoundResource> m_shotSound;			//!< 銃声（無ければ鳴らさない）
			std::shared_ptr<Engine::Resource::SoundResource> m_magazineOutSound;	//!< 弾倉を外す音（無ければ鳴らさない）
			std::shared_ptr<Engine::Resource::SoundResource> m_magazineInSound;		//!< 弾倉を入れる音（無ければ鳴らさない）

			//--------------------------------------------------------------
			//! @name 調整値
			//! @detail 企画書には数値を載せない。正本はPrefabs.json、無いキーはここの初期値。
			//--------------------------------------------------------------
			//!@{

			//! 構えてから最初の1発までの秒数。見失った後に構え直した時も、この秒数を置く。
			float m_aimSeconds = 0.6f;
			int m_burstCount = 4;			//!< 1回の連射の発数
			float m_shotInterval = 0.1f;	//!< 連射の中の1発ごとの間隔（秒）
			float m_burstPause = 0.7f;		//!< 連射と連射の間の小休止（秒）
			int m_magazineSize = 24;		//!< 弾倉の発数
			float m_reloadSeconds = 2.6f;	//!< 弾倉を替えるのにかかる秒数
			//! 弾倉を外す音を鳴らす時（替える秒数に対する割合）。
			//! @detail 弾倉を替えるモーションは、替える秒数ちょうどで1回再生される（CharacterFigure）ので、モーションの中で
			//! 左手が弾倉を抜く時・入れる時の位置（割合）を渡すと、手の動きと音が合う。モーションを替えたら、測り直して渡す。
			float m_magazineOutRatio = 0.0f;
			float m_magazineInRatio = 0.65f;	//!< 弾倉を入れる音を鳴らす時（替える秒数に対する割合）
			float m_shotDamage = 13.0f;			//!< 当たった時の基本のダメージ
			//! この距離以内は「近い」とみなす距離。
			//! @detail 距離で変わる値は、この距離以内は「近い」、射程の端（EnemyControllerの射撃を始める距離）で「遠い」。
			//! 間は直線で補間する。
			float m_nearDistance = 120.0f;
			float m_nearQuality = 0.8f;		//!< 狙いの良さ：近い時
			float m_farQuality = 0.3f;		//!< 狙いの良さ：遠い時
			float m_farDamageScale = 0.6f;	//!< ダメージの倍率：遠い時（近い時は1）
			//! Playerが、射線に対して横へこの速さで動いていると、狙いの良さが半分になる（速いほど当たらない）。
			float m_lateralHalfSpeed = 140.0f;
			float m_crouchQuality = 0.75f;		//!< 姿勢で掛ける倍率：しゃがみ
			float m_proneQuality = 0.5f;		//!< 姿勢で掛ける倍率：匍匐
			float m_headOnlyQuality = 0.5f;		//!< 頭だけ見えている時に掛ける倍率
			float m_unsettledQuality = 0.6f;	//!< 狙い始めは外しやすい：撃ち始めの倍率
			float m_settleSeconds = 1.5f;		//!< 狙い続けて、撃ち始めの倍率が1になるまでの秒数
			float m_grazeDamageScale = 0.5f;	//!< 当たり方で掛けるダメージの倍率：かすり傷（直撃は1）
			float m_criticalDamageScale = 1.6f;	//!< 当たり方で掛けるダメージの倍率：急所（直撃は1）
			float m_damageSpread = 0.15f;		//!< ダメージのばらつきの幅（±この割合）
			float m_gunshotNoiseRadius = 700.0f;	//!< 銃声が物音として届く半径
			float m_shotVolume = 0.8f;			//!< 銃声の大きさ（0〜1）。弾倉の音も同じ大きさで鳴らす

			//!@}

			//! 構えてからの秒数（狙い続けている秒数）。構えを解くと0へ戻る。
			float m_aimTime = 0.0f;
			float m_shotTimer = 0.0f;		//!< 次の1発までの残り秒数
			float m_pauseTimer = 0.0f;		//!< 小休止の残り秒数
			int m_burstShots = 0;			//!< 今の連射で撃った発数
			int m_magazine = 24;			//!< 弾倉の残りの弾数
			float m_reloadTimer = 0.0f;		//!< 弾倉を替え終わるまでの残り秒数
			bool m_hasPlayedMagazineOut = false;	//!< 今の交換で、弾倉を外す音を鳴らしたか
			bool m_hasPlayedMagazineIn = false;		//!< 今の交換で、弾倉を入れる音を鳴らしたか
			std::uint32_t m_magazineOutSoundCount = 0;	//!< 弾倉を外す音を鳴らそうとした回数
			std::uint32_t m_magazineInSoundCount = 0;	//!< 弾倉を入れる音を鳴らそうとした回数
			//! 「狙いの良さ」をためた値。1を超えた発が当たる。
			float m_accuracy = 0.0f;
			float m_seed = 0.0f;			//!< Enemyごとにずらす値（0〜1）
			std::uint32_t m_shotCount = 0;			//!< これまでに撃った回数
			std::uint32_t m_hitCount = 0;			//!< これまでに当てた回数
			std::uint32_t m_heldForAllyCount = 0;	//!< 仲間が射線にいて見送った回数
			std::uint32_t m_shotSoundCount = 0;		//!< 銃声を鳴らそうとした回数
			ShotResult m_lastShot;					//!< 直前の1発の結果
			//! 撃つモーションを続ける残り秒数（見た目）。
			float m_fireVisualTimer = 0.0f;

			//--------------------------------------------------------------
			//! @name 弾の見た目
			//! @detail 粒子の定義はInitで読む（無ければ出さない）。銃口の明かりの値は調整値。
			//--------------------------------------------------------------
			//!@{

			std::shared_ptr<Engine::Resource::EffectResource> m_trailEffect;	//!< 弾の通り道の筋の粒子の定義
			std::shared_ptr<Engine::Resource::EffectResource> m_muzzleEffect;	//!< 銃口の光の粒子の定義
			std::shared_ptr<Engine::Resource::EffectResource> m_sparkEffect;	//!< 壁・床に当たった所の火花の粒子の定義
			Engine::Color m_flashColor = Engine::Color(1.0f, 0.78f, 0.5f, 1.0f);	//!< 銃口の明かりの色
			float m_flashIntensity = 4.0f;	//!< 銃口の明かりの明るさ
			float m_flashRange = 180.0f;	//!< 銃口の明かりの届く距離
			float m_flashSeconds = 0.06f;	//!< 銃口の明かりの秒数

			//!@}
		};
	} // namespace Component
} // namespace Game
