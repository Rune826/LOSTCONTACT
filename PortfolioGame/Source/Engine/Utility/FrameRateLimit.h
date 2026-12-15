//! @file FrameRateLimit.h
//! @brief コマを進める速さ（フレームレート）の決め方を持つFrameRateLimit

#pragma once

#include <algorithm>

namespace Engine {
	//! コマを進める速さ（フレームレート）の決め方。Game::RunFrame が毎コマ読んで、待ち方を変える。
	//! @detail 書くのは、起動引数（`--fps=N`・`--perf --uncapped`）と、シーンエディタのツールバー。
	//! ファイルへは保存しない（起動のたびに、起動引数が無ければ「画面に合わせる」から始まる）。
	class FrameRateLimit {
	public:
		//! 待ち方の種類。
		enum class Mode {
			MatchDisplay,	//!< 画面のリフレッシュレートに合わせる（ふだん。→ DisplayPacer.h）
			Fixed,			//!< 毎秒 GetFixedFps() コマになるよう待つ（画面には合わせない）
			Unlimited,		//!< 待たない（フレームの間隔が、1フレームに掛かる本当の時間になる）
		};

		static constexpr int MinimumFps = 1;		//!< 決められるコマの数（毎秒）の下限
		static constexpr int MaximumFps = 1000;		//!< 決められるコマの数（毎秒）の上限

		FrameRateLimit() = delete;

		//! 今の待ち方を返す。
		//! @return 今の待ち方
		static Mode GetMode() noexcept { return s_mode; }
		//! Mode::Fixed の時のコマの数（毎秒）を返す。
		//! @return コマの数（毎秒）
		static int GetFixedFps() noexcept { return s_fixedFps; }

		//! 画面のリフレッシュレートに合わせる待ち方にする。
		static void SetMatchDisplay() noexcept { s_mode = Mode::MatchDisplay; }
		//! 待たない待ち方にする。
		static void SetUnlimited() noexcept { s_mode = Mode::Unlimited; }
		//! 毎秒 fps コマにする。
		//! @param [in] fps コマの数（毎秒）。範囲の外は、範囲の端へ直す
		static void SetFixed(int fps) noexcept
		{
			s_fixedFps = (std::clamp)(fps, MinimumFps, MaximumFps);
			s_mode = Mode::Fixed;
		}

	private:
		static inline Mode s_mode = Mode::MatchDisplay;		//!< 今の待ち方
		static inline int s_fixedFps = 60;					//!< Mode::Fixed の時のコマの数（毎秒）
	};
} // namespace Engine
