#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../../Engine/Utility/CommonTypes.h"

namespace Game {
	namespace Component {
		// 1人の警備兵が、主人公について知っている事（記憶）。仲間と共有せず、警備兵ごとに持つ。
		// 中心は「最後に知った位置」。時刻は「その位置を見た（知った）時刻」で、声で聞いた時も、送った側が見た時刻を持つ
		// （遅れて届いた声より、同じ瞬間の自分の目を新しいと見るため）。時刻はCalloutManagerの時計（ゲームの時間）で数える。
		struct EnemyMemory {
			// どうやって知ったか。
			enum class Source : std::uint8_t {
				None,			// 知らない
				Sight,			// 自分の目で見た（視界が覚えている位置を含む）
				Callout,		// 仲間の声で聞いた
				Noise,			// 物音を聞いた
				SleepingAlly,	// 眠った仲間に気づいた（そのそばを調べる）
				Shot,			// 撃たれた方（眠りから覚めた時）
				Assumed,		// 何も知らないまま戦闘態勢になったので、自分の位置を仮の中心にした
			};

			Engine::Vector3 Center = Engine::Vector3::Zero;
			float ObservedTime = 0.0f;
			Source Origin = Source::None;
			bool HasValue = false;

			void Remember(const Engine::Vector3& center, float observedTime, Source origin) noexcept
			{
				Center = center;
				ObservedTime = observedTime;
				Origin = origin;
				HasValue = true;
			}

			void Forget() noexcept
			{
				HasValue = false;
				Origin = Source::None;
			}

			// 知ってからの秒数（知らなければ0）。
			float GetAge(float now) const noexcept
			{
				return HasValue ? (std::max)(now - ObservedTime, 0.0f) : 0.0f;
			}

			// 「たぶんこの辺り」の半径。最初の半径から、知ってからの時間×想定の速さで広がり、上限で止まる（知らなければ0）。
			float GetUncertaintyRadius(float now, float initialRadius, float assumedSpeed, float maxRadius) const noexcept
			{
				if (!HasValue) {
					return 0.0f;
				}
				return (std::min)(initialRadius + GetAge(now) * assumedSpeed, (std::max)(maxRadius, initialRadius));
			}

			static const char* GetSourceName(Source source) noexcept
			{
				switch (source) {
				case Source::Sight: return "自分の目";
				case Source::Callout: return "仲間の声";
				case Source::Noise: return "物音";
				case Source::SleepingAlly: return "眠った仲間";
				case Source::Shot: return "撃たれた方";
				case Source::Assumed: return "仮（自分の位置）";
				case Source::None:
				default: return "知らない";
				}
			}
		};
	} // namespace Component
} // namespace Game
