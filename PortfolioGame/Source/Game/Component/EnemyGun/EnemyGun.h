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

		// 警備兵の銃（企画書「警備兵の捜索と戦闘態勢（初版の値）」の命中・威力・仲間・弾倉）。
		// EnemyControllerが「止まって構えていて、主人公の方を向いている」（IsReadyToFire）間だけ撃つ。いつ・どれだけ当たるかは、ここが決める。
		//   構えてから最初の1発まで間を置く → 数発の連射 → 小休止 → …。弾倉を撃ち切ると替える（その間は撃たない）。
		//   仲間が射線にいる間は撃たない。物陰で視線が通らなければ撃たない。
		//   当たるかどうか：1発ごとの「狙いの良さ」（0〜1。近い・止まっている・立っている・胴が見えている・長く狙っているほど高い）を
		//     ためていき、1を超えた発が当たる。乱数を使わないので、同じ条件なら毎回同じ結果になり（自己検証が安定する）、
		//     長い目で見た命中率は「狙いの良さ」と同じになる。ため始めの値は警備兵ごとにずらす（全員が同じ発で当てない）。
		//   当たった時のダメージ：基本の値 × 距離（近いほど大きい）× 当たり方（狙いの良さが低ければかすり傷、高ければ急所）× ばらつき。
		// 撃つたびに、銃声を物音として出す（離れた仲間が調べに来る）。弾の線と銃口の光は、画面への重ね描きで短く出す。
		// 押し戻し後の位置と、そのフレームの視界の結果で撃つためLateUpdateで動く。EnemyController・EnemyVision・CharacterFigureの後に追加する。
		class EnemyGun final : public Engine::Component::Component {
		public:
			// 直前の1発の結果（自己検証・表示用）。
			struct ShotResult {
				bool Hit = false;				// 主人公に当たった
				float Quality = 0.0f;			// その発の「狙いの良さ」（0〜1）
				float Damage = 0.0f;			// 与えたダメージ（外れは0）
				Engine::Vector3 From = Engine::Vector3::Zero;	// 銃口
				Engine::Vector3 To = Engine::Vector3::Zero;		// 弾の行き先（当たった所か、外れた先）
				bool HitSurface = false;						// 外れた弾が壁・床に当たった（火花を出す）
				Engine::Vector3 SurfaceNormal = Engine::Vector3::Zero;	// その面の向き
			};

			// 音のファイル（無ければ鳴らさない）。
			struct Sounds {
				std::filesystem::path Shot;
				std::filesystem::path MagazineOut;
				std::filesystem::path MagazineIn;
			};

			// controller・vision・figureは同じGameObjectのComponent（figureは無くてもよい）。
			// target・targetPosture・targetHealthは主人公の物。Sceneが所有し、このComponentより長く生存させる。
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

			// 連射の途中か（最初の1発から、その連射の最後の1発の少し後まで）。見た目が、撃つモーションを再生するのに使う。
			bool IsFiring() const noexcept { return m_fireVisualTimer > 0.0f; }
			// 弾倉を替えている途中か。進み具合は0〜1。
			bool IsReloading() const noexcept { return m_reloadTimer > 0.0f; }
			float GetReloadProgress() const noexcept;
			float GetReloadSeconds() const noexcept { return m_reloadSeconds; }
			// 弾倉の残りの弾数。
			int GetMagazine() const noexcept { return m_magazine; }

			// これまでに撃った回数・当てた回数と、直前の1発の結果。仲間が射線にいて見送った回数。
			std::uint32_t GetShotCount() const noexcept { return m_shotCount; }
			std::uint32_t GetHitCount() const noexcept { return m_hitCount; }
			std::uint32_t GetHeldForAllyCount() const noexcept { return m_heldForAllyCount; }
			const ShotResult& GetLastShot() const noexcept { return m_lastShot; }
			// 銃声を鳴らそうとした回数（消音中も数える）。
			std::uint32_t GetShotSoundCount() const noexcept { return m_shotSoundCount; }

			// 今の位置関係・主人公の動きで、aimSeconds秒狙い続けた時の「狙いの良さ」（0〜1）。headOnlyは、頭だけ見えているか。
			float ComputeQuality(float distance, float lateralSpeed, bool crouching, bool prone, bool headOnly, float aimSeconds) const noexcept;
			// 狙いの良さqualityで当たった時の、距離distanceでのダメージ（ばらつきを掛ける前）。
			float ComputeDamage(float distance, float quality) const noexcept;

			// まだ弾が残っていても、弾倉を替え始める（物陰に隠れている間に替える）。替えている途中・満タンなら何もしない。
			void RequestReload();
			// 弾倉を替える間の、弾倉を外す音・入れる音を鳴らす時（替える秒数に対する割合 0～1）。
			// 弾倉を替えるモーションは、替える秒数ちょうどで1回再生される（CharacterFigure）ので、モーションの中で
			// 左手が弾倉を抜く時・入れる時の位置（割合）を渡すと、手の動きと音が合う。モーションを替えたら、測り直して渡す。
			void SetMagazineSoundRatios(float outRatio, float inRatio) noexcept;
			float GetMagazineOutRatio() const noexcept { return m_magazineOutRatio; }
			float GetMagazineInRatio() const noexcept { return m_magazineInRatio; }
			// 弾倉を外す音・入れる音を鳴らそうとした回数（消音中・音が無い時も数える）。自己検証用。
			std::uint32_t GetMagazineOutSoundCount() const noexcept { return m_magazineOutSoundCount; }
			std::uint32_t GetMagazineInSoundCount() const noexcept { return m_magazineInSoundCount; }
			// 撃った回数・狙い・弾倉を、作った直後の状態へ戻す（自己検証で条件をそろえる時に使う）。
			void ResetState() noexcept;

			float GetShotInterval() const noexcept { return m_shotInterval; }
			float GetAimSeconds() const noexcept { return m_aimSeconds; }
			int GetBurstCount() const noexcept { return m_burstCount; }
			float GetBurstPause() const noexcept { return m_burstPause; }
			int GetMagazineSize() const noexcept { return m_magazineSize; }
			float GetGunshotNoiseRadius() const noexcept { return m_gunshotNoiseRadius; }

			// 撃ち方・当たりやすさ・ダメージの値を、警備兵の調整値として出す。
			const char* GetTypeName() const noexcept override { return "EnemyGun"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			// 1発撃つ。撃てたらtrue（仲間が射線にいる・視線が通らない時は撃たずにfalse）。
			bool Fire();
			// 銃口の位置（見た目の銃口。分からなければ、胸の前）。
			Engine::Vector3 GetMuzzlePosition() const noexcept;
			// fromからtoまでの間に、自分以外の警備兵の体があるか。
			bool IsAllyInLine(const Engine::Vector3& from, const Engine::Vector3& to) const;
			// 狙う点の向こう（外れた弾が飛ぶ先。壁・床に当たるか、飛ぶ距離の上限まで）に、仲間の体があるか。
			// 外れた弾は横へそれるので、真ん中と左右のそれる幅の3本で調べる（挟み撃ちの時に、向こうの仲間を撃たない）。
			bool IsAllyBeyondTarget(const Engine::Vector3& muzzle, const Engine::Vector3& aimPoint) const;
			void StartReload();
			// 弾倉を替える進み具合が、外す音・入れる音を鳴らす時を過ぎていたら鳴らす（それぞれ1回）。
			void PlayMagazineSounds();
			// 撃った1発の見た目（弾の通り道のかすかな筋・銃口の小さな光と明かり・壁や床に当たった所の火花）を出す。
			void SpawnShotEffects(const Engine::Vector3& direction);

			const EnemyController* m_controller = nullptr;				// 同じGameObjectが所有する。
			EnemyVision* m_vision = nullptr;							// 同じGameObjectが所有する。
			const CharacterFigure* m_figure = nullptr;					// 同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;		// 同じGameObjectが所有する。
			const Engine::Component::Transform* m_target = nullptr;		// 主人公。所有権は持たない。
			const PlayerController* m_targetPosture = nullptr;			// 主人公の姿勢。所有権は持たない。
			PlayerHealth* m_targetHealth = nullptr;						// 主人公の体力。所有権は持たない。
			Sounds m_soundPaths;
			std::shared_ptr<Engine::Resource::SoundResource> m_shotSound;
			std::shared_ptr<Engine::Resource::SoundResource> m_magazineOutSound;
			std::shared_ptr<Engine::Resource::SoundResource> m_magazineInSound;

			// 調整値（正本はPrefabs.json、無いキーはここの初期値）。
			// 構えてから最初の1発までの秒数。見失った後に構え直した時も、この秒数を置く。
			float m_aimSeconds = 0.6f;
			// 1回の連射の発数、連射の中の1発ごとの間隔（秒）、連射と連射の間の小休止（秒）。
			int m_burstCount = 4;
			float m_shotInterval = 0.1f;
			float m_burstPause = 0.7f;
			// 弾倉の発数と、替えるのにかかる秒数。
			int m_magazineSize = 24;
			float m_reloadSeconds = 2.6f;
			// 弾倉を外す音・入れる音を鳴らす時（替える秒数に対する割合）。
			float m_magazineOutRatio = 0.0f;
			float m_magazineInRatio = 0.65f;
			// 当たった時の基本のダメージ。
			float m_shotDamage = 13.0f;
			// 距離で変わる値。この距離以内は「近い」、射程の端（EnemyControllerの射撃を始める距離）で「遠い」。間は直線で補間する。
			float m_nearDistance = 120.0f;
			// 狙いの良さ：近い時・遠い時。
			float m_nearQuality = 0.8f;
			float m_farQuality = 0.3f;
			// ダメージの倍率：遠い時（近い時は1）。
			float m_farDamageScale = 0.6f;
			// 主人公が、射線に対して横へこの速さで動いていると、狙いの良さが半分になる（速いほど当たらない）。
			float m_lateralHalfSpeed = 140.0f;
			// 姿勢で掛ける倍率：しゃがみ・匍匐・頭だけ見えている時。
			float m_crouchQuality = 0.75f;
			float m_proneQuality = 0.5f;
			float m_headOnlyQuality = 0.5f;
			// 狙い始めは外しやすい：撃ち始めの倍率と、狙い続けて倍率が1になるまでの秒数。
			float m_unsettledQuality = 0.6f;
			float m_settleSeconds = 1.5f;
			// 当たり方で掛けるダメージの倍率：かすり傷・急所（直撃は1）。
			float m_grazeDamageScale = 0.5f;
			float m_criticalDamageScale = 1.6f;
			// ダメージのばらつきの幅（±この割合）。
			float m_damageSpread = 0.15f;
			// 銃声が物音として届く半径と、銃声の大きさ（0〜1）。
			float m_gunshotNoiseRadius = 700.0f;
			float m_shotVolume = 0.8f;

			// 構えてからの秒数（狙い続けている秒数）。構えを解くと0へ戻る。
			float m_aimTime = 0.0f;
			float m_shotTimer = 0.0f;		// 次の1発までの残り秒数
			float m_pauseTimer = 0.0f;		// 小休止の残り秒数
			int m_burstShots = 0;			// 今の連射で撃った発数
			int m_magazine = 24;
			float m_reloadTimer = 0.0f;		// 弾倉を替え終わるまでの残り秒数
			bool m_hasPlayedMagazineOut = false;
			bool m_hasPlayedMagazineIn = false;
			std::uint32_t m_magazineOutSoundCount = 0;
			std::uint32_t m_magazineInSoundCount = 0;
			// 「狙いの良さ」をためた値。1を超えた発が当たる。
			float m_accuracy = 0.0f;
			float m_seed = 0.0f;			// 警備兵ごとにずらす値（0〜1）
			std::uint32_t m_shotCount = 0;
			std::uint32_t m_hitCount = 0;
			std::uint32_t m_heldForAllyCount = 0;
			std::uint32_t m_shotSoundCount = 0;
			ShotResult m_lastShot;
			// 見た目：撃つモーションを続ける残り秒数、弾の線と銃口の光を出す残り秒数。
			float m_fireVisualTimer = 0.0f;
			// 弾の見た目の粒子の定義（Initで読む。無ければ出さない）と、銃口の明かりの色・明るさ・届く距離・秒数。
			std::shared_ptr<Engine::Resource::EffectResource> m_trailEffect;
			std::shared_ptr<Engine::Resource::EffectResource> m_muzzleEffect;
			std::shared_ptr<Engine::Resource::EffectResource> m_sparkEffect;
			Engine::Color m_flashColor = Engine::Color(1.0f, 0.78f, 0.5f, 1.0f);
			float m_flashIntensity = 4.0f;
			float m_flashRange = 180.0f;
			float m_flashSeconds = 0.06f;
		};
	} // namespace Component
} // namespace Game
