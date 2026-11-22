#pragma once

#include "../../../Engine/Utility/CommonTypes.h"

namespace Game {
	namespace Component {
		// EnemyControllerの定義を分けたcpp（EnemyController.cpp・EnemyControllerCombat.cpp）だけで使う、共通の値と補助。
		namespace EnemyDetail {
			// 巡回・見て回る地点は1歩で届けば着いたとみなす。最後に知った位置は少し手前で着いたとみなす。
			inline constexpr float WaypointArriveDistance = 0.0f;
			inline constexpr float LostPositionArriveDistance = 20.0f;
			// 射程の内側で止まった後、主人公がこの倍率の距離より離れるまでは、歩き出さない。
			inline constexpr float HoldReleaseRatio = 1.15f;

			inline float HorizontalDistance(const Engine::Vector3& a, const Engine::Vector3& b) noexcept
			{
				return Engine::Vector3(a.x - b.x, 0.0f, a.z - b.z).Length();
			}
		} // namespace EnemyDetail
	} // namespace Component
} // namespace Game
