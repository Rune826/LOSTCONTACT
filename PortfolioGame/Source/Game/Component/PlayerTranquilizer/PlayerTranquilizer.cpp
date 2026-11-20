#include "PlayerTranquilizer.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "../EnemyController/EnemyController.h"
#include "../PlayerCamera/PlayerCamera.h"
#include "../PlayerController/PlayerController.h"
#include "../../Manager/NoiseManager/NoiseManager.h"
#include "../../Utility/ScreenProjection.h"
#include "../../../Engine/Collision/CollisionTypes.h"
#include "../../../Engine/Component/Collider/Collider.h"
#include "../../../Engine/Component/Collider/LayerMask.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/AudioManager/AudioManager.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/DebugUI.h"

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
			constexpr float AmmoMargin = 24.0f;
			constexpr ImU32 AmmoColor = IM_COL32(255, 255, 255, 240);
			constexpr ImU32 EmptyAmmoColor = IM_COL32(255, 120, 110, 240);
			constexpr const char* AmmoLabel = "麻酔銃 ";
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
			// 製品表示へ登録し、Debug Windowとは独立した描画順で呼び出してもらう。
			m_overlayFunctionId = Engine::DebugUI::RegisterOverlayFunction(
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
			Engine::DebugUI::UnregisterOverlayFunction(m_overlayFunctionId);
			m_overlayFunctionId = Engine::InvalidDebugFunctionId;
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

			// 右下に残りの弾数を出す。弾が無くなったら赤くする。
			ImFont* font = Engine::DebugUI::GetOverlayInstructionFont();
			if (!font) {
				font = ImGui::GetFont();
			}
			const std::string text = AmmoLabel + std::to_string(m_ammo);
			const float fontSize = font->FontSize * scale;
			const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.c_str());
			const ImVec2 position(
				viewport->Pos.x + viewport->Size.x - AmmoMargin * scale - textSize.x,
				viewport->Pos.y + viewport->Size.y - AmmoMargin * scale - textSize.y);
			const ImVec2 outlineOffsets[] = {
				ImVec2(-1.5f, 0.0f), ImVec2(1.5f, 0.0f), ImVec2(0.0f, -1.5f), ImVec2(0.0f, 1.5f) };
			for (const ImVec2& offset : outlineOffsets) {
				drawList->AddText(font, fontSize,
					ImVec2(position.x + offset.x * scale, position.y + offset.y * scale),
					OutlineColor, text.c_str());
			}
			drawList->AddText(font, fontSize, position, m_ammo > 0 ? AmmoColor : EmptyAmmoColor, text.c_str());
		}

		void PlayerTranquilizer::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			int maxAmmo = m_maxAmmo;
			if (visitor.Int("maxAmmo", "弾数", maxAmmo, 0, 20)) {
				// 弾数を変えたら、残りの弾も同じ数へそろえる。
				SetMaxAmmo(maxAmmo);
			}
			using Engine::Editor::ReflectFloat;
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
