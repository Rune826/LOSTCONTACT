#pragma once

#include <cmath>

namespace Game {
	namespace UI {
		// 左右キーを押し続けた時に、値を続けて変える間合い（押した時に1回、少し待ってから一定の間隔で）。設定画面で使う。
		class KeyRepeat {
		public:
			static constexpr float FirstDelaySeconds = 0.35f;	// 押してから続けて変え始めるまで
			static constexpr float IntervalSeconds = 0.06f;	// 続けて変える間隔

			// このフレームの向き（-1・1。変えないなら0）。negative・positive は今押しているか、
			// negativeTriggered・positiveTriggered は今押した瞬間か。
			int Update(float deltaTime, bool negative, bool positive, bool negativeTriggered, bool positiveTriggered) noexcept
			{
				if (negativeTriggered || positiveTriggered) {
					m_direction = negativeTriggered ? -1 : 1;
					m_heldSeconds = 0.0f;
					m_nextSeconds = FirstDelaySeconds;
					return m_direction;
				}
				const bool held = (m_direction < 0 && negative) || (m_direction > 0 && positive);
				if (!held) {
					Reset();
					return 0;
				}
				if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
					m_heldSeconds += deltaTime;
				}
				if (m_heldSeconds >= m_nextSeconds) {
					m_nextSeconds += IntervalSeconds;
					// 1フレームが長くても、1回だけ進める（溜めない）。
					if (m_nextSeconds < m_heldSeconds) {
						m_nextSeconds = m_heldSeconds + IntervalSeconds;
					}
					return m_direction;
				}
				return 0;
			}

			void Reset() noexcept
			{
				m_direction = 0;
				m_heldSeconds = 0.0f;
				m_nextSeconds = 0.0f;
			}

		private:
			int m_direction = 0;
			float m_heldSeconds = 0.0f;
			float m_nextSeconds = 0.0f;
		};
	} // namespace UI
} // namespace Game
