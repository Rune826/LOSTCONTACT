//! @file CharacterPreview.cpp
//! @brief CharacterPreviewコンポーネントの実装

#include "CharacterPreview.h"

#include <cmath>
#include <cwchar>
#include <utility>

#include <Windows.h>

#include "../../../Engine/Component/Animator/Animator.h"
#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Resource/Animation/AnimationClipResource.h"
#include "../../../Engine/Utility/CommonTypes.h"
#include "../../../Engine/Utility/LaunchOptions/LaunchOptions.h"

namespace Game {
	namespace Component {
		namespace {
			//! この確認を始める起動引数。
			constexpr const wchar_t* PreviewArgument = L"--charpreview";
			//! クリップを切り替える時に混ぜる秒数。
			//! @detail 切り替えが見て分かるよう、ゲーム本番（約0.1秒）より長くしてある。
			constexpr float PreviewFadeSeconds = 0.3f;
			//! 上半身のレイヤーの重みが0→1→0と往復する周期（秒）。
			constexpr float UpperWeightCycleSeconds = 4.0f;
			//! その場で回す速さ（1秒あたりのラジアン。1周に約12秒）。
			constexpr float TurnSpeed = Engine::PI / 6.0f;
		}

		//----------------------------------------------------------------------------
		//! 起動引数に `--charpreview` があるかを返す。
		//----------------------------------------------------------------------------
		bool CharacterPreview::IsRequested() noexcept
		{
			return Engine::LaunchOptions::Has(PreviewArgument);
		}

		//----------------------------------------------------------------------------
		//! 再生するAnimatorとクリップを受け取って作る。
		//----------------------------------------------------------------------------
		CharacterPreview::CharacterPreview(
			Engine::Component::Animator* animator,
			std::vector<std::shared_ptr<Engine::Resource::AnimationClipResource>> clips,
			float secondsPerClip,
			int upperLayer,
			std::shared_ptr<Engine::Resource::AnimationClipResource> upperClip) noexcept
			: m_animator(animator)
			, m_clips(std::move(clips))
			, m_upperClip(std::move(upperClip))
			, m_secondsPerClip(secondsPerClip)
			, m_upperLayer(upperLayer)
		{
		}

		//----------------------------------------------------------------------------
		//! 回し始めの向きを覚え、最初のクリップと上半身のクリップの再生を始める。
		//! @detail Animatorが無ければ何もしない。
		//----------------------------------------------------------------------------
		void CharacterPreview::Init()
		{
			if (!m_animator) {
				return;
			}
			m_transform = m_owner ? m_owner->GetComponent<Engine::Component::Transform>() : nullptr;
			if (m_transform) {
				m_startYaw = m_transform->GetEulerAngles().y;
			}
			PlayCurrent();
			if (m_upperLayer >= 0 && m_upperClip) {
				m_animator->Play(m_upperClip, {}, m_upperLayer);
			}
			// 最初のフレームからクリップの姿勢で描く（1フレームだけバインド姿勢が見えないように）。
			m_animator->Evaluate();
		}

		//----------------------------------------------------------------------------
		//! その場で回し、決めた秒数ごとに次のクリップへ切り替え、上半身のレイヤーの重みを往復させる。
		//! @detail クリップが1つだけの時は切り替えない。
		//----------------------------------------------------------------------------
		void CharacterPreview::Update(float deltaTime)
		{
			if (!m_animator || m_clips.empty()) {
				return;
			}

			m_time += deltaTime;
			if (m_transform) {
				m_transform->SetEulerAngles(0.0f, m_startYaw + m_time * TurnSpeed, 0.0f);
			}

			m_elapsed += deltaTime;
			if (m_elapsed >= m_secondsPerClip && m_clips.size() > 1) {
				m_elapsed = 0.0f;
				m_index = (m_index + 1) % m_clips.size();
				PlayCurrent();
			}

			if (m_upperLayer >= 0 && m_upperClip) {
				// 0〜1を滑らかに往復させる。
				const float weight = 0.5f - 0.5f * std::cos(m_time / UpperWeightCycleSeconds * 2.0f * Engine::PI);
				m_animator->SetLayerWeight(m_upperLayer, weight);
			}
		}

		//----------------------------------------------------------------------------
		//! 今のクリップ（m_index番目）を、切り替えの混ぜ合わせ付きで再生する。
		//! @detail クリップが無い・今のクリップがnullptrの時は何もしない。
		//----------------------------------------------------------------------------
		void CharacterPreview::PlayCurrent()
		{
			if (m_clips.empty() || !m_clips[m_index]) {
				return;
			}
			Engine::Component::Animator::PlayOptions options;
			options.FadeSeconds = PreviewFadeSeconds;
			m_animator->Play(m_clips[m_index], options);
		}
	} // namespace Component
} // namespace Game
