#include "CalloutManager.h"

#include <cmath>
#include <utility>

namespace Game {
	namespace Manager {
		void CalloutManager::BeginFrame(float deltaTime)
		{
			if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
				m_now += deltaTime;
			}
			m_arrived.clear();
			// 叫んだ順を保ったまま、届く時刻になった声を移す。
			std::size_t kept = 0;
			for (std::size_t i = 0; i < m_pending.size(); ++i) {
				if (m_pending[i].ArriveTime <= m_now) {
					m_arrived.push_back(m_pending[i]);
				}
				else {
					m_pending[kept++] = m_pending[i];
				}
			}
			m_pending.resize(kept);
		}

		void CalloutManager::Clear() noexcept
		{
			m_pending.clear();
			m_arrived.clear();
		}

		void CalloutManager::Emit(Callout callout, float delaySeconds)
		{
			if (!std::isfinite(callout.Radius) || callout.Radius <= 0.0f) {
				return;
			}
			callout.SentTime = m_now;
			callout.ArriveTime = m_now + (std::isfinite(delaySeconds) && delaySeconds > 0.0f ? delaySeconds : 0.0f);
			m_pending.push_back(callout);
			++m_emittedCount;
		}

		bool CalloutManager::Reaches(const Callout& callout, const Engine::Vector3& listenerPosition) noexcept
		{
			const float dx = listenerPosition.x - callout.SpeakerPosition.x;
			const float dz = listenerPosition.z - callout.SpeakerPosition.z;
			return dx * dx + dz * dz <= callout.Radius * callout.Radius;
		}
	} // namespace Manager
} // namespace Game
