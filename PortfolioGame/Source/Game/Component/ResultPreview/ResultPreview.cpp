//! @file ResultPreview.cpp
//! @brief ResultPreviewコンポーネントの実装

#include "ResultPreview.h"

#include <optional>
#include <string>

#include "../../../Engine/Component/Transform/Transform.h"
#include "../../../Engine/Utility/LaunchOptions/LaunchOptions.h"
#include "../PlayerHealth/PlayerHealth.h"

namespace Game {
	namespace Component {
		namespace {
			//! この確認を始める起動引数の前半（後ろに起こし方が続く）。
			constexpr const wchar_t* PreviewPrefix = L"--resultpreview=";
			//! Sceneの暗転が明けて、画面が見えてから決着を起こすまでの秒数。
			constexpr float TriggerDelaySeconds = 1.0f;

			//! 起動してから決着を起こしたか（RETRYでSceneを作り直しても、もう起こさない）。
			bool s_hasTriggered = false;

			//----------------------------------------------------------------------------
			//! 起動引数 `--resultpreview=` の値を、起こし方として読む。
			//! @return down・clearなら起こし方、それ以外は空
			//----------------------------------------------------------------------------
			std::optional<ResultPreview::Mode> ReadMode()
			{
				const std::optional<std::wstring> value = Engine::LaunchOptions::GetValue(PreviewPrefix);
				if (!value) {
					return std::nullopt;
				}
				if (*value == L"down") {
					return ResultPreview::Mode::Down;
				}
				if (*value == L"clear") {
					return ResultPreview::Mode::Clear;
				}
				return std::nullopt;
			}
		}

		//----------------------------------------------------------------------------
		//! 起動引数に `--resultpreview=` があり、まだ決着を起こしていないかを返す。
		//! @detail 起動引数を読む時に例外が出たら、頼まれていない扱いにする。
		//----------------------------------------------------------------------------
		bool ResultPreview::IsRequested() noexcept
		{
			if (s_hasTriggered) {
				return false;
			}
			try {
				return ReadMode().has_value();
			}
			catch (...) {
				return false;
			}
		}

		//----------------------------------------------------------------------------
		//! 起動引数で頼まれた起こし方を返す。IsRequested() がtrueの時だけ使う。
		//! @detail 値が読めない時と、例外が出た時はMode::Downを返す。
		//----------------------------------------------------------------------------
		ResultPreview::Mode ResultPreview::GetRequestedMode() noexcept
		{
			try {
				return ReadMode().value_or(Mode::Down);
			}
			catch (...) {
				return Mode::Down;
			}
		}

		//----------------------------------------------------------------------------
		//! 起こし方と、Playerの体力・位置・目標地点を受け取って作る。
		//----------------------------------------------------------------------------
		ResultPreview::ResultPreview(Mode mode, PlayerHealth* health, Engine::Component::Transform* player,
			const Engine::Vector3& goalPosition) noexcept
			: m_mode(mode)
			, m_health(health)
			, m_player(player)
			, m_goalPosition(goalPosition)
		{
		}

		//----------------------------------------------------------------------------
		//! 始まってから決めた秒数が経ったら、1回だけ決着を起こす。
		//! @detail 起こした事は、Sceneを作り直しても消えない所（s_hasTriggered）にも残す。
		//----------------------------------------------------------------------------
		void ResultPreview::Update(float deltaTime)
		{
			if (m_isTriggered) {
				return;
			}
			m_elapsedSeconds += deltaTime;
			if (m_elapsedSeconds < TriggerDelaySeconds) {
				return;
			}
			m_isTriggered = true;
			s_hasTriggered = true;
			// 倒れる時は、撃たれた時と同じく傷を負わせて体力を尽きさせる（StageFlowが次のLateUpdateで倒れた決着にする）。
			// SetHealth(0) だと回復の待ちも0になり、決着の前に回復し始める。
			if (m_mode == Mode::Down) {
				if (m_health) {
					const Engine::Vector3 source = m_player ? m_player->GetPosition() : Engine::Vector3::Zero;
					m_health->ApplyDamage(m_health->GetMaxHealth() * 2.0f, source);
				}
				return;
			}
			// クリアの時はPlayerを目標地点の真上へ置く（高さは今のまま。StageFlowが触れたと見てクリアにする）。
			if (m_player) {
				const Engine::Vector3 current = m_player->GetPosition();
				m_player->SetPosition(Engine::Vector3(m_goalPosition.x, current.y, m_goalPosition.z));
			}
		}
	} // namespace Component
} // namespace Game
