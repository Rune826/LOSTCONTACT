//! @file FrameProfiler.cpp
//! @brief FrameProfilerの実装

#include "FrameProfiler.h"

#include <algorithm>
#include <cmath>

namespace Engine {
	//----------------------------------------------------------------------------
	//! ただ1つのインスタンスを返す。
	//----------------------------------------------------------------------------
	FrameProfiler& FrameProfiler::Instance()
	{
		static FrameProfiler instance;
		return instance;
	}

	//----------------------------------------------------------------------------
	//! フレームの最初に1回呼ぶ（Game::RunFrame）。
	//! @detail このフレームの時間と回数を0に戻し、有効なら前のフレームの始まりからの間隔を測る。
	//----------------------------------------------------------------------------
	void FrameProfiler::BeginFrame() noexcept
	{
		m_currentSections.fill(0.0);
		m_currentCounters.fill(0);
		if (!m_isEnabled) {
			m_hasFrameStart = false;
			return;
		}
		const Clock::time_point now = Clock::now();
		m_lastFrameInterval = m_hasFrameStart
			? std::chrono::duration<double, std::milli>(now - m_frameStart).count()
			: 0.0;
		m_frameStart = now;
		m_hasFrameStart = true;
	}

	//----------------------------------------------------------------------------
	//! フレームの最後に1回呼ぶ（Game::RunFrame）。
	//! @detail このフレームの回数を「直前のフレームの回数」として残し、記録中なら時間と回数を集計へ加える。
	//----------------------------------------------------------------------------
	void FrameProfiler::EndFrame()
	{
		m_lastCounters = m_currentCounters;
		// 記録を始めた直後のフレームは、前のフレームからの間隔が記録の外にまたがるので数えない。
		if (!m_isEnabled || !m_isRecording || m_lastFrameInterval <= 0.0) {
			return;
		}
		m_sectionSamples.push_back(m_currentSections);
		m_counterSamples.push_back(m_currentCounters);
		m_frameIntervals.push_back(m_lastFrameInterval);
	}

	//----------------------------------------------------------------------------
	//! 区切りの時間を測り始める。無効な時は何もしない。
	//----------------------------------------------------------------------------
	void FrameProfiler::Begin(Section section) noexcept
	{
		if (m_isEnabled) {
			m_sectionStart[static_cast<std::size_t>(section)] = Clock::now();
		}
	}

	//----------------------------------------------------------------------------
	//! 区切りの時間を測り終え、このフレームの分へ足す。無効な時は何もしない。
	//----------------------------------------------------------------------------
	void FrameProfiler::End(Section section) noexcept
	{
		if (m_isEnabled) {
			const std::size_t index = static_cast<std::size_t>(section);
			const Clock::time_point now = Clock::now();
			m_currentSections[index] +=
				std::chrono::duration<double, std::milli>(now - m_sectionStart[index]).count();
			// 画面へ出し終えた時刻の間隔を残す。
			if (section == Section::Present) {
				if (m_hasPresentEnd) {
					m_lastPresentInterval = std::chrono::duration<double, std::milli>(now - m_presentEnd).count();
					if (m_isRecording) {
						m_presentIntervals.push_back(m_lastPresentInterval);
					}
				}
				m_presentEnd = now;
				m_hasPresentEnd = true;
			}
		}
	}

	//----------------------------------------------------------------------------
	//! 集計を空にして記録を始める。
	//----------------------------------------------------------------------------
	void FrameProfiler::StartRecording()
	{
		m_sectionSamples.clear();
		m_counterSamples.clear();
		m_frameIntervals.clear();
		m_presentIntervals.clear();
		m_gpuSamples.clear();
		m_gpuOcclusionSamples.clear();
		m_lastFrameInterval = 0.0;
		m_isRecording = true;
	}

	//----------------------------------------------------------------------------
	//! GPUの時間を1フレーム分足す。
	//! @detail 有効で記録中の時だけ集計に入る。測れたフレームだけ来る（数フレーム遅れ）。
	//----------------------------------------------------------------------------
	void FrameProfiler::AddGpuSample(const std::array<double, GpuSectionCount>& milliseconds, double occlusionMilliseconds)
	{
		if (m_isEnabled && m_isRecording) {
			m_gpuSamples.push_back(milliseconds);
			m_gpuOcclusionSamples.push_back(occlusionMilliseconds);
		}
	}

	//----------------------------------------------------------------------------
	//! 本番の描画のうち、深度の下描きと環境光の遮蔽の計算に掛かった時間を集計する。
	//----------------------------------------------------------------------------
	FrameProfiler::Summary FrameProfiler::GetGpuOcclusionSummary() const
	{
		return Summarize(std::vector<double>(m_gpuOcclusionSamples));
	}

	//----------------------------------------------------------------------------
	//! GPUの時間を区切りごとに集計する。
	//----------------------------------------------------------------------------
	FrameProfiler::Summary FrameProfiler::GetGpuSummary(GpuSection section) const
	{
		std::vector<double> values;
		values.reserve(m_gpuSamples.size());
		for (const auto& sample : m_gpuSamples) {
			values.push_back(sample[static_cast<std::size_t>(section)]);
		}
		return Summarize(std::move(values));
	}

	//----------------------------------------------------------------------------
	//! 3つの区切りを足した、GPUの1フレームの時間を集計する。
	//----------------------------------------------------------------------------
	FrameProfiler::Summary FrameProfiler::GetGpuTotalSummary() const
	{
		std::vector<double> values;
		values.reserve(m_gpuSamples.size());
		for (const auto& sample : m_gpuSamples) {
			double total = 0.0;
			for (const double value : sample) {
				total += value;
			}
			values.push_back(total);
		}
		return Summarize(std::move(values));
	}

