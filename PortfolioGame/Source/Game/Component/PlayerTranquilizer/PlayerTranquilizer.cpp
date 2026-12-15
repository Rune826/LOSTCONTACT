//! @file PlayerTranquilizer.cpp
//! @brief PlayerTranquilizerコンポーネントの実装

#include "PlayerTranquilizer.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <system_error>
#include <utility>

#include "../EnemyController/EnemyController.h"
#include "../PlayerCamera/PlayerCamera.h"
#include "../PlayerController/PlayerController.h"
#include "../../Manager/NoiseManager/NoiseManager.h"
#include "../../Utility/ScreenProjection/ScreenProjection.h"
#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/Collider/Collider.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/AudioManager/AudioManager.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../../Engine/Utility/GameUI/GameUI.h"

namespace Game {
	namespace Component {
		namespace {
			//! 向きの長さの2乗がこれ以下なら、向きが決まらないとみなす。
			constexpr float DirectionEpsilon = 1.0e-6f;
			//! 弾が当たる相手。壁・柱・隠れ場所・床と、Enemyの体。Playerの体は含めない。
			constexpr Engine::LayerMask ShotQueryMask =
				Engine::LayerMask::FromLayers({
					Engine::CollisionLayer::Wall,
					Engine::CollisionLayer::Ground,
					Engine::CollisionLayer::Enemy });

			//! 照準の、中央から線の始まりまでの空き（照準と残弾の大きさは、画面高720pxでの値）。
			constexpr float ReticleGap = 4.0f;
			constexpr float ReticleLength = 9.0f;			//!< 照準の線の長さ
			constexpr float ReticleThickness = 2.0f;		//!< 照準の線の太さ
			constexpr float ReticleOutlineThickness = 4.0f;	//!< 照準の縁取りの太さ
			constexpr ImU32 ReticleColor = IM_COL32(255, 255, 255, 235);	//!< 照準の色
			constexpr ImU32 OutlineColor = IM_COL32(0, 0, 0, 200);			//!< 照準・数字・弾の印の縁取りの色
			//! 残弾の表示の、画面の右と下の端からの余白。
			//! @detail 残弾は、右下に大きな数字と、その左に最大弾数ぶんの弾の印を並べる（企画書「画面表示（HUD）」）。
			//! 後ろに右から濃くなる暗い帯と琥珀の細い線を敷き、ミニマップと同じ色味にそろえる。
			//! 残っている弾は塗り（先が丸く、根元が真鍮色）、撃った分は暗い枠だけ。撃った直後は使った弾の印と数字を光らせる。
			//! 残りが少ない時は数字を琥珀、無くなったら赤にする。
			constexpr float AmmoMargin = 24.0f;
			constexpr float AmmoNumberScale = 1.3f;		//!< メニューの太字（36px）に掛ける大きさ
			constexpr float AmmoNumberPop = 0.12f;		//!< 撃った直後に数字を大きくする割合
			constexpr float AmmoBulletWidth = 6.0f;		//!< 弾の印の幅
			constexpr float AmmoBulletHeight = 18.0f;	//!< 弾の印の高さ
			constexpr float AmmoBulletGap = 3.0f;		//!< 弾の印の間
			constexpr float AmmoBulletCaseRatio = 0.32f;	//!< 弾の印のうち、根元の真鍮色の割合
			constexpr float AmmoNumberGap = 10.0f;		//!< 弾の印と数字の間
			constexpr float AmmoPanelPadding = 14.0f;	//!< 帯が文字と印からはみ出す量
			constexpr float AmmoFlashSeconds = 0.35f;	//!< 撃った直後に、使った弾の印と数字を光らせる秒数
			constexpr float AmmoLowRatio = 0.25f;		//!< 残りがこの割合以下なら数字を琥珀にする
			constexpr ImU32 AmmoColor = IM_COL32(240, 238, 230, 245);		//!< 数字のふだんの色
			constexpr ImU32 LowAmmoColor = IM_COL32(255, 176, 56, 245);		//!< 残りが少ない時の数字の色（琥珀）
			constexpr ImU32 EmptyAmmoColor = IM_COL32(255, 96, 86, 245);	//!< 弾が無い時の数字の色（赤）
			constexpr ImU32 BulletTipColor = IM_COL32(236, 234, 226, 245);	//!< 残っている弾の印の、先の色
			constexpr ImU32 BulletCaseColor = IM_COL32(206, 160, 84, 245);	//!< 残っている弾の印の、根元の色（真鍮色）
			constexpr ImU32 SpentBulletColor = IM_COL32(240, 238, 230, 70);	//!< 撃った弾の印の枠の色
			constexpr ImU32 AmmoPanelColor = IM_COL32(0, 0, 0, 120);		//!< 後ろの帯の、右端の色
			constexpr ImU32 AmmoPanelClear = IM_COL32(0, 0, 0, 0);			//!< 後ろの帯の、左端の色（透明）
			constexpr ImU32 AmmoLineColor = IM_COL32(239, 159, 39, 190);	//!< 琥珀の細い線の、右端の色
			constexpr ImU32 AmmoLineClear = IM_COL32(239, 159, 39, 0);		//!< 琥珀の細い線の、左端の色（透明）
		}

