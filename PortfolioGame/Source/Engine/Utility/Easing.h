#pragma once

#include <algorithm>
#include <cmath>

namespace Engine {
	// 動きの始めと終わりを緩やかにする計算（イージング）。カメラの切り替え・モーションの切り替えで使う。
	namespace Easing {
		// 0〜1の割合を、出だしと終わりが緩やかな曲線にする（切り替えの始めと終わりで動きが急に変わらないように）。範囲の外は0・1に収める。
		inline float SmoothStep(float ratio) noexcept
		{
			const float clamped = std::clamp(ratio, 0.0f, 1.0f);
			return clamped * clamped * (3.0f - 2.0f * clamped);
		}

		// 目標へ「残りの一定の割合ずつ」近づける時の、このフレームで進める割合（0〜1）。
		// secondsは、差が約37%（1/e）になるまでの秒数。フレームの長さが変わっても、同じ時間で同じだけ近づく。
		// secondsが0以下なら1（一瞬で合わせる）。deltaTimeが0以下なら0（進めない）。
		inline float ApproachRatio(float deltaTime, float seconds) noexcept
		{
			if (!(seconds > 0.0f)) {
				return 1.0f;
			}
			if (!(deltaTime > 0.0f)) {
				return 0.0f;
			}
			return 1.0f - std::exp(-deltaTime / seconds);
		}

		// currentをtargetへ、ばねで引くように滑らかに近づける（動き出しも止まり際も緩やか。行き過ぎない）。
		// velocityは今の速さ（呼ぶ側が値ごとに1つ持ち、毎回渡す）。smoothSecondsは、だいたい追いつくまでの秒数。0以下なら一瞬で合わせる。
		inline float SmoothDamp(float current, float target, float& velocity, float smoothSeconds, float deltaTime) noexcept
		{
			if (!(smoothSeconds > 0.0f)) {
				velocity = 0.0f;
				return target;
			}
			if (!(deltaTime > 0.0f)) {
				return current;
			}
			// 臨界減衰のばね（行き過ぎずに一番速く収まる強さ）を、1フレームぶん進める。指数関数は多項式で近似する。
			const float omega = 2.0f / smoothSeconds;
			const float x = omega * deltaTime;
			const float decay = 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);
			const float change = current - target;
			const float temp = (velocity + omega * change) * deltaTime;
			velocity = (velocity - omega * temp) * decay;
			float result = target + (change + temp) * decay;
			// 長いフレームでも目標を越えないようにする。
			if ((target - current > 0.0f) == (result > target)) {
				result = target;
				velocity = 0.0f;
			}
			return result;
		}
	} // namespace Easing
} // namespace Engine