	//----------------------------------------------------------------------------
	//! 起動時の読み込みの時間を足す。同じ名前は足し合わせる。
	//! @detail 有効かどうかに関係なく、いつも覚える。
	//----------------------------------------------------------------------------
	void FrameProfiler::AddStartupTime(const char* label, double milliseconds)
	{
		for (auto& entry : m_startupTimes) {
			if (entry.first == label) {
				entry.second += milliseconds;
				return;
			}
		}
		m_startupTimes.emplace_back(label, milliseconds);
	}

	//----------------------------------------------------------------------------
	//! 値の並びから、平均・95%の値・最大を求める。
	//----------------------------------------------------------------------------
	FrameProfiler::Summary FrameProfiler::Summarize(std::vector<double> values)
	{
		Summary summary;
		if (values.empty()) {
			return summary;
		}
		double total = 0.0;
		for (const double value : values) {
			total += value;
		}
		summary.Average = total / static_cast<double>(values.size());
		std::sort(values.begin(), values.end());
		// 95%の値は、小さい方から数えて95%の位置（切り上げ）の値。
		const std::size_t index = static_cast<std::size_t>(
			std::ceil(0.95 * static_cast<double>(values.size()))) - 1;
		summary.Percentile95 = values[(std::min)(index, values.size() - 1)];
		summary.Max = values.back();
		return summary;
	}

	//----------------------------------------------------------------------------
	//! 区切りの時間を集計する。
	//----------------------------------------------------------------------------
	FrameProfiler::Summary FrameProfiler::GetSectionSummary(Section section) const
	{
		std::vector<double> values;
		values.reserve(m_sectionSamples.size());
		for (const auto& sample : m_sectionSamples) {
			values.push_back(sample[static_cast<std::size_t>(section)]);
		}
		return Summarize(std::move(values));
	}

	//----------------------------------------------------------------------------
	//! Present（垂直同期の待ち）を除いた、CPUが働いた時間の合計を集計する。
	//----------------------------------------------------------------------------
	FrameProfiler::Summary FrameProfiler::GetWorkSummary() const
	{
		std::vector<double> values;
		values.reserve(m_sectionSamples.size());
		for (const auto& sample : m_sectionSamples) {
			double total = 0.0;
			for (int index = 0; index < SectionCount; ++index) {
				// 垂直同期の待ちと、ほかの区切りの内訳（二重に数えてしまう）は足さない。
				if (index != static_cast<int>(Section::Present) && index != static_cast<int>(Section::DrawPrepare)) {
					total += sample[static_cast<std::size_t>(index)];
				}
			}
			values.push_back(total);
		}
		return Summarize(std::move(values));
	}

	//----------------------------------------------------------------------------
	//! フレームの始まりから次の始まりまでの間隔を集計する。
	//----------------------------------------------------------------------------
	FrameProfiler::Summary FrameProfiler::GetFrameIntervalSummary() const
	{
		return Summarize(m_frameIntervals);
	}

	//----------------------------------------------------------------------------
	//! 回数を集計する。
	//----------------------------------------------------------------------------
	FrameProfiler::Summary FrameProfiler::GetCounterSummary(Counter counter) const
	{
		std::vector<double> values;
		values.reserve(m_counterSamples.size());
		for (const auto& sample : m_counterSamples) {
			values.push_back(static_cast<double>(sample[static_cast<std::size_t>(counter)]));
		}
		return Summarize(std::move(values));
	}

	//----------------------------------------------------------------------------
	//! 処理の区切りの表示名を返す。
	//----------------------------------------------------------------------------
	const char* FrameProfiler::GetSectionName(Section section) noexcept
	{
		switch (section) {
		case Section::Input: return "入力";
		case Section::SceneUpdate: return "Update（Scene・Component）";
		case Section::Effect: return "エフェクト";
		case Section::Collision: return "衝突判定と押し戻し";
		case Section::LateUpdate: return "LateUpdate";
		case Section::Audio: return "音";
		case Section::SceneDraw: return "描画（消去・全Component）";
		case Section::DrawPrepare: return "  うち、一覧作りと影・明かりの準備";
		case Section::UI: return "ImGui";
		case Section::Present: return "画面へ出す（垂直同期の待ちを含む）";
		default: return "?";
		}
	}

	//----------------------------------------------------------------------------
	//! 回数の種類の表示名を返す。
	//----------------------------------------------------------------------------
	const char* FrameProfiler::GetCounterName(Counter counter) noexcept
	{
		switch (counter) {
		case Counter::Colliders: return "有効なCollider";
		case Counter::BroadPairs: return "大まかな判定で調べた組";
		case Counter::NarrowCandidates: return "詳細な判定へ進んだ組";
		case Counter::Contacts: return "接触していた組";
		case Counter::Raycasts: return "レイの本数";
		case Counter::RaycastTargets: return "レイが形状まで調べたCollider";
		case Counter::DrawCalls: return "DrawIndexedの回数";
		case Counter::ShadowDrawCalls: return "うち、影の地図へ描いた回数";
		case Counter::PrepassDrawCalls: return "うち、深度の下描きへ描いた回数";
		case Counter::CulledOutOfView: return "映る範囲の外で描かなかった物";
		case Counter::CulledTooSmall: return "小さすぎて描かなかった物";
		default: return "?";
		}
	}

	//----------------------------------------------------------------------------
	//! GPUの時間の区切りの表示名を返す。
	//----------------------------------------------------------------------------
	const char* FrameProfiler::GetGpuSectionName(GpuSection section) noexcept
	{
		switch (section) {
		case GpuSection::Shadow: return "影の地図";
		case GpuSection::Scene: return "本番の描画";
		case GpuSection::UI: return "ImGui";
		default: return "?";
		}
	}
} // namespace Engine