		//----------------------------------------------------------------------------
		//! Playerの操作とカメラを受け取って作る。
		//----------------------------------------------------------------------------
		PlayerTranquilizer::PlayerTranquilizer(PlayerController* controller, PlayerCamera* camera) noexcept
			: m_controller(controller),
			m_camera(camera)
		{
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのTransformを探し、弾を最大まで込め、発射音を読み、描画の関数をGameUIへ登録する。
		//! @detail PlayerController・PlayerCamera・Transformのどれかが無ければ、エラーを出してこのコンポーネントを止める。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_controller || !m_camera || !m_transform) {
				Engine::LogError("PlayerTranquilizerにはPlayerController・PlayerCamera・Transformが必要です。");
				SetActive(false);
				return;
			}
			m_ammo = m_maxAmmo;
			// 発射音。無ければ鳴らさない（撃つ事・物音を出す事は変わらない）。
			// AddComponentから呼ばれた時はまだパスが無いので、SetShotSoundでも読む。
			LoadShotSound();
			// ゲームUIへ登録し、毎フレーム描いてもらう。
			m_uiFunctionId = Engine::GameUI::Register(
				[this]() {
					DrawOverlay();
				});
		}

		//----------------------------------------------------------------------------
		//! 構えるかを決めて操作とカメラへ伝え、撃つ入力があり撃てる時は1発撃つ。
		//! @detail 撃てるのは、構えていて、次に撃てるまでの待ちが終わり、弾が残っている時だけ。
		//! マウスは、ゲームへ取り込んでいる間だけ読む。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::LateUpdate(float deltaTime)
		{
			if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			auto& input = Engine::Manager::InputManager::Instance();
			const bool isMouseLocked = input.IsMouseLocked();

			// 構えは右クリックを押している間だけ。操作が止まっている間（隠れ中・決着後）は構えられない。
			const bool wantsAim = m_hasScriptedAim
				? m_scriptedAim
				: isMouseLocked && input.IsMousePressed(Engine::Manager::InputManager::MouseButton::RIGHT);
			// 伏せている間と、伏せる・起きる途中も構えられない（企画書「匍匐（初版の値）」）。
			m_isAiming = wantsAim && m_controller->IsControlEnabled() &&
				!m_controller->IsProne() && !m_controller->IsChangingPosture();
			// 移動とカメラは次のフレームのUpdateから構えに合わせる。
			m_controller->SetAiming(m_isAiming);
			m_camera->SetAiming(m_isAiming);

			if (m_cooldownTimer > 0.0f) {
				m_cooldownTimer = (std::max)(0.0f, m_cooldownTimer - deltaTime);
			}
			m_ammoFlashTimer = (std::max)(0.0f, m_ammoFlashTimer - deltaTime);
			const bool wantsFire = m_isFireRequested ||
				(!m_hasScriptedAim && isMouseLocked &&
					input.IsMouseTriggered(Engine::Manager::InputManager::MouseButton::LEFT));
			m_isFireRequested = false;
			if (wantsFire && m_isAiming && m_cooldownTimer <= 0.0f && m_ammo > 0) {
				Fire();
			}
		}

