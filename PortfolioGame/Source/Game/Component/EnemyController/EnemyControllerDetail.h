//! @file EnemyControllerDetail.h
//! @brief EnemyControllerの定義を分けたcppだけで使う、共通の値と補助

#pragma once

#include "../../../Engine/Utility/CommonTypes.h"

namespace Game {
	namespace Component {
		// EnemyControllerの定義を分けたcpp（EnemyController.cpp・EnemyControllerCombat.cpp・
		// EnemyControllerCover.cpp・EnemyControllerTactics.cpp）だけで使う、共通の値と補助。
		namespace EnemyDetail {
			//! 巡回・見て回る地点に着いたとみなす距離。
			//! @detail 1歩で届けば着いたとみなす。
			inline constexpr float WaypointArriveDistance = 0.0f;
			//! 最後に知った位置に着いたとみなす距離。
			//! @detail 最後に知った位置は少し手前で着いたとみなす。
			inline constexpr float LostPositionArriveDistance = 20.0f;
			//! 射程の内側で止まった後、Playerがこの倍率の距離より離れるまでは、歩き出さない。
			inline constexpr float HoldReleaseRatio = 1.15f;

			//! 2点の水平（XZ）の距離を返す。
			//! @param [in] a 1つ目の点
			//! @param [in] b 2つ目の点
			//! @return 高さ（Y）を無視した距離
			inline float HorizontalDistance(const Engine::Vector3& a, const Engine::Vector3& b) noexcept
			{
				return Engine::Vector3(a.x - b.x, 0.0f, a.z - b.z).Length();
			}
		} // namespace EnemyDetail
	} // namespace Component
} // namespace Game
