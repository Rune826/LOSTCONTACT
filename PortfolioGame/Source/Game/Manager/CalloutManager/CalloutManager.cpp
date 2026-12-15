//! @file CalloutManager.cpp
//! @brief CalloutManagerの実装

#include "CalloutManager.h"

#include <cmath>
#include <utility>

namespace Game {
	namespace Manager {
		//----------------------------------------------------------------------------
		//! フレームの最初に呼ぶ。時刻を進め、届く時刻になった声を「今届いている声」へ移す。
		//! @detail 前のフレームに届いた声は捨てる。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 届く途中の声と届いた声をすべて捨てる（時刻はそのまま）。
		//! @detail Sceneの開始・終了時と、自己検証の項目の始めに呼ぶ。
		//----------------------------------------------------------------------------
		void CalloutManager::Clear() noexcept
		{
			m_pending.clear();
			m_arrived.clear();
		}

		//----------------------------------------------------------------------------
		//! 叫ぶ。delaySecondsの後に届く。
		//! @detail SentTime・ArriveTimeはここで決める。半径が0以下か有限でなければ何もしない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! listenerPositionに、このcalloutが届いているか（半径の内側か）を調べる。
		//! @detail 高さは見ず、水平の距離だけで比べる。
		//----------------------------------------------------------------------------
		bool CalloutManager::Reaches(const Callout& callout, const Engine::Vector3& listenerPosition) noexcept
		{
			const float dx = listenerPosition.x - callout.SpeakerPosition.x;
			const float dz = listenerPosition.z - callout.SpeakerPosition.z;
			return dx * dx + dz * dz <= callout.Radius * callout.Radius;
		}
	} // namespace Manager
} // namespace Game
