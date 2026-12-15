//! @file KeyRepeat.h
//! @brief 左右キーを押し続けた時に値を続けて変える間合いを測るKeyRepeat（設定画面で使う）

#pragma once

#include <cmath>

namespace Game {
	namespace UI {
		//! 左右キーを押し続けた時に、値を続けて変える間合い。設定画面で使う。
		//! @detail 押した時に1回、少し待ってから一定の間隔で変える。
		class KeyRepeat {
		public:
			static constexpr float FirstDelaySeconds = 0.35f;	//!< 押してから続けて変え始めるまで
			static constexpr float IntervalSeconds = 0.06f;	//!< 続けて変える間隔

			//! このフレームで値を変える向きを求める。
			//! @detail 押した瞬間は、その向きへすぐ1回変え、押し続けを測り直す。押していた向きを離したら初めに戻す。
			//! @param [in] deltaTime         前のフレームからの秒数
			//! @param [in] negative          負の向き（左）を今押しているか
			//! @param [in] positive          正の向き（右）を今押しているか
			//! @param [in] negativeTriggered 負の向きを今押した瞬間か
			//! @param [in] positiveTriggered 正の向きを今押した瞬間か
			//! @return 向き（-1・1）。変えないなら0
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

			//! 押し続けの記録を初めに戻す。
			void Reset() noexcept
			{
				m_direction = 0;
				m_heldSeconds = 0.0f;
				m_nextSeconds = 0.0f;
			}

		private:
			int m_direction = 0;		//!< 押し続けている向き（-1・1。押していなければ0）
			float m_heldSeconds = 0.0f;	//!< 押してからの秒数
			float m_nextSeconds = 0.0f;	//!< 次に値を変える、押してからの秒数
		};
	} // namespace UI
} // namespace Game
