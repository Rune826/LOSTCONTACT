#include "EnemyGun.h"

#include <algorithm>
#include <cmath>
#include <system_error>
#include <utility>

#include "../CharacterFigure/CharacterFigure.h"
#include "../EnemyController/EnemyController.h"
#include "../EnemyVision/EnemyVision.h"
#include "../PlayerController/PlayerController.h"
#include "../PlayerHealth/PlayerHealth.h"
#include "../../Manager/NoiseManager/NoiseManager.h"
#include "../../Prefab/PrefabSettings.h"
#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/Collider/Collider.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/AudioManager/AudioManager.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../../Engine/Manager/EffectManager/EffectManager.h"
#include "../../Manager/FlashLightManager/FlashLightManager.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr float DirectionEpsilon = 1.0e-6f;
			// 狙いの良さの範囲。どんなに条件が悪くても、たまには当たる。どんなに良くても、たまには外れる。
			constexpr float MinQuality = 0.03f;
			constexpr float MaxQuality = 0.95f;
			// 当たり方の境目（狙いの良さ）。これ以下はかすり傷、ここで直撃、これ以上は急所。間は直線で補間する。
			constexpr float GrazeQuality = 0.15f;
			constexpr float SolidQuality = 0.5f;
			constexpr float CriticalQuality = 0.85f;
			// 1フレームに撃つ発数の上限（長いフレームで、たまった発を一度に撃ち尽くさない）。
			constexpr int MaxShotsPerFrame = 3;
			// 仲間が射線にいて見送った後、次に撃とうとするまでの秒数。
			constexpr float HoldFireRetrySeconds = 0.2f;
			// 仲間の体を探すレイが当たる相手（警備兵の体だけ）。
			constexpr Engine::LayerMask AllyQueryMask = Engine::LayerMask::FromLayers({ Engine::CollisionLayer::Enemy });
			// 外れた弾が止まる相手（壁・床）と、飛ぶ距離の上限。
			constexpr Engine::LayerMask MissQueryMask =
				Engine::LayerMask::FromLayers({ Engine::CollisionLayer::Wall, Engine::CollisionLayer::Ground });
			constexpr float MissRange = 1500.0f;
			// 外れた弾が、狙った点からそれる量（横と上。ワールド単位）。発ごとに、決まった数列で変える。
			constexpr float MissSideMin = 18.0f;
			constexpr float MissSideMax = 45.0f;
			constexpr float MissUpMax = 25.0f;
			// 発ごとの値を決める数列の進み（黄金比の小数部。0〜1を、偏らずに埋めていく）。
			constexpr float SequenceStep = 0.6180340f;
			constexpr float SequenceStepB = 0.7548777f;
			// 見た目の銃口が分からない時に使う、銃口の位置（足元から上・前へ）。
			constexpr float FallbackMuzzleHeight = 62.0f;
			constexpr float FallbackMuzzleForward = 30.0f;
			// 撃つモーションを続ける長さ（1発ごとの間隔に対する倍率）と、弾の線・銃口の光を出す秒数。
			constexpr float FireVisualRatio = 1.6f;
			// 弾の見た目の粒子の定義。
			constexpr const char* TrailEffectPath = "Assets/Effects/BulletTrail.json";
			constexpr const char* MuzzleEffectPath = "Assets/Effects/MuzzleFlash.json";
			constexpr const char* SparkEffectPath = "Assets/Effects/BulletSparks.json";
			// 銃口の明かりを置く所（銃口から、撃つ向きへ少し前。銃や手の中で光らないように）。
			constexpr float FlashForward = 6.0f;
			// 弾の線・銃口の光の見た目（画面高720pxでの大きさ）。

			float Fraction(float value) noexcept
			{
				return value - std::floor(value);
			}

			float Lerp(float from, float to, float ratio) noexcept
			{
				return from + (to - from) * std::clamp(ratio, 0.0f, 1.0f);
			}

			std::shared_ptr<Engine::Resource::SoundResource> LoadSoundIfExists(const std::filesystem::path& path)
			{
				std::error_code error;
				if (path.empty() || !std::filesystem::exists(path, error)) {
					return nullptr;
				}
				return Engine::Manager::AudioManager::Instance().Load(path);
			}
		}

		EnemyGun::EnemyGun(
			const EnemyController* controller,
			EnemyVision* vision,
			const CharacterFigure* figure,
			const Engine::Component::Transform* target,
			const PlayerController* targetPosture,
			PlayerHealth* targetHealth,
			Sounds sounds) noexcept
			: m_controller(controller),
			m_vision(vision),
			m_figure(figure),
			m_target(target),
			m_targetPosture(targetPosture),
			m_targetHealth(targetHealth),
			m_soundPaths(std::move(sounds))
		{
		}

		void EnemyGun::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_controller || !m_vision || !m_transform) {
				Engine::LogError("EnemyGunには、同じGameObjectのEnemyController・EnemyVision・Transformが必要です。");
				SetActive(false);
				return;
			}
			// 音は、無ければ鳴らさない（撃つ事・物音を出す事は変わらない）。
			m_shotSound = LoadSoundIfExists(m_soundPaths.Shot);
			m_magazineOutSound = LoadSoundIfExists(m_soundPaths.MagazineOut);
			m_magazineInSound = LoadSoundIfExists(m_soundPaths.MagazineIn);
			// 当たりのため始めを、警備兵ごとにずらす（最初に置かれた位置から決める。乱数は使わない）。
			const Engine::Vector3 position = m_transform->GetPosition();
			m_seed = Fraction(std::abs(position.x) * 0.0137f + std::abs(position.z) * 0.0291f);
			ResetState();
			// 弾の見た目は、定義が無い・読めない時は出さない（撃つ事は変わらない）。黙って出なくなると気づけないので、警告は出す。
			auto& effects = Engine::Manager::EffectManager::Instance();
			const auto loadEffect = [&effects](const char* path) {
				auto effect = effects.Load(path);
				if (!effect) {
					Engine::LogWarning("弾の見た目の定義を読めないので、出さずに続けます: " + effects.GetLastError());
				}
				return effect;
			};
			m_trailEffect = loadEffect(TrailEffectPath);
			m_muzzleEffect = loadEffect(MuzzleEffectPath);
			m_sparkEffect = loadEffect(SparkEffectPath);
		}

		void EnemyGun::Uninit()
		{
			m_trailEffect.reset();
			m_muzzleEffect.reset();
			m_sparkEffect.reset();
			m_controller = nullptr;
			m_vision = nullptr;
			m_figure = nullptr;
			m_transform = nullptr;
			m_target = nullptr;
			m_targetPosture = nullptr;
			m_targetHealth = nullptr;
			m_shotSound.reset();
			m_magazineOutSound.reset();
			m_magazineInSound.reset();
			m_fireVisualTimer = 0.0f;
		}

		void EnemyGun::ResetState() noexcept
		{
			m_aimTime = 0.0f;
			m_shotTimer = 0.0f;
			m_pauseTimer = 0.0f;
			m_burstShots = 0;
			m_magazine = m_magazineSize;
			m_reloadTimer = 0.0f;
			m_hasPlayedMagazineOut = false;
			m_hasPlayedMagazineIn = false;
			m_magazineOutSoundCount = 0;
			m_magazineInSoundCount = 0;
			m_accuracy = m_seed;
			m_shotCount = 0;
			m_hitCount = 0;
			m_heldForAllyCount = 0;
			m_shotSoundCount = 0;
			m_lastShot = ShotResult{};
			m_fireVisualTimer = 0.0f;
		}

		float EnemyGun::GetReloadProgress() const noexcept
		{
			if (m_reloadTimer <= 0.0f || m_reloadSeconds <= 0.0f) {
				return 0.0f;
			}
			return std::clamp(1.0f - m_reloadTimer / m_reloadSeconds, 0.0f, 1.0f);
		}

		void EnemyGun::LateUpdate(float deltaTime)
		{
			if (!m_controller || !m_vision || !m_transform || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			m_fireVisualTimer = (std::max)(0.0f, m_fireVisualTimer - deltaTime);

			// 止められている（決着した）・眠っている間は、何もしない。弾倉の交換も進めない。
			const bool canAct = !m_controller->IsHalted() && !m_controller->IsSleeping();
			if (!canAct) {
				m_aimTime = 0.0f;
				m_shotTimer = 0.0f;
				m_pauseTimer = 0.0f;
				m_burstShots = 0;
				return;
			}

			// 弾倉の交換は、始めたら、構えを解いても最後まで続ける。
			if (m_reloadTimer > 0.0f) {
				m_reloadTimer -= deltaTime;
				PlayMagazineSounds();
				if (m_reloadTimer <= 0.0f) {
					m_reloadTimer = 0.0f;
					m_magazine = m_magazineSize;
				}
			}

			// 止まって構えていて、主人公の方を向いている間だけ撃つ。倒れた主人公は撃たない。
			const bool isReady = m_controller->IsReadyToFire() && m_target && !(m_targetHealth && m_targetHealth->IsDown());
			if (!isReady) {
				// 構えを解いたら、次に構えた時は、また最初の1発まで間を置く。
				m_aimTime = 0.0f;
				m_shotTimer = 0.0f;
				m_pauseTimer = 0.0f;
				m_burstShots = 0;
				return;
			}
			m_aimTime += deltaTime;
			if (m_reloadTimer > 0.0f || m_aimTime < m_aimSeconds) {
				return;
			}
			if (m_pauseTimer > 0.0f) {
				m_pauseTimer -= deltaTime;
				if (m_pauseTimer > 0.0f) {
					return;
				}
				// 小休止が明けた。過ぎた分は、次の1発までの時間から引く（コマの数で撃つ間隔が変わらないように）。
				m_shotTimer = m_pauseTimer + deltaTime;
				m_pauseTimer = 0.0f;
			}
			m_shotTimer -= deltaTime;
			for (int shots = 0; m_shotTimer <= 0.0f && shots < MaxShotsPerFrame; ++shots) {
				if (!Fire()) {
					// 見送った（仲間が射線にいる・視線が通らない）。少し待ってから、もう一度撃とうとする。
					m_shotTimer = HoldFireRetrySeconds;
					break;
				}
				m_shotTimer += m_shotInterval;
				++m_burstShots;
				if (m_magazine <= 0) {
					StartReload();
					break;
				}
				if (m_burstShots >= m_burstCount) {
					m_burstShots = 0;
					m_pauseTimer = m_burstPause;
					m_shotTimer = 0.0f;
					break;
				}
			}
			// 長いフレームで撃ち切れなかった分は、ためない。
			if (m_shotTimer < -m_shotInterval) {
				m_shotTimer = -m_shotInterval;
			}
		}

		void EnemyGun::RequestReload()
		{
			if (m_reloadTimer > 0.0f || m_magazine >= m_magazineSize) {
				return;
			}
			StartReload();
		}

		void EnemyGun::StartReload()
		{
			m_burstShots = 0;
			m_shotTimer = 0.0f;
			m_pauseTimer = 0.0f;
			m_reloadTimer = (std::max)(m_reloadSeconds, 0.01f);
			m_hasPlayedMagazineOut = false;
			m_hasPlayedMagazineIn = false;
			// 割合が0の音は、替え始めたフレームに鳴らす。
			PlayMagazineSounds();
		}

		void EnemyGun::PlayMagazineSounds()
		{
			// 替え終わったフレーム（残り0以下）は、進み具合を1とみなし、まだ鳴らしていない音を鳴らし切る。
			const float progress = 1.0f - (std::max)(m_reloadTimer, 0.0f) / (std::max)(m_reloadSeconds, 0.01f);
			if (!m_hasPlayedMagazineOut && progress >= m_magazineOutRatio) {
				m_hasPlayedMagazineOut = true;
				++m_magazineOutSoundCount;
				Engine::Manager::AudioManager::Instance().Play(m_magazineOutSound, m_shotVolume);
			}
			if (!m_hasPlayedMagazineIn && progress >= m_magazineInRatio) {
				m_hasPlayedMagazineIn = true;
				++m_magazineInSoundCount;
				Engine::Manager::AudioManager::Instance().Play(m_magazineInSound, m_shotVolume);
			}
		}

		void EnemyGun::SetMagazineSoundRatios(float outRatio, float inRatio) noexcept
		{
			if (std::isfinite(outRatio)) {
				m_magazineOutRatio = std::clamp(outRatio, 0.0f, 1.0f);
			}
			if (std::isfinite(inRatio)) {
				m_magazineInRatio = std::clamp(inRatio, 0.0f, 1.0f);
			}
		}

		Engine::Vector3 EnemyGun::GetMuzzlePosition() const noexcept
		{
			Engine::Vector3 muzzle;
			if (m_figure && m_figure->GetWeaponMuzzlePosition(muzzle)) {
				return muzzle;
			}
			const Engine::Vector3 forward = Engine::Vector3::Transform(Engine::Vector3::UnitZ, m_transform->GetRotation());
			return m_transform->GetPosition() + Engine::Vector3(0.0f, FallbackMuzzleHeight, 0.0f) + forward * FallbackMuzzleForward;
		}

		bool EnemyGun::IsAllyBeyondTarget(const Engine::Vector3& muzzle, const Engine::Vector3& aimPoint) const
		{
			Engine::Vector3 toAim = aimPoint - muzzle;
			const float aimLength = toAim.Length();
			if (!std::isfinite(aimLength) || aimLength <= DirectionEpsilon) {
				return false;
			}
			const Engine::Vector3 direction = toAim / aimLength;
			const Engine::Vector3 side(direction.z, 0.0f, -direction.x);
			// 外れた弾は、狙う点で最大MissSideMaxだけ横へそれ、遠いほど広がる。左右の端と真ん中を、壁・床に当たる所まで調べる。
			for (const float sign : { 0.0f, -1.0f, 1.0f }) {
				Engine::Vector3 path = toAim + side * (sign * MissSideMax);
				path.Normalize();
				float reach = MissRange;
				Engine::Collision::RaycastHit wall;
				if (Engine::Manager::ColliderManager::Instance().Raycast(muzzle, path, MissRange, MissQueryMask, wall)) {
					reach = wall.Distance;
				}
				// 狙う点（主人公の体）より先だけを見る。手前はIsAllyInLineが見ている。
				if (reach <= aimLength) {
					continue;
				}
				const Engine::Vector3 start = muzzle + path * aimLength;
				Engine::Collision::RaycastHit hit;
				if (Engine::Manager::ColliderManager::Instance().Raycast(start, path, reach - aimLength, AllyQueryMask, hit)) {
					const Engine::GameObject* hitOwner = hit.HitCollider ? hit.HitCollider->GetOwner() : nullptr;
					if (hitOwner && hitOwner != GetOwner()) {
						return true;
					}
				}
			}
			return false;
		}

		bool EnemyGun::IsAllyInLine(const Engine::Vector3& from, const Engine::Vector3& to) const
		{
			Engine::Vector3 direction = to - from;
			const float length = direction.Length();
			if (!std::isfinite(length) || length <= DirectionEpsilon) {
				return false;
			}
			direction /= length;
			// 自分の体に当たった時は、体の向こう側から探し直す（銃口が、自分の当たり判定の中にある事がある）。
			Engine::Vector3 origin = from;
			float remaining = length;
			for (int attempt = 0; attempt < 2; ++attempt) {
				Engine::Collision::RaycastHit hit;
				if (!Engine::Manager::ColliderManager::Instance().Raycast(origin, direction, remaining, AllyQueryMask, hit)) {
					return false;
				}
				const Engine::GameObject* hitOwner = hit.HitCollider ? hit.HitCollider->GetOwner() : nullptr;
				if (hitOwner != GetOwner()) {
					return true;
				}
				const float skip = Engine::Vector3::Distance(origin, hit.Point) + Prefab::PlayerRadius * 2.0f + 1.0f;
				if (skip >= remaining) {
					return false;
				}
				origin += direction * skip;
				remaining -= skip;
			}
			return false;
		}

		float EnemyGun::ComputeQuality(
			float distance, float lateralSpeed, bool crouching, bool prone, bool headOnly, float aimSeconds) const noexcept
		{
			// 距離：近いほど当たる。射程の端は、EnemyControllerが射撃を始める距離。
			const float farDistance = m_controller ? (std::max)(m_controller->GetHoldDistance(), m_nearDistance + 1.0f) : m_nearDistance + 1.0f;
			float quality = Lerp(m_nearQuality, m_farQuality, (distance - m_nearDistance) / (farDistance - m_nearDistance));
			// 横への動き：速いほど当たらない（まっすぐ向かって来る・離れる動きは、狙いやすいので数えない）。
			if (m_lateralHalfSpeed > 0.0f && std::isfinite(lateralSpeed) && lateralSpeed > 0.0f) {
				quality *= 1.0f / (1.0f + lateralSpeed / m_lateralHalfSpeed);
			}
			// 姿勢：低いほど当たらない。物陰から頭だけ出している時も当たりにくい。
			if (prone) {
				quality *= m_proneQuality;
			}
			else if (crouching) {
				quality *= m_crouchQuality;
			}
			if (headOnly) {
				quality *= m_headOnlyQuality;
			}
			// 狙い始めは外しやすく、狙い続けるほど当たる。
			quality *= Lerp(m_unsettledQuality, 1.0f, m_settleSeconds > 0.0f ? aimSeconds / m_settleSeconds : 1.0f);
			return std::clamp(quality, MinQuality, MaxQuality);
		}

		float EnemyGun::ComputeDamage(float distance, float quality) const noexcept
		{
			const float farDistance = m_controller ? (std::max)(m_controller->GetHoldDistance(), m_nearDistance + 1.0f) : m_nearDistance + 1.0f;
			const float distanceScale = Lerp(1.0f, m_farDamageScale, (distance - m_nearDistance) / (farDistance - m_nearDistance));
			// 当たり方：狙いの良さが低ければかすり傷、高ければ急所。
			const float hitScale = quality <= SolidQuality
				? Lerp(m_grazeDamageScale, 1.0f, (quality - GrazeQuality) / (SolidQuality - GrazeQuality))
				: Lerp(1.0f, m_criticalDamageScale, (quality - SolidQuality) / (CriticalQuality - SolidQuality));
			return m_shotDamage * distanceScale * hitScale;
		}

		bool EnemyGun::Fire()
		{
			// 物陰で視線が通らなければ撃たない。胴が見えなければ、頭を狙う。
			Engine::Vector3 aimPoint;
			bool headOnly = false;
			if (!m_vision->FindAimPoint(aimPoint, headOnly)) {
				return false;
			}
			const Engine::Vector3 muzzle = GetMuzzlePosition();
			if (IsAllyInLine(muzzle, aimPoint) || IsAllyBeyondTarget(muzzle, aimPoint)) {
				++m_heldForAllyCount;
				return false;
			}

			const Engine::Vector3 shooter = m_transform->GetPosition();
			const Engine::Vector3 targetPosition = m_target->GetPosition();
			Engine::Vector3 line(targetPosition.x - shooter.x, 0.0f, targetPosition.z - shooter.z);
			const float distance = line.Length();
			float lateralSpeed = 0.0f;
			if (distance > DirectionEpsilon && m_targetHealth) {
				line /= distance;
				const Engine::Vector3 velocity = m_targetHealth->GetHorizontalVelocity();
				lateralSpeed = (velocity - line * velocity.Dot(line)).Length();
			}
			const bool prone = m_targetPosture && m_targetPosture->IsProne();
			const bool crouching = m_targetPosture && m_targetPosture->IsCrouching();
			const float quality = ComputeQuality(distance, lateralSpeed, crouching, prone, headOnly, m_aimTime - m_aimSeconds);

			++m_shotCount;
			--m_magazine;
			m_lastShot = ShotResult{};
			m_lastShot.Quality = quality;
			m_lastShot.From = muzzle;
			// 「狙いの良さ」をためて、1を超えた発が当たる。
			m_accuracy += quality;
			const float sequence = Fraction(static_cast<float>(m_shotCount) * SequenceStep + m_seed);
			if (m_accuracy >= 1.0f) {
				m_accuracy -= 1.0f;
				++m_hitCount;
				// ばらつきは、撃った回数から決まる数列で付ける（乱数を使わない）。
				const float damage = ComputeDamage(distance, quality) * (1.0f + m_damageSpread * (sequence * 2.0f - 1.0f));
				m_lastShot.Hit = true;
				m_lastShot.Damage = damage;
				m_lastShot.To = aimPoint;
				if (m_targetHealth) {
					m_targetHealth->ApplyDamage(damage, shooter);
				}
			}
			else {
				// 外れた弾は、狙った点から横と上へそれて、壁・床に当たる所まで飛ぶ。
				Engine::Vector3 toAim = aimPoint - muzzle;
				const float aimLength = toAim.Length();
				Engine::Vector3 direction = aimLength > DirectionEpsilon ? toAim / aimLength : Engine::Vector3::UnitZ;
				const Engine::Vector3 side(direction.z, 0.0f, -direction.x);
				const float sideSign = (m_shotCount % 2 == 0) ? 1.0f : -1.0f;
				const float sideAmount = Lerp(MissSideMin, MissSideMax, sequence);
				const float upAmount = MissUpMax * Fraction(static_cast<float>(m_shotCount) * SequenceStepB + m_seed);
				Engine::Vector3 missDirection = aimPoint + side * (sideSign * sideAmount) + Engine::Vector3(0.0f, upAmount, 0.0f) - muzzle;
				missDirection.Normalize();
				Engine::Collision::RaycastHit hit;
				if (Engine::Manager::ColliderManager::Instance().Raycast(muzzle, missDirection, MissRange, MissQueryMask, hit)) {
					m_lastShot.To = hit.Point;
					m_lastShot.HitSurface = true;
					m_lastShot.SurfaceNormal = hit.Normal;
				}
				else {
					m_lastShot.To = muzzle + missDirection * MissRange;
				}
			}

			// 銃声は、撃った警備兵の足元から広がる（離れた仲間が、物音として調べに来る）。
			Game::Manager::NoiseManager::Instance().Emit(shooter, m_gunshotNoiseRadius);
			++m_shotSoundCount;
			Engine::Manager::AudioManager::Instance().Play(m_shotSound, m_shotVolume);
			m_fireVisualTimer = m_shotInterval * FireVisualRatio;
			Engine::Vector3 shotDirection = m_lastShot.To - m_lastShot.From;
			shotDirection.Normalize();
			SpawnShotEffects(shotDirection);
			return true;
		}

		void EnemyGun::SpawnShotEffects(const Engine::Vector3& direction)
		{
			// 消音や自己検証でも出す（見た目だけで、撃つ・当たる結果には関わらない）。
			auto& effects = Engine::Manager::EffectManager::Instance();
			// 弾の通り道に、ごく薄い筋を一瞬だけ残す。
			effects.SpawnStreak(m_trailEffect, m_lastShot.From, m_lastShot.To);
			// 銃口の小さな光（撃つ向きへ）と、周りを一瞬照らす明かり。
			effects.SpawnBurst(m_muzzleEffect, m_lastShot.From, direction);
			Game::Manager::FlashLightManager::Instance().Add(m_lastShot.From + direction * FlashForward,
				Engine::Vector3(m_flashColor.x, m_flashColor.y, m_flashColor.z), m_flashIntensity, m_flashRange, m_flashSeconds);
			// 外れた弾が壁・床に当たった所に、面から跳ね返る向きへ火花を散らす（主人公に当たった時は出さない）。
			if (m_lastShot.HitSurface) {
				effects.SpawnBurst(m_sparkEffect, m_lastShot.To + m_lastShot.SurfaceNormal * 1.0f, m_lastShot.SurfaceNormal);
			}
		}

		void EnemyGun::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			const auto positive = [](float& target) {
				return [&target](float value) {
					if (std::isfinite(value) && value >= 0.0f) {
						target = value;
					}
				};
			};
			using Engine::Reflection::ReflectFloat;
			if (visitor.BeginGroup("撃ち方")) {
				ReflectFloat(visitor, "aimSeconds", "構えてから最初の1発までの秒数", m_aimSeconds, { 0.0f, 3.0f, "%.2f" }, positive(m_aimSeconds));
				int burstCount = m_burstCount;
				if (visitor.Int("burstCount", "1回の連射の発数", burstCount, 1, 30)) {
					m_burstCount = (std::max)(burstCount, 1);
				}
				float shotInterval = m_shotInterval;
				if (visitor.Float("shotInterval", "連射の1発ごとの間隔（秒）", shotInterval, { 0.03f, 1.0f, "%.2f" }) &&
					std::isfinite(shotInterval) && shotInterval >= 0.02f) {
					m_shotInterval = shotInterval;
				}
				ReflectFloat(visitor, "burstPause", "連射と連射の間の小休止（秒）", m_burstPause, { 0.0f, 5.0f, "%.2f" }, positive(m_burstPause));
				int magazineSize = m_magazineSize;
				if (visitor.Int("magazineSize", "弾倉の発数", magazineSize, 1, 200)) {
					// 満タンだった弾倉は、発数を変えても満タンのまま（保存データの発数が初期値より多い時も、最初の弾倉から効く）。
					const bool wasFull = m_magazine >= m_magazineSize;
					m_magazineSize = (std::max)(magazineSize, 1);
					m_magazine = wasFull ? m_magazineSize : (std::min)(m_magazine, m_magazineSize);
				}
				ReflectFloat(visitor, "reloadSeconds", "弾倉を替える秒数", m_reloadSeconds, { 0.1f, 8.0f, "%.2f" }, positive(m_reloadSeconds));
				// 弾倉の音を鳴らす時。弾倉を替えるモーションで、左手が弾倉を抜く時・入れる時に合わせてある。
				ReflectFloat(visitor, "magazineOutRatio", "弾倉を外す音を鳴らす時（替える秒数に対する割合）", m_magazineOutRatio, { 0.0f, 1.0f, "%.2f" },
					[this](float value) { SetMagazineSoundRatios(value, m_magazineInRatio); });
				ReflectFloat(visitor, "magazineInRatio", "弾倉を入れる音を鳴らす時（替える秒数に対する割合）", m_magazineInRatio, { 0.0f, 1.0f, "%.2f" },
					[this](float value) { SetMagazineSoundRatios(m_magazineOutRatio, value); });
				visitor.EndGroup();
			}
			if (visitor.BeginGroup("当たりやすさ（狙いの良さ）")) {
				ReflectFloat(visitor, "nearDistance", "「近い」とみなす距離", m_nearDistance, { 0.0f, 600.0f, "%.0f" }, positive(m_nearDistance));
				visitor.Float("nearQuality", "近い時の当たりやすさ", m_nearQuality, { 0.0f, 1.0f, "%.2f" });
				visitor.Float("farQuality", "射程の端での当たりやすさ", m_farQuality, { 0.0f, 1.0f, "%.2f" });
				ReflectFloat(visitor, "lateralHalfSpeed", "当たりやすさが半分になる横の速さ", m_lateralHalfSpeed, { 0.0f, 600.0f, "%.0f" }, positive(m_lateralHalfSpeed));
				visitor.Float("crouchQuality", "しゃがみの倍率", m_crouchQuality, { 0.0f, 1.0f, "%.2f" });
				visitor.Float("proneQuality", "匍匐の倍率", m_proneQuality, { 0.0f, 1.0f, "%.2f" });
				visitor.Float("headOnlyQuality", "頭だけ見えている時の倍率", m_headOnlyQuality, { 0.0f, 1.0f, "%.2f" });
				visitor.Float("unsettledQuality", "狙い始めの倍率", m_unsettledQuality, { 0.0f, 1.0f, "%.2f" });
				ReflectFloat(visitor, "settleSeconds", "狙いが定まるまでの秒数", m_settleSeconds, { 0.0f, 6.0f, "%.2f" }, positive(m_settleSeconds));
				visitor.EndGroup();
			}
			if (visitor.BeginGroup("ダメージ")) {
				ReflectFloat(visitor, "shotDamage", "基本のダメージ", m_shotDamage, { 0.0f, 100.0f, "%.1f" }, positive(m_shotDamage));
				visitor.Float("farDamageScale", "射程の端での倍率", m_farDamageScale, { 0.0f, 1.0f, "%.2f" });
				visitor.Float("grazeDamageScale", "かすり傷の倍率", m_grazeDamageScale, { 0.0f, 1.0f, "%.2f" });
				visitor.Float("criticalDamageScale", "急所の倍率", m_criticalDamageScale, { 1.0f, 4.0f, "%.2f" });
				visitor.Float("damageSpread", "ばらつきの幅（±）", m_damageSpread, { 0.0f, 0.5f, "%.2f" });
				visitor.EndGroup();
			}
			ReflectFloat(visitor, "gunshotNoiseRadius", "銃声が届く半径", m_gunshotNoiseRadius, { 0.0f, 2000.0f, "%.0f" }, positive(m_gunshotNoiseRadius));
			visitor.Float("shotVolume", "銃声の大きさ", m_shotVolume, { 0.0f, 1.0f, "%.2f" });
			// 弾の見た目のうち、銃口の明かり（筋・銃口の光・火花の粒は Assets/Effects の JSON）。
			if (visitor.BeginGroup("弾の見た目")) {
				visitor.ColorValue("muzzleFlashColor", "銃口の明かりの色", m_flashColor);
				ReflectFloat(visitor, "muzzleFlashIntensity", "銃口の明かりの明るさ", m_flashIntensity, { 0.0f, 50.0f, "%.1f" }, positive(m_flashIntensity));
				ReflectFloat(visitor, "muzzleFlashRange", "銃口の明かりの届く距離", m_flashRange, { 0.0f, 1000.0f, "%.0f" }, positive(m_flashRange));
				ReflectFloat(visitor, "muzzleFlashSeconds", "銃口の明かりの秒数", m_flashSeconds, { 0.01f, 1.0f, "%.3f" }, positive(m_flashSeconds));
				visitor.EndGroup();
			}
		}
	} // namespace Component
} // namespace Game
