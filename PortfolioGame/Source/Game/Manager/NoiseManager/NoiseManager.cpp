//! @file NoiseManager.cpp
//! @brief NoiseManagerの実装

#include "NoiseManager.h"

#include <cmath>
#include <utility>

namespace Game {
	namespace Manager {
		//----------------------------------------------------------------------------
		//! フレームの最初に呼ぶ。前のフレームの物音を「1つ前」へ移し、それより古い物音を捨てる。
		//----------------------------------------------------------------------------
		void NoiseManager::BeginFrame()
		{
			m_previous = std::move(m_current);
			m_current.clear();
		}

		//----------------------------------------------------------------------------
		//! Sceneの開始・終了時に、残っている物音をすべて捨てる。
		//----------------------------------------------------------------------------
		void NoiseManager::Clear() noexcept
		{
			m_current.clear();
			m_previous.clear();
		}

		//----------------------------------------------------------------------------
		//! 物音を出す。
		//! @detail 半径が0以下の時と、位置か半径が有限でない時は何もしない。
		//----------------------------------------------------------------------------
		void NoiseManager::Emit(const Engine::Vector3& position, float radius)
		{
			if (!std::isfinite(radius) || radius <= 0.0f ||
				!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) {
				return;
			}
			m_current.push_back({ position, radius });
		}

		//----------------------------------------------------------------------------
		//! listenerへ届く物音のうち、いちばん近いものの発生位置を返す。
		//! @detail 距離は水平方向で測る。このフレームと1つ前のフレームの物音の両方から探す。
		//----------------------------------------------------------------------------
		bool NoiseManager::FindNearestAudible(const Engine::Vector3& listener, Engine::Vector3& outPosition) const
		{
			bool found = false;
			float nearestDistance = 0.0f;
			for (const std::vector<Noise>* noises : { &m_current, &m_previous }) {
				for (const Noise& noise : *noises) {
					const float distance = Engine::Vector3(
						noise.Position.x - listener.x, 0.0f, noise.Position.z - listener.z).Length();
					if (distance > noise.Radius) {
						continue;
					}
					if (!found || distance < nearestDistance) {
						found = true;
						nearestDistance = distance;
						outPosition = noise.Position;
					}
				}
			}
			return found;
		}
	} // namespace Manager
} // namespace Game