		//----------------------------------------------------------------------------
		//! GameUIへの登録を外し、Playerの構えを解いて、参照と発射音を手放す。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::Uninit()
		{
			Engine::GameUI::Unregister(m_uiFunctionId);
			m_uiFunctionId = Engine::InvalidGameUIFunctionId;
			if (m_controller) {
				m_controller->SetAiming(false);
			}
			m_controller = nullptr;
			m_camera = nullptr;
			m_transform = nullptr;
			m_isAiming = false;
			m_hasScriptedAim = false;
			m_isFireRequested = false;
			m_lastShot = {};
			m_shotSound.reset();
		}

		//----------------------------------------------------------------------------
		//! スピーカーから鳴らす発射音（消音器を付けたような音）を設定し、すぐ読む。
		//! @detail 渡した時に読む（AddComponentはInitを先に呼ぶため、Initの時にはまだパスが無い）。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::SetShotSound(std::filesystem::path path)
		{
			m_shotSoundPath = std::move(path);
			LoadShotSound();
		}

		//----------------------------------------------------------------------------
		//! 発射音を読み直す。
		//! @detail ファイルが無ければ、読み込みの失敗を出さずに鳴らさない。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::LoadShotSound()
		{
			m_shotSound.reset();
			std::error_code error;
			if (!m_shotSoundPath.empty() && std::filesystem::exists(m_shotSoundPath, error)) {
				m_shotSound = Engine::Manager::AudioManager::Instance().Load(m_shotSoundPath);
			}
		}

		//----------------------------------------------------------------------------
		//! 最大の弾数を設定し、今の弾数も最大にする。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::SetMaxAmmo(int ammo) noexcept
		{
			if (ammo >= 0) {
				m_maxAmmo = ammo;
				m_ammo = ammo;
			}
		}

		//----------------------------------------------------------------------------
		//! 今の弾数を設定する。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::SetAmmo(int ammo) noexcept
		{
			m_ammo = std::clamp(ammo, 0, m_maxAmmo);
		}

		//----------------------------------------------------------------------------
		//! 射程を設定する。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::SetRange(float range) noexcept
		{
			if (std::isfinite(range) && range > 0.0f) {
				m_range = range;
			}
		}

