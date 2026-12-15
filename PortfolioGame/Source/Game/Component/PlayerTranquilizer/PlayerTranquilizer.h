#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

struct ImDrawList;
struct ImGuiViewport;

namespace Engine {
	namespace Component {
		class Transform;
	}
	namespace Resource {
		class SoundResource;
	}
}

namespace Game {
	namespace Component {
		class EnemyController;
		class PlayerCamera;
		class PlayerController;

		// 主人公の麻酔銃。右クリックを押している間は構え（カメラが肩越しに寄り、走れず、カメラの向きを向く）、
		// 構え中に左クリックで1発撃つ。弾は画面中央（カメラの視線）をまっすぐ瞬時に進み、
		// 鬼の体に当たれば眠らせ、壁・床に当たればそこで着弾音（物音）を出す。撃った位置からは発射音（物音）を出す。
		// 操作が止まっている間（隠れ中・決着後）は構えられない。構え中の照準と、残りの弾数を画面に出す。
		// 押し戻し後のカメラと鬼の位置で撃つためLateUpdateで動く。鬼の視界より先に動くので、当たった鬼は同じフレームから見なくなる。
		class PlayerTranquilizer final : public Engine::Component::Component {
		public:
			// 直前の1発の結果（自己検証やデバッグ表示用）。
			struct ShotResult {
				bool HitEnemy = false;		// 鬼の体に当たった。
				bool HitSurface = false;	// 壁・床に当たった（着弾音を出した）。
				Engine::Vector3 Point = Engine::Vector3::Zero;	// 当たった位置。
				Engine::Vector3 Shooter = Engine::Vector3::Zero;	// 撃った時の主人公の足元。
				EnemyController* Enemy = nullptr;	// 当たった鬼。所有権は持たない。
			};

			// controllerとcameraは主人公のもの。Sceneが所有し、このComponentより長く生存させる。
			PlayerTranquilizer(PlayerController* controller, PlayerCamera* camera) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 最大の弾数と、今の弾数。最大を変えると今の弾数も最大にする。
			void SetMaxAmmo(int ammo) noexcept;
			int GetMaxAmmo() const noexcept { return m_maxAmmo; }
			void SetAmmo(int ammo) noexcept;
			int GetAmmo() const noexcept { return m_ammo; }
			// 射程（カメラからの距離）、次に撃てるまでの秒数、当たった鬼が眠る秒数。
			void SetRange(float range) noexcept;
			void SetCooldownSeconds(float seconds) noexcept;
			void SetSleepSeconds(float seconds) noexcept;
			// 発射音と着弾音の届く半径。
			void SetNoiseRadii(float shotRadius, float impactRadius) noexcept;
			// スピーカーから鳴らす発射音（消音器を付けたような音）。渡した時に読む（AddComponentはInitを先に呼ぶため）。無ければ鳴らさない。
			void SetShotSound(std::filesystem::path path);
			// 発射音を読めているか。自己検証に使う。
			bool HasShotSound() const noexcept { return m_shotSound != nullptr; }

			bool IsAiming() const noexcept { return m_isAiming; }
			// これまでに撃った回数と、直前の1発の結果。
			std::uint32_t GetShotCount() const noexcept { return m_shotCount; }
			const ShotResult& GetLastShot() const noexcept { return m_lastShot; }

			// マウスの代わりに使う構えの入力（自己検証用）。設定中は右クリックを読まない。
			void SetScriptedAim(bool aiming) noexcept;
			void ClearScriptedAim() noexcept;
			// 次のLateUpdateで、左クリックと同じように撃とうとする（自己検証用）。撃てるかは構え・弾数・間隔で決まる。
			void RequestFire() noexcept { m_isFireRequested = true; }
			// 次に撃てるまでの残りを0にする（自己検証で条件をそろえる時に使う）。
			void ResetCooldown() noexcept { m_cooldownTimer = 0.0f; }

			// 弾数・射程・間隔・眠らせる秒数・物音の半径を、主人公の調整値として出す。
			const char* GetTypeName() const noexcept override { return "PlayerTranquilizer"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			void Fire();
			// 発射音を読み直す。ファイルが無ければ、読み込みの失敗を出さずに鳴らさない。
			void LoadShotSound();
			void DrawOverlay();
			// 右下の残弾（大きな数字と、最大弾数ぶんの弾の印）を描く。
			void DrawAmmo(ImDrawList& drawList, const ImGuiViewport& viewport, float scale) const;

			PlayerController* m_controller = nullptr;				// 同じGameObjectが所有する。
			PlayerCamera* m_camera = nullptr;						// カメラのGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			int m_maxAmmo = 3;
			int m_ammo = 3;
			float m_ammoFlashTimer = 0.0f;	// 撃った直後に、使った弾の印と数字を光らせる残りの秒数
			float m_range = 1000.0f;
			float m_cooldownSeconds = 1.0f;
			float m_sleepSeconds = 30.0f;
			float m_shotNoiseRadius = 150.0f;
			float m_impactNoiseRadius = 300.0f;
			// スピーカーから鳴らす発射音と、その大きさ（0〜1）。警備兵が聞くかは、物音の半径だけで決まる。
			std::filesystem::path m_shotSoundPath;
			std::shared_ptr<Engine::Resource::SoundResource> m_shotSound;
			float m_shotVolume = 0.7f;

			float m_cooldownTimer = 0.0f;
			bool m_isAiming = false;
			bool m_hasScriptedAim = false;
			bool m_scriptedAim = false;
			bool m_isFireRequested = false;
			std::uint32_t m_shotCount = 0;
			ShotResult m_lastShot;
			std::uint64_t m_uiFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
