//! @file GpuTimer.h
//! @brief GPUが描くのに掛かった時間を測るGpuTimer

#pragma once

namespace Engine {
	//! GPUが描くのに掛かった時間を測る（`--perf` の計測用）。
	//! @detail FrameProfilerが有効な時だけ測り、結果はFrameProfilerへ足す。
	//! GPUの時刻を書く問い合わせ（D3D11_QUERY_TIMESTAMP）を、描く流れの区切りごとに入れる。
	//! 結果が出るまで数フレーム掛かるので、問い合わせの組を何組か順に使い回し、出た分から受け取る（待つと、その分フレームが止まる）。
	//!
	//! 1フレームの流れ：BeginFrame → 影の地図を描く → EndStage(Shadow) → 本番の描画 → EndStage(Scene) →
	//! ImGui → EndStage(UI) → EndFrame。
	//! 本番の描画の中の、深度の下描きと環境光の遮蔽（SSAO）の計算は、BeginOcclusion〜EndOcclusionで別に測る。
	class GpuTimer {
	public:
		//! 区切り。FrameProfilerのGPUの区間（GpuSectionCount）と同じ数・同じ順。
		//! @detail Shadowは影の地図を描く区間、Sceneは本番の描画の区間、UIはImGuiの区間。Countは区切りの数。
		enum class Stage : int { Shadow, Scene, UI, Count };

		//  1フレームの計測を始める（受け取れる結果を受け取り、次の組の始まりの時刻を書く）。
		static void BeginFrame();
		//  そこまでの区間が終わった時刻を書く。
		//! @param [in] stage 終わった区間
		static void EndStage(Stage stage);
		//  1フレームの計測を終え、この組を結果待ちにする。
		static void EndFrame();
		//  深度の下描きと環境光の遮蔽の計算の、始まりの時刻を書く。
		static void BeginOcclusion();
		//  深度の下描きと環境光の遮蔽の計算の、終わりの時刻を書く。
		static void EndOcclusion();

		//  問い合わせを手放す。
		static void Dispose() noexcept;
	};
} // namespace Engine
