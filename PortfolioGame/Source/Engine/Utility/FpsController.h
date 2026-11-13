#pragma once
#include <chrono>
#include <thread>
#include <cstdint>
#include <stdexcept>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <timeapi.h>
#pragma comment(lib, "winmm.lib")
#endif

namespace Engine {
	// フレーム開始間隔を計測し、終了時に目標FPSまで待機する時間制御クラス。
	// ゲーム時間はsteady_clockの実測差分を使い、時刻変更の影響を受けない。
	class FpsController {
	public:
		FpsController() = delete;

		// 目標FPSを1フレームのマイクロ秒へ変換する。0は例外として拒否する。
		explicit FpsController(uint64_t _fps) 
			: m_MicrosecondsPerFrame(CalcMicrosecondsPerFrame(_fps))
		{
			auto now = std::chrono::steady_clock::now();
			m_frameStartTime = now;
			m_prevFrameStartTime = now;

#ifdef _WIN32
			// WindowsのSleepはそのままだと約15ms単位で寝すぎることがあるため、
			// FPS固定の待ち時間が大きくズレないようにタイマー精度を上げる。
			m_isHighResolutionTimerEnabled = (timeBeginPeriod(1) == TIMERR_NOERROR);
#endif
		}

		~FpsController()
		{
#ifdef _WIN32
			if (m_isHighResolutionTimerEnabled) {
				timeEndPeriod(1);
			}
#endif
		}

		// フレーム開始時に呼び、前回開始時点からの実測マイクロ秒を返す。
		uint64_t StartFrame()
		{
			auto now = std::chrono::steady_clock::now();

			auto delta_us =
				std::chrono::duration_cast<std::chrono::microseconds>(
					now - m_prevFrameStartTime
				).count();

			m_prevFrameStartTime = now;
			m_frameStartTime = now;

			return static_cast<uint64_t>(delta_us);
		}

		// 目標の1フレームの長さ（マイクロ秒）を変える。0は無視する。
		void SetFrameMicroseconds(uint64_t microseconds) noexcept
		{
			if (microseconds > 0) {
				m_MicrosecondsPerFrame = microseconds;
			}
		}

		// このフレームを始めてから（StartFrameから）経った時間（マイクロ秒）。
		uint64_t GetElapsedMicroseconds() const
		{
			return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
				std::chrono::steady_clock::now() - m_frameStartTime).count());
		}

		// 処理が早く終わった場合だけ待機し、目標フレーム時間へ近づける。
		void EndFrame() const
		{
			auto targetTime =
				m_frameStartTime +
				std::chrono::microseconds(m_MicrosecondsPerFrame);

			while (true) {
				auto now = std::chrono::steady_clock::now();

				if (now >= targetTime) {
					break;
				}

				auto remainingTime = targetTime - now;

				if (remainingTime > std::chrono::milliseconds(2)) {
					// 残り時間が十分ある間だけ短く寝て、CPU使用率を下げる。
					std::this_thread::sleep_for(std::chrono::milliseconds(1));
				}
				else {
					// 最後の数msは寝すぎを避けるため、OSに処理を譲りながら待つ。
					std::this_thread::yield();
				}
			}
		}

	private:
		static uint64_t CalcMicrosecondsPerFrame(uint64_t _fps)
		{
			if (_fps == 0) {
				throw std::invalid_argument("FPS must be greater than 0");
			}

			return 1000000 / _fps;
		}

		uint64_t m_MicrosecondsPerFrame; // 1フレームあたりのマイクロ秒

		std::chrono::steady_clock::time_point m_frameStartTime; // フレーム開始時刻
		std::chrono::steady_clock::time_point m_prevFrameStartTime; // 前フレーム開始時刻

#ifdef _WIN32
		bool m_isHighResolutionTimerEnabled = false; // Windowsの高精度タイマーを有効化できたか
#endif
	};
} // namespace Engine
