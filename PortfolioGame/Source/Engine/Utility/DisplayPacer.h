//! @file DisplayPacer.h
//! @brief 垂直同期で画面へ出す時の、コマの進め方を決めるDisplayPacer

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace Engine {
	//! 垂直同期で画面へ出す時の、コマの進め方を決める。Game::RunFrame が1つ持つ。
	//! @detail （1）進める時間をそろえる（AlignDeltaTime）: 測った経過時間を、画面の絵が替わる間隔（period）の整数倍へ直す。
	//! 絵は period ごとにしか替わらないのに、測った時間は毎回少しずれる（6.5ms・7.4ms…）。そのまま使うと、
	//! 同じ速さで動く物でも1コマに動く量がばらつき、細かく引っ掛かって見える。
	//!
	//! （2）何回に1回出すかを決める（ReportFrame → GetSyncInterval）: 1コマの処理が period に間に合わないと、
	//! 「1回ぶん出るコマ」と「2回ぶん出るコマ」が混ざって、かえってカクつく。間に合わないコマが多い状態が続けば、
	//! 全部のコマを2回ぶん（3回ぶん…）にそろえる（144Hzなら72コマ）。余裕が戻れば、元へ戻す。
	//! そろえ方: 絵を出した後、絵が替わる時まで待ってから次のコマを始める（Game::RunFrame が Renderer::WaitForDisplayRefresh で待つ）。
	class DisplayPacer {
	public:
		//! 測った経過時間（秒）を、periodの整数倍へそろえて返す。
		//! @detail そろえた分のずれは次のコマへ持ち越し、長い目で見たゲームの時間が実際の時間から離れないようにする。
		//! @param [in] measuredSeconds 測った経過時間（秒）
		//! @param [in] period          画面の絵が替わる間隔（秒）
		//! @return そろえた経過時間（秒）。整数倍から離れている時（垂直同期が効いていない・最小化している）は、そろえずにそのまま返す
		double AlignDeltaTime(double measuredSeconds, double period) noexcept
		{
			// 整数倍から、この割合（periodに対する）より離れていたら、そろえない。
			constexpr double Tolerance = 0.3;
			// 持ち越しを1コマごとに少し捨てる。リフレッシュレートのごく小さい誤差が積もって、ある時1コマ分飛ぶのを防ぐ。
			constexpr double CarryKeep = 0.9;
			constexpr double MaximumPeriods = 8.0;
			if (!(period > 0.0) || !(measuredSeconds > 0.0)) {
				m_carry = 0.0;
				return measuredSeconds;
			}
			const double nearest = std::round(measuredSeconds / period);
			if (nearest < 1.0 || nearest > MaximumPeriods || std::abs(measuredSeconds - nearest * period) > Tolerance * period) {
				m_carry = 0.0;
				return measuredSeconds;
			}
			// そろえた分のずれ（測った時間 − 返した時間）を次へ持ち越し、長い目で見たゲームの時間が実際の時間から離れないようにする。
			const double total = measuredSeconds + m_carry;
			const double periods = (std::max)(1.0, std::round(total / period));
			const double aligned = periods * period;
			m_carry = (total - aligned) * CarryKeep;
			return aligned;
		}

		//! 終わった1コマの結果を知らせる。
		//! @detail 一定の間隔ごとに、間に合わなかったコマの割合を見て、出す間隔（GetSyncInterval）を延ばすか戻すかを決める。
		//! @param [in] workSeconds  そのコマのうち、画面へ出す前までに働いた時間（秒）
		//! @param [in] frameSeconds そのコマの始まりから次の始まりまで（垂直同期の待ちを含む。秒）
		//! @param [in] period       画面の絵が替わる間隔（秒）
		void ReportFrame(double workSeconds, double frameSeconds, double period) noexcept
		{
			if (!(period > 0.0) || !(frameSeconds > 0.0)) {
				return;
			}
			// 働いた時間を、直近の分だけ覚える（戻せるかどうかを、重い方のコマで判断するため）。
			m_recentWork[m_recentWorkNext] = workSeconds;
			m_recentWorkNext = (m_recentWorkNext + 1) % m_recentWork.size();
			m_recentWorkCount = (std::min)(m_recentWorkCount + 1, m_recentWork.size());
			++m_windowFrames;
			if (std::round(frameSeconds / period) > static_cast<double>(m_syncInterval)) {
				++m_windowMisses;
			}
			m_windowSeconds += frameSeconds;
			m_secondsSinceChange += frameSeconds;
			// 判断する間隔（秒）。
			constexpr double WindowSeconds = 0.5;
			if (m_windowSeconds < WindowSeconds) {
				return;
			}
			// 間に合わなかったコマが、この割合より多ければ、出す間隔を1つ延ばす。
			constexpr double MissRatio = 0.03;
			// 戻す時の余裕。直近のコマの「重い方から1割」の働いた時間 × これが、1つ短い間隔に収まる時だけ戻す
			// （戻した後に間に合わないコマが1割より少ない見込みの時だけ。平均で判断すると、戻してはまた延ばす、を繰り返す）。
			constexpr double ShortenMargin = 1.05;
			constexpr double InitialBackoffSeconds = 2.0;
			constexpr double MaximumBackoffSeconds = 60.0;
			// 戻した直後（この秒数の内）にまた延ばす事になったら、戻すのが早すぎた（GPUの側が間に合っていない等）とみなす。
			constexpr double FailedShortenSeconds = 3.0;
			const double missRatio = static_cast<double>(m_windowMisses) / static_cast<double>(m_windowFrames);
			// 一時的に重かっただけ（読み込み・ほかのアプリ）では延ばさない。2回続けて多かった時だけ延ばす。
			m_missWindows = missRatio > MissRatio ? m_missWindows + 1 : 0;
			if (m_missWindows >= 2 && m_syncInterval < MaximumSyncInterval) {
				m_missWindows = 0;
				++m_syncInterval;
				if (m_wasShortened && m_secondsSinceChange < FailedShortenSeconds) {
					// 次に戻すまでの待ちを倍にする（何度も行ったり来たりして、その度にカクつくのを防ぐ）。
					m_backoffSeconds = (std::min)(m_backoffSeconds * 2.0, MaximumBackoffSeconds);
				}
				m_wasShortened = false;
				m_secondsSinceChange = 0.0;
			}
			else if (m_syncInterval > 1 && m_secondsSinceChange >= m_backoffSeconds &&
				GetHeavyWork() * ShortenMargin <= static_cast<double>(m_syncInterval - 1) * period) {
				--m_syncInterval;
				m_wasShortened = true;
				m_secondsSinceChange = 0.0;
			}
			else if (m_secondsSinceChange >= MaximumBackoffSeconds) {
				// 長く安定していたら、待ちを元へ戻す。
				m_backoffSeconds = InitialBackoffSeconds;
			}
			m_windowFrames = 0;
			m_windowMisses = 0;
			m_windowSeconds = 0.0;
		}

		//! 画面の絵が替わる何回に1回、絵を出すかを返す。
		//! @return 何回に1回出すか（1〜4）
		int GetSyncInterval() const noexcept { return m_syncInterval; }

	private:
		//! 直近のコマの働いた時間のうち、重い方から1割の所の値を返す。
		//! @return 働いた時間（秒）。まだ記録が無ければ、とても大きい値（戻さない）
		double GetHeavyWork() const noexcept
		{
			if (m_recentWorkCount == 0) {
				return 1.0e9;
			}
			std::array<double, RecentWorkCapacity> sorted = m_recentWork;
			const auto end = sorted.begin() + static_cast<std::ptrdiff_t>(m_recentWorkCount);
			const std::size_t index = (std::min)(m_recentWorkCount - 1, static_cast<std::size_t>(static_cast<double>(m_recentWorkCount) * 0.9));
			std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(index), end);
			return sorted[index];
		}

		static constexpr int MaximumSyncInterval = 4;				//!< 出す間隔の上限（絵が替わる何回に1回）
		static constexpr std::size_t RecentWorkCapacity = 256;		//!< 働いた時間を覚えておくコマの数
		double m_carry = 0.0;										//!< AlignDeltaTimeで次へ持ち越すずれ（秒）
		std::array<double, RecentWorkCapacity> m_recentWork{};		//!< 直近のコマの働いた時間（秒。輪のように上書きする）
		std::size_t m_recentWorkNext = 0;							//!< m_recentWorkの次に書く位置
		std::size_t m_recentWorkCount = 0;							//!< m_recentWorkに入っている数
		int m_syncInterval = 1;										//!< 画面の絵が替わる何回に1回、絵を出すか
		int m_windowFrames = 0;										//!< 今の判断の間隔に入ったコマの数
		int m_windowMisses = 0;										//!< 今の判断の間隔で、間に合わなかったコマの数
		int m_missWindows = 0;										//!< 間に合わないコマが多かった判断の間隔が、続けて何回あったか
		double m_windowSeconds = 0.0;								//!< 今の判断の間隔で経った秒数
		double m_secondsSinceChange = 0.0;							//!< 出す間隔を最後に変えてからの秒数
		double m_backoffSeconds = 2.0;								//!< 出す間隔を戻せるようになるまでの待ち（秒）
		bool m_wasShortened = false;								//!< 最後の変更が、出す間隔を戻した（短くした）物か
	};
} // namespace Engine
