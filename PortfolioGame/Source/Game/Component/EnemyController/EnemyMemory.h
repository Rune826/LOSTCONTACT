//! @file EnemyMemory.h
//! @brief 1人のEnemyが、Playerについて知っている事（記憶）を表すEnemyMemory

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../../../Engine/Utility/CommonTypes.h"

namespace Game {
	namespace Component {
		//! 1人のEnemyが、Playerについて知っている事（記憶）。仲間と共有せず、Enemyごとに持つ。
		//! @detail 中心は「最後に知った位置」。時刻は「その位置を見た（知った）時刻」で、声で聞いた時も、送った側が見た時刻を持つ
		//! （遅れて届いた声より、同じ瞬間の自分の目を新しいと見るため）。時刻はCalloutManagerの時計（ゲームの時間）で数える。
		struct EnemyMemory {
			//! どうやって知ったか。
			enum class Source : std::uint8_t {
				None,			//!< 知らない
				Sight,			//!< 自分の目で見た（視界が覚えている位置を含む）
				Callout,		//!< 仲間の声で聞いた
				Noise,			//!< 物音を聞いた
				SleepingAlly,	//!< 眠った仲間に気づいた（そのそばを調べる）
				Shot,			//!< 撃たれた方（眠りから覚めた時）
				Assumed,		//!< 何も知らないまま戦闘態勢になったので、自分の位置を仮の中心にした
			};

			Engine::Vector3 Center = Engine::Vector3::Zero;	//!< 最後に知った位置
			float ObservedTime = 0.0f;						//!< その位置を見た（知った）時刻（CalloutManagerの時計）
			Source Origin = Source::None;					//!< どうやって知ったか
			bool HasValue = false;							//!< 何か知っているか。falseの間は、ほかの値を使わない

			//! 知っている事を、位置・時刻・出どころで上書きする。
			//! @param [in] center       最後に知った位置
			//! @param [in] observedTime その位置を見た（知った）時刻。声で聞いた時は、送った側が見た時刻
			//! @param [in] origin       どうやって知ったか
			void Remember(const Engine::Vector3& center, float observedTime, Source origin) noexcept
			{
				Center = center;
				ObservedTime = observedTime;
				Origin = origin;
				HasValue = true;
			}

			//! 知っている事を忘れる（出どころも「知らない」に戻す）。
			void Forget() noexcept
			{
				HasValue = false;
				Origin = Source::None;
			}

			//! 知ってからの秒数を返す。
			//! @param [in] now 今の時刻（CalloutManagerの時計）
			//! @return 知ってからの秒数（0以上）。知らなければ0
			float GetAge(float now) const noexcept
			{
				return HasValue ? (std::max)(now - ObservedTime, 0.0f) : 0.0f;
			}

			//! 「たぶんこの辺り」の半径を返す。
			//! @detail 最初の半径から、知ってからの時間×想定の速さで広がり、上限で止まる。
			//! 上限が最初の半径より小さい時は、最初の半径で止まる。
			//! @param [in] now           今の時刻（CalloutManagerの時計）
			//! @param [in] initialRadius 知った時の半径
			//! @param [in] assumedSpeed  知ってからPlayerが動いたと見る速さ
			//! @param [in] maxRadius     広がりの上限
			//! @return 半径。知らなければ0
			float GetUncertaintyRadius(float now, float initialRadius, float assumedSpeed, float maxRadius) const noexcept
			{
				if (!HasValue) {
					return 0.0f;
				}
				return (std::min)(initialRadius + GetAge(now) * assumedSpeed, (std::max)(maxRadius, initialRadius));
			}

			//! 出どころの名前を返す（インスペクター用）。
			//! @param [in] source 出どころ
			//! @return 出どころの名前（「自分の目」など）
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
