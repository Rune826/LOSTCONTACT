#include "PlayerTranquilizer.h"

#include <algorithm>
#include <cmath>
#include <string>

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
			constexpr float DirectionEpsilon = 1.0e-6f;
			// 弾が当たる相手。壁・柱・隠れ場所・床と、鬼の体。主人公の体は含めない。
			constexpr Engine::LayerMask ShotQueryMask =
				Engine::LayerMask::FromLayers({
					Engine::CollisionLayer::Wall,
					Engine::CollisionLayer::Ground,
					Engine::CollisionLayer::Enemy });

			// 照準と残弾の表示（画面高720pxでの大きさ）。
			constexpr float ReticleGap = 4.0f;
			constexpr float ReticleLength = 9.0f;
			constexpr float ReticleThickness = 2.0f;
			constexpr float ReticleOutlineThickness = 4.0f;
			constexpr ImU32 ReticleColor = IM_COL32(255, 255, 255, 235);
			constexpr ImU32 OutlineColor = IM_COL32(0, 0, 0, 200);
			// 残弾は、右下に大きな数字と、その左に最大弾数ぶんの縦長の弾の印を並べる（企画書「画面表示（HUD）」）。
			// 残っている弾は塗り、撃った分は暗い枠だけにする。弾が無くなったら数字を赤くする。
			constexpr float AmmoMargin = 24.0f;
			constexpr float AmmoNumberScale = 1.3f;		// メニューの太字（36px）に掛ける大きさ
			constexpr float AmmoBulletWidth = 5.0f;
			constexpr float AmmoBulletHeight = 17.0f;
			constexpr float AmmoBulletGap = 3.0f;
			constexpr float AmmoBulletRounding = 1.0f;
			constexpr float AmmoNumberGap = 8.0f;		// 弾の印と数字の間
			constexpr ImU32 AmmoColor = IM_COL32(240, 238, 230, 240);
			constexpr ImU32 EmptyAmmoColor = IM_COL32(255, 120, 110, 240);
			constexpr ImU32 SpentBulletColor = IM_COL32(240, 238, 230, 90);
		}

		PlayerTranquilizer::PlayerTranquilizer(PlayerController* controller, PlayerCamera* camera) noexcept
			: m_controller(controller),
			m_camera(camera)
		{
		}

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
			std::error_code soundError;
			if (!m_shotSoundPath.empty() && std::filesystem::exists(m_shotSoundPath, soundError)) {
				m_shotSound = Engine::Manager::AudioManager::Instance().Load(m_shotSoundPath);
			}
			// ゲームUIへ登録し、毎フレーム描いてもらう。
			m_uiFunctionId = Engine::GameUI::Register(
				[this]() {
					DrawOverlay();
				});
		}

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
			const bool wantsFire = m_isFireRequested ||
				(!m_hasScriptedAim && isMouseLocked &&
					input.IsMouseTriggered(Engine::Manager::InputManager::MouseButton::LEFT));
			m_isFireRequested = false;
			if (wantsFire && m_isAiming && m_cooldownTimer <= 0.0f && m_ammo > 0) {
				Fire();
			}
		}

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

		void PlayerTranquilizer::SetMaxAmmo(int ammo) noexcept
		{
			if (ammo >= 0) {
				m_maxAmmo = ammo;
				m_ammo = ammo;
			}
		}

		void PlayerTranquilizer::SetAmmo(int ammo) noexcept
		{
			m_ammo = std::clamp(ammo, 0, m_maxAmmo);
		}

		void PlayerTranquilizer::SetRange(float range) noexcept
		{
			if (std::isfinite(range) && range > 0.0f) {
				m_range = range;
			}
		}

		void PlayerTranquilizer::SetCooldownSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds >= 0.0f) {
				m_cooldownSeconds = seconds;
			}
		}

		void PlayerTranquilizer::SetSleepSeconds(float seconds) noexcept
		{
			if (std::isfinite(seconds) && seconds > 0.0f) {
				m_sleepSeconds = seconds;
			}
		}

		void PlayerTranquilizer::SetNoiseRadii(float shotRadius, float impactRadius) noexcept
		{
			if (std::isfinite(shotRadius) && shotRadius >= 0.0f &&
				std::isfinite(impactRadius) && impactRadius >= 0.0f) {
				m_shotNoiseRadius = shotRadius;
				m_impactNoiseRadius = impactRadius;
			}
		}

		void PlayerTranquilizer::SetScriptedAim(bool aiming) noexcept
		{
			m_hasScriptedAim = true;
			m_scriptedAim = aiming;
		}

		void PlayerTranquilizer::ClearScriptedAim() noexcept
		{
			m_hasScriptedAim = false;
			m_scriptedAim = false;
			m_isFireRequested = false;
		}

		void PlayerTranquilizer::Fire()
		{
			--m_ammo;
			++m_shotCount;
			m_cooldownTimer = m_cooldownSeconds;
			m_lastShot = {};
			m_lastShot.Shooter = m_transform->GetPosition();

			// 発射音は、撃った主人公の足元から広がる。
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
				// 当たった鬼は眠る。起きると、撃った位置の方を向く。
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
			const std::string text = std::to_string(m_ammo);
			const float fontSize = font->FontSize * AmmoNumberScale * scale;
			const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.c_str());
			const float right = viewport.Pos.x + viewport.Size.x - AmmoMargin * scale;
			const float bottom = viewport.Pos.y + viewport.Size.y - AmmoMargin * scale;
			const ImVec2 textPosition(right - textSize.x, bottom - textSize.y);
			const ImVec2 outlineOffsets[] = {
				ImVec2(-1.5f, 0.0f), ImVec2(1.5f, 0.0f), ImVec2(0.0f, -1.5f), ImVec2(0.0f, 1.5f) };
			for (const ImVec2& offset : outlineOffsets) {
				drawList.AddText(font, fontSize,
					ImVec2(textPosition.x + offset.x * scale, textPosition.y + offset.y * scale),
					OutlineColor, text.c_str());
			}
			drawList.AddText(font, fontSize, textPosition, m_ammo > 0 ? AmmoColor : EmptyAmmoColor, text.c_str());

			// 弾の印。数字の左へ、右から順に、残っている弾（塗り）→ 撃った弾（枠だけ）の並びにする（左ほど先に撃った弾）。
			// 印の下端は、数字の字の下端（基準線の少し上）に合わせる。
			const float bulletWidth = AmmoBulletWidth * scale;
			const float bulletHeight = AmmoBulletHeight * scale;
			const float bulletGap = AmmoBulletGap * scale;
			const float rounding = AmmoBulletRounding * scale;
			const float bulletBottom = textPosition.y + font->Ascent * (fontSize / font->FontSize);
			float bulletRight = textPosition.x - AmmoNumberGap * scale;
			for (int index = 0; index < m_maxAmmo; ++index) {
				const ImVec2 topLeft(bulletRight - bulletWidth, bulletBottom - bulletHeight);
				const ImVec2 bottomRight(bulletRight, bulletBottom);
				const bool isLoaded = index < m_ammo;
				// 縁取り（暗い背景でも明るい背景でも見えるように）。
				drawList.AddRect(ImVec2(topLeft.x - 1.0f * scale, topLeft.y - 1.0f * scale), ImVec2(bottomRight.x + 1.0f * scale, bottomRight.y + 1.0f * scale),
					OutlineColor, rounding, 0, 2.0f * scale);
				if (isLoaded) {
					drawList.AddRectFilled(topLeft, bottomRight, AmmoColor, rounding);
				}
				else {
					drawList.AddRect(topLeft, bottomRight, SpentBulletColor, rounding, 0, 1.0f * scale);
				}
				bulletRight -= bulletWidth + bulletGap;
			}
		}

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