		//----------------------------------------------------------------------------
		//! 撃ってから次に撃てるまでの秒数を設定する。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::SetCooldownSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds >= 0.0f) {
				m_cooldownSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 当たったEnemyが眠る秒数を設定する。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::SetSleepSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds > 0.0f) {
				m_sleepSeconds = seconds;
			}
		}

		//----------------------------------------------------------------------------
		//! 発射音と着弾音の届く半径を設定する。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::SetNoiseRadii(float shotRadius, float impactRadius) noexcept
		{
			if (std::isfinite(shotRadius) && shotRadius >= 0.0f &&
				std::isfinite(impactRadius) && impactRadius >= 0.0f) {
				m_shotNoiseRadius = shotRadius;
				m_impactNoiseRadius = impactRadius;
			}
		}

		//----------------------------------------------------------------------------
		//! マウスの代わりに使う構えの入力を設定する（自己検証用）。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::SetScriptedAim(bool aiming) noexcept
		{
			m_hasScriptedAim = true;
			m_scriptedAim = aiming;
		}

		//----------------------------------------------------------------------------
		//! マウスの代わりの構えの入力と、撃つ頼みを解き、マウスを読むのに戻す。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::ClearScriptedAim() noexcept
		{
			m_hasScriptedAim = false;
			m_scriptedAim = false;
			m_isFireRequested = false;
		}

		//----------------------------------------------------------------------------
		//! 1発撃つ（弾を減らし、発射音を出し、カメラの視線にレイを飛ばして当たった物で結果を決める）。
		//! @detail Enemyに当たれば眠らせ、それ以外に当たれば着弾音（物音）を出す。何にも当たらなければ着弾音は出ない。
		//! 呼ぶ側が、構え・弾数・間隔を確かめてから呼ぶ。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::Fire()
		{
			--m_ammo;
			++m_shotCount;
			m_ammoFlashTimer = AmmoFlashSeconds;
			m_cooldownTimer = m_cooldownSeconds;
			m_lastShot = {};
			m_lastShot.Shooter = m_transform->GetPosition();

			// 発射音は、撃ったPlayerの足元から広がる。
			auto& noise = Game::Manager::NoiseManager::Instance();
			noise.Emit(m_lastShot.Shooter, m_shotNoiseRadius);
			Engine::Manager::AudioManager::Instance().Play(m_shotSound, m_shotVolume);

			// 弾は画面中央（カメラの視線）をまっすぐ進む。
			Engine::Vector3 direction = m_camera->GetForward();
			if (direction.LengthSquared() <= DirectionEpsilon) {
				return;
			}
			direction.Normalize();
			Engine::Collision::RaycastHit hit;
			if (!Engine::Manager::ColliderManager::Instance().Raycast(
				m_camera->GetViewPosition(), direction, m_range, ShotQueryMask, hit)) {
				// 何にも当たらなければ着弾音は出ない。
				Engine::LogInfo("麻酔銃を撃ちました（何にも当たらない）。");
				return;
			}
			m_lastShot.Point = hit.Point;
			Engine::GameObject* hitOwner = hit.HitCollider ? hit.HitCollider->GetOwner() : nullptr;
			EnemyController* enemy = hitOwner ? hitOwner->GetComponent<EnemyController>() : nullptr;
			if (enemy) {
				// 当たったEnemyは眠る。起きると、撃った位置の方を向く。
				enemy->Sleep(m_sleepSeconds, m_lastShot.Shooter);
				m_lastShot.HitEnemy = true;
				m_lastShot.Enemy = enemy;
				Engine::LogInfo("麻酔銃が鬼に当たりました。");
			}
			else {
				// 外れた弾は、当たった位置で着弾音を出す。
				noise.Emit(hit.Point, m_impactNoiseRadius);
				m_lastShot.HitSurface = true;
				Engine::LogInfo("麻酔銃が外れました（着弾音）。");
			}
		}

		//----------------------------------------------------------------------------
		//! 構え中の照準と、残弾を描く。
		//! @detail GameUIから呼ばれる。止まっている・ImGuiが無い・画面の大きさが0の時は何もしない。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::DrawOverlay()
		{
			if (!IsActive() || !ImGui::GetCurrentContext()) {
				return;
			}
			ImGuiViewport* viewport = ImGui::GetMainViewport();
			ImDrawList* drawList = ImGui::GetBackgroundDrawList();
			if (!viewport || !drawList || viewport->Size.x <= 0.0f || viewport->Size.y <= 0.0f) {
				return;
			}
			const float scale = Utility::GetUiScale();

			// 構え中だけ、画面中央に十字の照準を出す。中央は少し空けて、狙う相手を隠さない。
			if (m_isAiming) {
				const ImVec2 center(
					viewport->Pos.x + viewport->Size.x * 0.5f,
					viewport->Pos.y + viewport->Size.y * 0.5f);
				const float gap = ReticleGap * scale;
				const float end = (ReticleGap + ReticleLength) * scale;
				const ImVec2 segments[4][2] = {
					{ ImVec2(center.x - end, center.y), ImVec2(center.x - gap, center.y) },
					{ ImVec2(center.x + gap, center.y), ImVec2(center.x + end, center.y) },
					{ ImVec2(center.x, center.y - end), ImVec2(center.x, center.y - gap) },
					{ ImVec2(center.x, center.y + gap), ImVec2(center.x, center.y + end) } };
				for (const auto& segment : segments) {
					drawList->AddLine(segment[0], segment[1], OutlineColor, ReticleOutlineThickness * scale);
				}
				for (const auto& segment : segments) {
					drawList->AddLine(segment[0], segment[1], ReticleColor, ReticleThickness * scale);
				}
			}

			DrawAmmo(*drawList, *viewport, scale);
		}

		//----------------------------------------------------------------------------
		//! 右下の残弾（大きな数字と、最大弾数ぶんの弾の印）を描く。
		//! @detail 後ろの帯と琥珀の線 → 数字 → 弾の印の順に描く。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::DrawAmmo(ImDrawList& drawList, const ImGuiViewport& viewport, float scale) const
		{
			// 数字はメニューの太字で出す（英数字は必ず持っている）。無ければ操作案内の字体。
			ImFont* font = Engine::GameUI::GetMenuFont();
			if (!font) {
				font = Engine::GameUI::GetInstructionFont();
			}
			if (!font) {
				font = ImGui::GetFont();
			}
			const float flash = AmmoFlashSeconds > 0.0f ? m_ammoFlashTimer / AmmoFlashSeconds : 0.0f;
			const std::string text = std::to_string(m_ammo);
			// 字の大きさは撃った直後だけ少し大きくし、右下を基準に広げる。印の位置は普段の大きさで決める。
			const float baseFontSize = font->FontSize * AmmoNumberScale * scale;
			const float fontSize = baseFontSize * (1.0f + AmmoNumberPop * flash * flash);
			const ImVec2 baseTextSize = font->CalcTextSizeA(baseFontSize, FLT_MAX, 0.0f, text.c_str());
			const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.c_str());
			const float right = viewport.Pos.x + viewport.Size.x - AmmoMargin * scale;
			const float bottom = viewport.Pos.y + viewport.Size.y - AmmoMargin * scale;
			const ImVec2 baseTextPosition(right - baseTextSize.x, bottom - baseTextSize.y);
			// 字の下端（基準線）。メイリオは字の枠の下に余白があるので、Ascent までを字の高さとみなす。
			const float baseline = baseTextPosition.y + font->Ascent * (baseFontSize / font->FontSize);
			const float capTop = baseline - AmmoBulletHeight * 1.25f * scale;

			// 弾の印の並びの左端。
			const float bulletWidth = AmmoBulletWidth * scale;
			const float bulletHeight = AmmoBulletHeight * scale;
			const float bulletGap = AmmoBulletGap * scale;
			const float bulletsRight = baseTextPosition.x - AmmoNumberGap * scale;
			const float bulletsLeft = bulletsRight - m_maxAmmo * bulletWidth - (std::max)(0, m_maxAmmo - 1) * bulletGap;

			// 後ろの帯（右から濃く）と、その下の琥珀の細い線（右から濃く）。
			const float padding = AmmoPanelPadding * scale;
			const float panelLeft = bulletsLeft - padding * 3.0f;
			const float panelRight = viewport.Pos.x + viewport.Size.x;
			const float panelTop = capTop - padding * 0.6f;
			const float panelBottom = baseline + padding * 0.7f;
			drawList.AddRectFilledMultiColor(ImVec2(panelLeft, panelTop), ImVec2(panelRight, panelBottom),
				AmmoPanelClear, AmmoPanelColor, AmmoPanelColor, AmmoPanelClear);
			drawList.AddRectFilledMultiColor(ImVec2(panelLeft + padding, panelBottom - 1.5f * scale), ImVec2(right, panelBottom),
				AmmoLineClear, AmmoLineColor, AmmoLineColor, AmmoLineClear);

			// 数字。黒い縁取りを付け、残りが少ないと琥珀、無いと赤。撃った直後は白く光る。
			ImU32 numberColor = AmmoColor;
			if (m_ammo <= 0) {
				numberColor = EmptyAmmoColor;
			}
			else if (static_cast<float>(m_ammo) <= static_cast<float>(m_maxAmmo) * AmmoLowRatio) {
				numberColor = LowAmmoColor;
			}
			const ImVec2 textPosition(right - textSize.x, bottom - textSize.y + (textSize.y - baseTextSize.y) * 0.5f);
			const ImVec2 outlineOffsets[] = {
				ImVec2(-1.5f, 0.0f), ImVec2(1.5f, 0.0f), ImVec2(0.0f, -1.5f), ImVec2(0.0f, 1.5f), ImVec2(0.0f, 2.5f) };
			for (const ImVec2& offset : outlineOffsets) {
				drawList.AddText(font, fontSize,
					ImVec2(textPosition.x + offset.x * scale, textPosition.y + offset.y * scale),
					OutlineColor, text.c_str());
			}
			drawList.AddText(font, fontSize, textPosition, numberColor, text.c_str());
			if (flash > 0.0f) {
				drawList.AddText(font, fontSize, textPosition, IM_COL32(255, 255, 255, static_cast<int>(200.0f * flash)), text.c_str());
			}

			// 弾の印。数字の左へ、右から順に、残っている弾（塗り）→ 撃った弾（枠だけ）の並びにする
			// （左ほど先に撃った弾）。
			// 先を丸くし、根元を真鍮色にして弾に見せる。印の下端は数字の基準線に合わせる。
			const float rounding = bulletWidth * 0.5f;
			float bulletRight = bulletsRight;
			for (int index = 0; index < m_maxAmmo; ++index) {
				const ImVec2 topLeft(bulletRight - bulletWidth, baseline - bulletHeight);
				const ImVec2 bottomRight(bulletRight, baseline);
				const bool isLoaded = index < m_ammo;
				const float outline = 1.0f * scale;
				// 縁取り（暗い背景でも明るい背景でも見えるように）。
				drawList.AddRectFilled(ImVec2(topLeft.x - outline, topLeft.y - outline), ImVec2(bottomRight.x + outline, bottomRight.y + outline),
					OutlineColor, rounding + outline, ImDrawFlags_RoundCornersTop);
				if (isLoaded) {
					const float caseTop = baseline - bulletHeight * AmmoBulletCaseRatio;
					drawList.AddRectFilled(topLeft, ImVec2(bottomRight.x, caseTop), BulletTipColor, rounding, ImDrawFlags_RoundCornersTop);
					drawList.AddRectFilled(ImVec2(topLeft.x, caseTop), bottomRight, BulletCaseColor);
					// 縁の細い線で、先と根元の境を見せる。
					drawList.AddLine(ImVec2(topLeft.x, caseTop), ImVec2(bottomRight.x, caseTop), OutlineColor, 1.0f * scale);
				}
				else {
					drawList.AddRect(topLeft, bottomRight, SpentBulletColor, rounding, ImDrawFlags_RoundCornersTop, 1.0f * scale);
					// 撃った直後の弾は、白く光ってから枠だけになる。
					if (index == m_ammo && flash > 0.0f) {
						drawList.AddRectFilled(topLeft, bottomRight, IM_COL32(255, 255, 255, static_cast<int>(230.0f * flash)),
							rounding, ImDrawFlags_RoundCornersTop);
					}
				}
				bulletRight -= bulletWidth + bulletGap;
			}
		}

		//----------------------------------------------------------------------------
		//! 弾数・射程・間隔・眠らせる秒数・物音の半径・発射音の大きさを、Playerの調整値としてvisitorへ渡す。
		//! @detail 値はPropertyScope::Kind（種類ごとの値）で渡す。変えた値はSetterで確かめてから入れる（発射音の大きさを除く）。
		//----------------------------------------------------------------------------
		void PlayerTranquilizer::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			int maxAmmo = m_maxAmmo;
			if (visitor.Int("maxAmmo", "弾数", maxAmmo, 0, 20)) {
				// 弾数を変えたら、残りの弾も同じ数へそろえる。
				SetMaxAmmo(maxAmmo);
			}
			using Engine::Reflection::ReflectFloat;
			ReflectFloat(visitor, "range", "射程", m_range, { 100.0f, 3000.0f, "%.0f" }, [this](float value) { SetRange(value); });
			ReflectFloat(visitor, "cooldownSeconds", "次に撃てるまでの秒数", m_cooldownSeconds, { 0.0f, 5.0f, "%.2f" }, [this](float value) { SetCooldownSeconds(value); });
			ReflectFloat(visitor, "sleepSeconds", "眠らせる秒数", m_sleepSeconds, { 1.0f, 120.0f, "%.0f" }, [this](float value) { SetSleepSeconds(value); });
			float shotRadius = m_shotNoiseRadius;
			float impactRadius = m_impactNoiseRadius;
			bool changed = visitor.Float("shotNoiseRadius", "発射音の半径", shotRadius, { 0.0f, 1000.0f, "%.0f" });
			changed |= visitor.Float("impactNoiseRadius", "着弾音の半径", impactRadius, { 0.0f, 1000.0f, "%.0f" });
			if (changed) {
				SetNoiseRadii(shotRadius, impactRadius);
			}
			visitor.Float("shotVolume", "発射音の大きさ", m_shotVolume, { 0.0f, 1.0f, "%.2f" });
		}
	} // namespace Component
} // namespace Game
