//! @file PlayerDamageScreen.cpp
//! @brief PlayerDamageScreenコンポーネントの実装

#include "PlayerDamageScreen.h"

#include <algorithm>
#include <cmath>
#include <system_error>
#include <utility>

#include "../PlayerHealth/PlayerHealth.h"
#include "../../../Engine/Component/CameraController/CameraController.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/AudioManager/AudioManager.h"
#include "../../../Engine/Manager/TextureManager/TextureManager.h"
#include "../../../Engine/Renderer/Renderer.h"
#include "../../../Engine/Renderer/PostProcessRenderer/PostProcessRenderer.h"
#include "../../../Engine/Resource/Texture/TextureResource.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Component {
		namespace {
			//! 撃たれた瞬間の赤い光の強さの下限（小さなダメージでも見えるように）。
			constexpr float FlashBase = 0.35f;
			//! 体力の最大に対するダメージの割合に掛けて、赤い光の強さへ足す倍率。
			constexpr float FlashPerDamageRatio = 2.5f;
			//! 鼓動を出し始める、縁の広がり。これより小さい間（少し減っただけ）は脈打たせない。
			constexpr float PulseStartDamage = 0.25f;
			//! 撃たれた音の大きさの下限（小さなダメージでも聞こえるように）。
			constexpr float HitVolumeFloor = 0.5f;
			//! 体力の最大に対するダメージの割合。これ以上（3割）のダメージで、決めた大きさになる。
			constexpr float HitVolumeFullRatio = 0.3f;
			//! 向きの長さの2乗がこれ以下なら、向きが決まらないとみなす。
			constexpr float DirectionEpsilon = 1.0e-6f;

			//----------------------------------------------------------------------------
			//! 画像のファイルがあるかを調べる。
			//! @detail 素材がまだ置かれていない時に、読み込みの失敗を騒がないよう、先にファイルがあるかを見る
			//! （変換後の `.dds` だけがある配布版も含む）。
			//! @param [in] path 画像の場所
			//! @retval true  pathか、pathに `.dds` を付けたファイルがある
			//! @retval false どちらも無い
			//----------------------------------------------------------------------------
			bool HasTextureFile(const std::filesystem::path& path)
			{
				std::error_code error;
				if (std::filesystem::exists(path, error)) {
					return true;
				}
				std::filesystem::path converted = path;
				converted += ".dds";
				return std::filesystem::exists(converted, error);
			}
		}

		//----------------------------------------------------------------------------
		//! 体力・カメラと、血しぶきの画像・撃たれた時の音の場所を受け取って作る。
		//----------------------------------------------------------------------------
		PlayerDamageScreen::PlayerDamageScreen(
			const PlayerHealth* health,
			const Engine::Component::CameraController* camera,
			std::filesystem::path overlayPath,
			std::filesystem::path hitSoundPath) noexcept
			: m_health(health),
			m_camera(camera),
			m_overlayPath(std::move(overlayPath)),
			m_hitSoundPath(std::move(hitSoundPath))
		{
		}

		//----------------------------------------------------------------------------
		//! 血しぶきの画像と撃たれた時の音を読み、画面の効果を何も出していない状態から始める。
		//! @detail PlayerHealthかTransformが無ければ、エラーを出してこのコンポーネントを止める。
		//! 始める前に受けたダメージは、もう出した扱いにする。
		//----------------------------------------------------------------------------
		void PlayerDamageScreen::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_transform = owner ? owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (!m_health || !m_transform) {
				Engine::LogError("PlayerDamageScreenにはPlayerHealthとTransformが必要です。");
				SetActive(false);
				return;
			}
			// 血しぶきの画像。無ければ、シェーダーの赤みだけで出す。
			if (!m_overlayPath.empty() && HasTextureFile(m_overlayPath)) {
				m_overlay = Engine::Manager::TextureManager::Instance().Load(m_overlayPath);
				if (!m_overlay) {
					Engine::LogError("血しぶきの画像を読み込めませんでした: " + Engine::Manager::TextureManager::Instance().GetLastError());
				}
			}
			else {
				Engine::LogInfo("血しぶきの画像がまだ無いので、画面の赤みだけで体力を示します。");
			}
			Engine::PostProcessRenderer::SetScreenEffectTexture(m_overlay ? m_overlay->GetShaderResourceView() : nullptr);
			// 撃たれた時の音。無ければ鳴らさない。
			std::error_code error;
			if (!m_hitSoundPath.empty() && std::filesystem::exists(m_hitSoundPath, error)) {
				m_hitSound = Engine::Manager::AudioManager::Instance().Load(m_hitSoundPath);
			}
			m_seenDamageCount = m_health->GetLastDamage().Count;
			m_damage = 0.0f;
			m_flash = 0.0f;
			m_fade = 0.0f;
			m_directionStrength = 0.0f;
			m_pulsePhase = 0.0f;
			Engine::PostProcessRenderer::ClearScreenEffect();
		}

		//----------------------------------------------------------------------------
		//! 体力の割合ratioの時に、縁の血と赤みが向かう広がりを返す。
		//! @detail 出し始める割合で0、体力0で1になるよう直線に補間する。ratioが有限でない時は0。
		//----------------------------------------------------------------------------
		float PlayerDamageScreen::ComputeDamageTarget(float ratio) const noexcept
		{
			if (!std::isfinite(ratio) || m_startRatio <= 0.0f) {
				return 0.0f;
			}
			return std::clamp((m_startRatio - ratio) / m_startRatio, 0.0f, 1.0f);
		}

		//----------------------------------------------------------------------------
		//! 体力と直前のダメージから、縁の広がり・赤い光・撃たれた向き・鼓動・暗い赤への沈みを決め、画面へ渡す。
		//! @detail 新しく撃たれていれば、撃たれた時の音も鳴らす。
		//----------------------------------------------------------------------------
		void PlayerDamageScreen::LateUpdate(float deltaTime)
		{
			if (!m_health || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			// 縁の広がりは、体力の変化を少し遅れて追う（撃たれた瞬間にぱっと変わらず、じわっと広がる）。
			const float target = ComputeDamageTarget(GetShownRatio());
			m_damage += (target - m_damage) * (1.0f - std::exp(-deltaTime / (std::max)(m_smoothSeconds, 0.001f)));
			if (std::abs(target - m_damage) < 0.0005f) {
				m_damage = target;
			}

			// 新しく撃たれていれば、赤く光らせて、撃たれた向きを覚える。
			const PlayerHealth::Damage& damage = m_health->GetLastDamage();
			// クリアした後（StageFlowが体力を満タン・無敵にする）は、結果の画面に赤い光を残さない。
			// クリアと同じフレームに届いた弾は、光らせず、音も鳴らさない。
			// 残っていた光と向きは、縁の広がりと同じ速さで消す。
			const bool isCleared = m_health->IsInvulnerable();
			if (isCleared) {
				m_seenDamageCount = damage.Count;
			}
			const float flashSeconds = isCleared ? (std::min)(m_flashSeconds, m_smoothSeconds) : m_flashSeconds;
			const float directionSeconds = isCleared ? (std::min)(m_directionSeconds, m_smoothSeconds) : m_directionSeconds;
			if (damage.Count != m_seenDamageCount) {
				m_seenDamageCount = damage.Count;
				const float damageRatio = m_health->GetMaxHealth() > 0.0f ? damage.Amount / m_health->GetMaxHealth() : 0.0f;
				m_flash = (std::max)(m_flash, std::clamp(FlashBase + damageRatio * FlashPerDamageRatio, 0.0f, 1.0f) * m_flashStrength);
				// 撃った相手の向きを、カメラから見た画面の向きへ直す。
				// 右にいれば右の端、前にいれば上の端、後ろなら下の端。
				if (m_camera && m_transform) {
					Engine::Vector3 toSource = damage.Source - m_transform->GetPosition();
					toSource.y = 0.0f;
					Engine::Vector3 forward = m_camera->GetForward();
					forward.y = 0.0f;
					if (toSource.LengthSquared() > DirectionEpsilon && forward.LengthSquared() > DirectionEpsilon) {
						toSource.Normalize();
						forward.Normalize();
						const Engine::Vector3 right(forward.z, 0.0f, -forward.x);
						m_directionX = toSource.Dot(right);
						m_directionY = -toSource.Dot(forward);
						m_directionStrength = 1.0f;
					}
				}
				++m_hitSoundCount;
				const float volume = m_hitVolume * std::clamp(
					HitVolumeFloor + (1.0f - HitVolumeFloor) * damageRatio / HitVolumeFullRatio, HitVolumeFloor, 1.0f);
				Engine::Manager::AudioManager::Instance().Play(m_hitSound, volume);
			}
			else {
				m_flash = (std::max)(0.0f, m_flash - deltaTime / (std::max)(flashSeconds, 0.001f));
				m_directionStrength = (std::max)(0.0f, m_directionStrength - deltaTime / (std::max)(directionSeconds, 0.001f));
			}

			// 鼓動。体力が減るほど速く・強くなる。1拍は「ドッ・クン」の2つの山にする。
			float pulse = 0.0f;
			if (m_damage > PulseStartDamage && !m_health->IsDown()) {
				const float urgency = (m_damage - PulseStartDamage) / (1.0f - PulseStartDamage);
				m_pulsePhase += deltaTime * m_pulseSpeed * (0.5f + 0.5f * urgency);
				m_pulsePhase -= std::floor(m_pulsePhase);
				const auto beat = [](float phase, float center, float width) {
					const float distance = (phase - center) / width;
					return std::exp(-distance * distance);
				};
				pulse = m_pulseStrength * urgency * (std::min)(1.0f, beat(m_pulsePhase, 0.12f, 0.06f) + 0.6f * beat(m_pulsePhase, 0.34f, 0.07f));
			}
			else {
				m_pulsePhase = 0.0f;
			}

			// 倒れた後は、暗い赤へ沈める。遊べる状態へ戻ったら（自己検証が決着を取り消した時）、すぐ戻す。
			if (m_health->IsDown()) {
				m_fade = (std::min)(1.0f, m_fade + deltaTime / (std::max)(m_deathSeconds, 0.001f));
			}
			else {
				m_fade = 0.0f;
			}

			ApplyEffect(pulse);
		}

		//----------------------------------------------------------------------------
		//! 画面に出す元にする体力の割合を返す。
		//! @detail 実際の体力の割合と確認用の割合の、小さい方を使う。PlayerHealthが無ければ確認用の割合だけを見る。
		//----------------------------------------------------------------------------
		float PlayerDamageScreen::GetShownRatio() const noexcept
		{
			const float ratio = m_health ? m_health->GetRatio() : 1.0f;
			return (std::min)(ratio, std::clamp(m_previewRatio, 0.0f, 1.0f));
		}

		//----------------------------------------------------------------------------
		//! エディタが値を変えた時に、時間を進めずに今の値で画面を作り直す。
		//! @detail ゲームを止めている間も、変えた結果がすぐ見える。鼓動は0として渡す。
		//----------------------------------------------------------------------------
		void PlayerDamageScreen::OnEditorValuesChanged()
		{
			if (!m_health) {
				return;
			}
			// ゲームを止めている間は、広がりを追わせる時間が進まないので、向かう先の値へすぐ合わせて出す。
			m_damage = ComputeDamageTarget(GetShownRatio());
			ApplyEffect(0.0f);
		}

		//----------------------------------------------------------------------------
		//! 今の値を、画面の効果としてPostProcessRendererへ渡す。
		//! @detail 血しぶきの画像が無い時は、画像の濃さを0にして渡す。
		//----------------------------------------------------------------------------
		void PlayerDamageScreen::ApplyEffect(float pulse) const noexcept
		{
			Engine::ScreenEffect effect;
			effect.Damage = m_damage;
			effect.Flash = m_flash;
			effect.Desaturation = m_desaturation;
			effect.Pulse = pulse;
			effect.Fade = m_fade;
			effect.EdgeWidth = m_edgeWidth;
			effect.EdgeStrength = m_edgeStrength;
			effect.EdgeReach = m_edgeReach;
			effect.Tint = m_redTint;
			effect.OverlayWeight = m_overlay ? m_overlayWeight : 0.0f;
			effect.OverlaySpread = m_overlaySpread;
			effect.DirectionStrength = m_directionStrength;
			effect.DirectionX = m_directionX;
			effect.DirectionY = m_directionY;
			Engine::PostProcessRenderer::SetScreenEffect(effect);
		}

		//----------------------------------------------------------------------------
		//! 画面の効果と血しぶきの画像を外し、画像・音・参照を手放す。
		//----------------------------------------------------------------------------
		void PlayerDamageScreen::Uninit()
		{
			// リトライやSceneの切り替えの後に、赤い画面を残さない。
			Engine::PostProcessRenderer::ClearScreenEffect();
			Engine::PostProcessRenderer::SetScreenEffectTexture(nullptr);
			m_overlay.reset();
			m_hitSound.reset();
			m_health = nullptr;
			m_camera = nullptr;
			m_transform = nullptr;
			m_damage = 0.0f;
			m_flash = 0.0f;
			m_fade = 0.0f;
		}

		//----------------------------------------------------------------------------
		//! 出し方の値を、Playerの調整値としてvisitorへ渡す。
		//! @detail 値はPropertyScope::Kind（種類ごとの値）で渡す。確認用の体力の割合も、保存しない値として渡す。
		//----------------------------------------------------------------------------
		void PlayerDamageScreen::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			visitor.Float("startRatio", "画面に出し始める体力の割合", m_startRatio, { 0.1f, 1.0f, "%.2f" });
			visitor.Float("smoothSeconds", "縁の広がりが体力を追う秒数", m_smoothSeconds, { 0.01f, 2.0f, "%.2f" });
			visitor.Float("flashSeconds", "撃たれた瞬間の光が消える秒数", m_flashSeconds, { 0.05f, 2.0f, "%.2f" });
			visitor.Float("flashStrength", "撃たれた瞬間の光の強さ", m_flashStrength, { 0.0f, 1.0f, "%.2f" });
			visitor.Float("directionSeconds", "撃たれた向きの濃さが消える秒数", m_directionSeconds, { 0.05f, 5.0f, "%.2f" });
			visitor.Float("desaturation", "色あせの度合い", m_desaturation, { 0.0f, 1.0f, "%.2f" });
			visitor.Float("edgeWidth", "縁の赤みをぼかす幅", m_edgeWidth, { 0.05f, 2.0f, "%.2f" });
			visitor.Float("edgeStrength", "縁の赤みの濃さ", m_edgeStrength, { 0.0f, 1.0f, "%.2f" });
			visitor.Float("edgeReach", "縁の赤みが中央へ寄る度合い", m_edgeReach, { 0.0f, 1.0f, "%.2f" });
			visitor.Float("redTint", "画面全体を赤くする度合い", m_redTint, { 0.0f, 1.0f, "%.2f" });
			visitor.Float("pulseSpeed", "鼓動の速さ（1秒あたりの回数）", m_pulseSpeed, { 0.0f, 4.0f, "%.2f" });
			visitor.Float("pulseStrength", "鼓動の強さ", m_pulseStrength, { 0.0f, 1.0f, "%.2f" });
			visitor.Float("overlayWeight", "血しぶきの濃さ", m_overlayWeight, { 0.0f, 1.0f, "%.2f" });
			visitor.Float("overlaySpread", "血しぶきの広がり（体力が尽きた時にどこまで出すか）", m_overlaySpread, { 0.0f, 1.0f, "%.2f" });
			visitor.Float("deathSeconds", "倒れてから暗い赤へ沈む秒数", m_deathSeconds, { 0.1f, 5.0f, "%.2f" });
			visitor.Float("hitVolume", "撃たれた音の大きさ", m_hitVolume, { 0.0f, 1.0f, "%.2f" });
			// 保存しない、確認用の値。下げると、その体力の時の画面になる（調整値を変えながら、出方を見る）。
			// 確かめ終えたら1へ戻す。
			visitor.PreviewFloat("確認用：体力の割合（保存しない）", m_previewRatio, { 0.0f, 1.0f, "%.2f" });
		}
	} // namespace Component
} // namespace Game
