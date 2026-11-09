#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <vector>

namespace Engine {
	// 1フレームの処理ごとの時間と、衝突・レイ・描画の回数を数える（`--perf` の計測用）。
	// 時間は有効にした時だけ測る。回数は常に数える（足すだけなので軽い）。
	// 記録中（StartRecording〜StopRecording）のフレームだけを集計に使う。
	class FrameProfiler {
	public:
		// 1フレームの処理の区切り（Game::Update / Draw の呼び出し順）。
		enum class Section : int {
			Input,			// InputManager::Update
			SceneUpdate,	// Sceneと全ComponentのUpdate
			Effect,			// EffectManager::Update
			Collision,		// ColliderManager::Update（衝突判定と押し戻し）
			LateUpdate,		// 全ComponentのLateUpdate
			Audio,			// AudioManager::Update
			SceneDraw,		// 画面の消去と全Componentの描画
			DebugUI,		// ImGuiの描画
			Present,		// 画面へ出す（垂直同期を待つ時間を含む）
			Count
		};
		// 1フレームで数える回数。
		enum class Counter : int {
			Colliders,			// 衝突判定に加わった有効なCollider
			BroadPairs,			// 大まかな判定で調べた組
			NarrowCandidates,	// 詳細な判定へ進んだ組
			Contacts,			// 実際に接触していた組
			Raycasts,			// レイの本数
			RaycastTargets,		// レイが形状まで調べたColliderの数（全レイの合計）
			DrawCalls,			// DrawIndexedの回数
			Count
		};
		static constexpr int SectionCount = static_cast<int>(Section::Count);
		static constexpr int CounterCount = static_cast<int>(Counter::Count);

		// 集計（平均・95%の値・最大）。時間はミリ秒、回数は1フレームあたり。
		struct Summary {
			double Average = 0.0;
			double Percentile95 = 0.0;
			double Max = 0.0;
		};

		static FrameProfiler& Instance();

		void SetEnabled(bool enabled) noexcept { m_isEnabled = enabled; }
		bool IsEnabled() const noexcept { return m_isEnabled; }

		// フレームの最初と最後に1回ずつ呼ぶ（Game::RunFrame）。
		void BeginFrame() noexcept;
		void EndFrame();
		void Begin(Section section) noexcept;
		void End(Section section) noexcept;
		void Add(Counter counter, std::uint32_t amount = 1) noexcept {
			m_currentCounters[static_cast<std::size_t>(counter)] += amount;
		}

		// 集計を空にして記録を始める / 止める。
		void StartRecording();
		void StopRecording() noexcept { m_isRecording = false; }
		std::size_t GetSampleCount() const noexcept { return m_frameIntervals.size(); }

		Summary GetSectionSummary(Section section) const;
		// Present（垂直同期の待ち）を除いた、CPUが働いた時間の合計。
		Summary GetWorkSummary() const;
		// フレームの始まりから次の始まりまでの間隔。
		Summary GetFrameIntervalSummary() const;
		Summary GetCounterSummary(Counter counter) const;

		static const char* GetSectionName(Section section) noexcept;
		static const char* GetCounterName(Counter counter) noexcept;

	private:
		using Clock = std::chrono::steady_clock;
		FrameProfiler() = default;
		static Summary Summarize(std::vector<double> values);

		bool m_isEnabled = false;
		bool m_isRecording = false;
		bool m_hasFrameStart = false;
		Clock::time_point m_frameStart{};
		double m_lastFrameInterval = 0.0;
		std::array<Clock::time_point, SectionCount> m_sectionStart{};
		std::array<double, SectionCount> m_currentSections{};
		std::array<std::uint32_t, CounterCount> m_currentCounters{};
		std::vector<std::array<double, SectionCount>> m_sectionSamples;
		std::vector<std::array<std::uint32_t, CounterCount>> m_counterSamples;
		std::vector<double> m_frameIntervals;
	};

	// 囲んだ範囲の時間を、FrameProfilerの1つの区切りとして測る。
	class ScopedProfileSection {
	public:
		explicit ScopedProfileSection(FrameProfiler::Section section) noexcept
			: m_section(section) {
			FrameProfiler::Instance().Begin(m_section);
		}
		~ScopedProfileSection() {
			FrameProfiler::Instance().End(m_section);
		}
		ScopedProfileSection(const ScopedProfileSection&) = delete;
		ScopedProfileSection& operator=(const ScopedProfileSection&) = delete;
	private:
		FrameProfiler::Section m_section;
	};
} // namespace Engine
