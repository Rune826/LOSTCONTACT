#pragma once

namespace Engine {
	// GPUが描くのに掛かった時間を測る（--perf の計測用。FrameProfilerが有効な時だけ測り、結果はFrameProfilerへ足す）。
	// GPUの時刻を書く問い合わせ（D3D11_QUERY_TIMESTAMP）を、描く流れの区切りごとに入れる。
	// 結果が出るまで数フレーム掛かるので、問い合わせの組を何組か順に使い回し、出た分から受け取る（待つと、その分フレームが止まる）。
	//
	// 1フレームの流れ：BeginFrame → 影の地図を描く → EndStage(Shadow) → 本番の描画 → EndStage(Scene) →
	// ImGui → EndStage(UI) → EndFrame。
	// 本番の描画の中の、深度の下描きと環境光の遮蔽（SSAO）の計算は、BeginOcclusion〜EndOcclusionで別に測る。
	class GpuTimer {
	public:
		// 区切り。FrameProfilerのGPUの区間（GpuSectionCount）と同じ数・同じ順。
		enum class Stage : int { Shadow, Scene, UI, Count };

		static void BeginFrame();
		// そこまでの区間が終わった時刻を書く。
		static void EndStage(Stage stage);
		static void EndFrame();
		// 1フレームに最初の1回だけ測る（エディタでシーン窓を複数出しても、最初の窓の分）。使わなかったフレームは0になる。
		// AmbientOcclusionRenderer が呼ぶ。
		static void BeginOcclusion();
		static void EndOcclusion();

		// 問い合わせを手放す（Renderer::Dispose から、デバイスを手放す前に呼ぶ）。
		static void Dispose() noexcept;
	};
} // namespace Engine
