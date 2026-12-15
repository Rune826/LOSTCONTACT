//! @file PlayerTranquilizer.h
//! @brief Playerの麻酔銃（構え・射撃・照準と残弾の表示）のPlayerTranquilizerコンポーネント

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

		//! Playerの麻酔銃。右クリックを押している間は構え、構え中に左クリックで1発撃つ。
		//! @detail 構えている間は、カメラが肩越しに寄り、走れず、カメラの向きを向く。
		//! 弾は画面中央（カメラの視線）をまっすぐ瞬時に進み、Enemyの体に当たれば眠らせ、
		//! 壁・床に当たればそこで着弾音（物音）を出す。撃った位置からは発射音（物音）を出す。
		//! 操作が止まっている間（隠れ中・決着後）は構えられない。構え中の照準と、残りの弾数を画面に出す。
		//!
		//! 押し戻し後のカメラとEnemyの位置で撃つためLateUpdateで動く。
		//! Enemyの視界より先に動くので、当たったEnemyは同じフレームから見なくなる。
		class PlayerTranquilizer final : public Engine::Component::Component {
		public:
			//! 直前の1発の結果（自己検証やデバッグ表示用）。
			struct ShotResult {
				bool HitEnemy = false;		//!< Enemyの体に当たった。
				bool HitSurface = false;	//!< 壁・床に当たった（着弾音を出した）。
				Engine::Vector3 Point = Engine::Vector3::Zero;	//!< 当たった位置。
				Engine::Vector3 Shooter = Engine::Vector3::Zero;	//!< 撃った時のPlayerの足元。
				EnemyController* Enemy = nullptr;	//!< 当たったEnemy。所有権は持たない。
			};

			//  Playerの操作とカメラを受け取って作る。
			//! @param [in] controller Playerの操作。Sceneが所有し、このComponentより長く生存させる。無いと、Initで止める
			//! @param [in] camera     Playerのカメラ。Sceneが所有し、このComponentより長く生存させる。無いと、Initで止める
			PlayerTranquilizer(PlayerController* controller, PlayerCamera* camera) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			//  最大の弾数を設定し、今の弾数も最大にする。
			//! @param [in] ammo 最大の弾数。負なら何もしない
			void SetMaxAmmo(int ammo) noexcept;
			//! 最大の弾数を返す。
			//! @return 最大の弾数
			int GetMaxAmmo() const noexcept { return m_maxAmmo; }
			//  今の弾数を設定する。
			//! @param [in] ammo 今の弾数。0〜最大に収める
			void SetAmmo(int ammo) noexcept;
			//! 今の弾数を返す。
			//! @return 今の弾数
			int GetAmmo() const noexcept { return m_ammo; }
			//  射程を設定する。
			//! @param [in] range 射程（カメラからの距離）。0以下か有限でなければ何もしない
			void SetRange(float range) noexcept;
			//  撃ってから次に撃てるまでの秒数を設定する。
			//! @param [in] seconds 秒数。負か有限でなければ何もしない
			void SetCooldownSeconds(float seconds) noexcept;
			//  当たったEnemyが眠る秒数を設定する。
			//! @param [in] seconds 秒数。0以下か有限でなければ何もしない
			void SetSleepSeconds(float seconds) noexcept;
			//  発射音と着弾音の届く半径を設定する。
			//! @param [in] shotRadius   発射音（物音）の半径。着弾音と合わせ、どちらかが負か有限でなければ何も変えない
			//! @param [in] impactRadius 着弾音（物音）の半径
			void SetNoiseRadii(float shotRadius, float impactRadius) noexcept;
			//  スピーカーから鳴らす発射音（消音器を付けたような音）を設定し、すぐ読む。
			//! @param [in] path 発射音のファイル。無ければ鳴らさない
			void SetShotSound(std::filesystem::path path);
			//! 発射音を読めているかを返す。自己検証に使う。
			//! @retval true  読めている
			//! @retval false 発射音が無い・読めなかった
			bool HasShotSound() const noexcept { return m_shotSound != nullptr; }

			//! 構えているかを返す。
			//! @retval true  構えている
			//! @retval false 構えていない
			bool IsAiming() const noexcept { return m_isAiming; }
			//! これまでに撃った回数を返す。
			//! @return 撃った回数
			std::uint32_t GetShotCount() const noexcept { return m_shotCount; }
			//! 直前の1発の結果を返す。
			//! @return 直前の1発の結果
			const ShotResult& GetLastShot() const noexcept { return m_lastShot; }

			//  マウスの代わりに使う構えの入力を設定する（自己検証用）。設定中は右クリックも左クリックも読まない。
			//! @param [in] aiming trueで構える
			void SetScriptedAim(bool aiming) noexcept;
			//  マウスの代わりの構えの入力と、撃つ頼みを解き、マウスを読むのに戻す。
			void ClearScriptedAim() noexcept;
			//! 次のLateUpdateで、左クリックと同じように撃とうとする（自己検証用）。
			//! @detail 撃てるかは構え・弾数・間隔で決まる。
			void RequestFire() noexcept { m_isFireRequested = true; }
			//! 次に撃てるまでの残りを0にする（自己検証で条件をそろえる時に使う）。
			void ResetCooldown() noexcept { m_cooldownTimer = 0.0f; }

			//! 型名「PlayerTranquilizer」を返す。
			//! @return "PlayerTranquilizer"
			const char* GetTypeName() const noexcept override { return "PlayerTranquilizer"; }
			//  弾数・射程・間隔・眠らせる秒数・物音の半径・発射音の大きさを、Playerの調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			//  1発撃つ（弾を減らし、発射音を出し、カメラの視線にレイを飛ばして当たった物で結果を決める）。
			void Fire();
			//  発射音を読み直す。
			void LoadShotSound();
			//  構え中の照準と、残弾を描く。
			void DrawOverlay();
			//  右下の残弾（大きな数字と、最大弾数ぶんの弾の印）を描く。
			//! @param [in,out] drawList 描き込む先
			//! @param [in]     viewport 画面
			//! @param [in]     scale    画面高720pxに対する大きさの倍率
			void DrawAmmo(ImDrawList& drawList, const ImGuiViewport& viewport, float scale) const;

			PlayerController* m_controller = nullptr;				//!< Playerの操作。同じGameObjectが所有する。
			PlayerCamera* m_camera = nullptr;						//!< Playerのカメラ。カメラのGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;	//!< Playerの位置。同じGameObjectが所有する。
			int m_maxAmmo = 3;					//!< 最大の弾数（調整値）
			int m_ammo = 3;						//!< 今の弾数
			float m_ammoFlashTimer = 0.0f;		//!< 撃った直後に、使った弾の印と数字を光らせる残りの秒数
			float m_range = 1000.0f;			//!< 射程（カメラからの距離。調整値）
			float m_cooldownSeconds = 1.0f;		//!< 撃ってから次に撃てるまでの秒数（調整値）
			float m_sleepSeconds = 30.0f;		//!< 当たったEnemyが眠る秒数（調整値）
			float m_shotNoiseRadius = 150.0f;	//!< 発射音（物音）の半径（調整値）
			float m_impactNoiseRadius = 300.0f;	//!< 着弾音（物音）の半径（調整値）
			//! スピーカーから鳴らす発射音のファイル。
			//! @detail Enemyが聞くかは、物音の半径だけで決まる（この音や大きさとは関係しない）。
			std::filesystem::path m_shotSoundPath;
			std::shared_ptr<Engine::Resource::SoundResource> m_shotSound;	//!< 読み込んだ発射音。無ければnullptr
			float m_shotVolume = 0.7f;			//!< 発射音の大きさ（0〜1。調整値）

			float m_cooldownTimer = 0.0f;		//!< 次に撃てるまでの残りの秒数
			bool m_isAiming = false;			//!< 構えているか
			bool m_hasScriptedAim = false;		//!< マウスの代わりの構えの入力を使っているか
			bool m_scriptedAim = false;			//!< マウスの代わりの構えの入力（trueで構える）
			bool m_isFireRequested = false;		//!< 次のLateUpdateで撃とうとするか
			std::uint32_t m_shotCount = 0;		//!< これまでに撃った回数
			ShotResult m_lastShot;				//!< 直前の1発の結果
			std::uint64_t m_uiFunctionId = 0;	//!< GameUIへ登録した描画の関数のID
		};
	} // namespace Component
} // namespace Game
