#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace Engine {
	// 1フレームの処理ごとの時間と、衝突・レイ・描画の回数を数える（`--perf` の計測用）。
	// 時間は有効にした時だけ測る。回数は常に数える（足すだけなので軽い）。
	// 記録中（StartRecording〜StopRecording）のフレームだけを集計に使う。
	// GPUが描くのに掛かった時間は、Rendererが数フレーム遅れで受け取って足す（AddGpuSample）。
	// 起動時の読み込みの時間（シェーダーのコンパイルなど）は、有効かどうかに関係なく、いつも測って覚える。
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
			DrawPrepare,	// そのうち、描く物の一覧作りと、影の地図・明かりの準備（SceneDrawの内訳。合計には足さない）
			UI,				// ImGuiの描画（ゲームUIと、Debugのシーンエディタ）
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
			DrawCalls,			// DrawIndexedの回数（影の地図・深度の下描きへ描いた分を含む）
			ShadowDrawCalls,	// そのうち、影の地図（平行光源・照明）へ描いた回数
			PrepassDrawCalls,	// そのうち、深度の下描き（カメラから見た深度だけ）へ描いた回数
			CulledOutOfView,	// 画面（影の地図では、その地図に映る範囲）の外にあって、描かなかった物の数
			CulledTooSmall,		// 画面上で小さすぎて、描かなかった物の数（描画設定）
			Count
		};
		// GPUが描くのに掛かった時間の区切り（Game::Draw の中の順）。
		enum class GpuSection : int {
			Shadow,		// 影の地図（平行光源と、照明ごと）
			Scene,		// 本番の描画（画面の消去と全Component）
			UI,			// ImGui
			Count
		};
		static constexpr int GpuSectionCount = static_cast<int>(GpuSection::Count);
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
		// 画面へ出し終えた時刻（Presentから戻った時刻）の間隔（ミリ秒）。垂直同期を待っている時は、絵が画面に出ていた長さの目安になる。
		// フレームの始まりの間隔がそろっていても、こちらが不ぞろいなら、動きはカクついて見える（60コマを144Hzの画面へ出す時など）。
		const std::vector<double>& GetPresentIntervals() const noexcept { return m_presentIntervals; }
		// 直前の2回の「画面へ出し終えた時刻」の間隔（ミリ秒）。まだ2回出していなければ0。記録中でなくても測る。
		double GetLastPresentInterval() const noexcept { return m_lastPresentInterval; }
		Summary GetCounterSummary(Counter counter) const;
		// 直前に終わったフレームの回数（エディタの「描画設定」の窓が、設定を変えた効果をその場で見せるのに使う）。
		std::uint32_t GetLastCounter(Counter counter) const noexcept {
			return m_lastCounters[static_cast<std::size_t>(counter)];
		}

		// GPUの時間（ミリ秒）を1フレーム分足す。記録中だけ集計に入る。測れたフレームだけ来る（数フレーム遅れ）。
		// occlusionMilliseconds は、本番の描画のうち、深度の下描きと環境光の遮蔽（SSAO）の計算に掛かった分（使わなかったフレームは0）。
		void AddGpuSample(const std::array<double, GpuSectionCount>& milliseconds, double occlusionMilliseconds = 0.0);
		std::size_t GetGpuSampleCount() const noexcept { return m_gpuSamples.size(); }
		Summary GetGpuSummary(GpuSection section) const;
		// 3つの区切りを足した、GPUの1フレームの時間。
		Summary GetGpuTotalSummary() const;
		// 本番の描画のうち、深度の下描きと環境光の遮蔽の計算に掛かった時間（合計には二重に足さない）。
		Summary GetGpuOcclusionSummary() const;

		// 起動時の読み込みの時間。同じ名前は足し合わせる。
		void AddStartupTime(const char* label, double milliseconds);
		const std::vector<std::pair<std::string, double>>& GetStartupTimes() const noexcept { return m_startupTimes; }

		static const char* GetSectionName(Section section) noexcept;
		static const char* GetCounterName(Counter counter) noexcept;
		static const char* GetGpuSectionName(GpuSection section) noexcept;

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
		std::array<std::uint32_t, CounterCount> m_lastCounters{};
		std::vector<std::array<double, SectionCount>> m_sectionSamples;
		std::vector<std::array<std::uint32_t, CounterCount>> m_counterSamples;
		std::vector<double> m_frameIntervals;
		bool m_hasPresentEnd = false;
		Clock::time_point m_presentEnd{};
		double m_lastPresentInterval = 0.0;
		std::vector<double> m_presentIntervals;
		std::vector<std::array<double, GpuSectionCount>> m_gpuSamples;
		std::vector<double> m_gpuOcclusionSamples;
		std::vector<std::pair<std::string, double>> m_startupTimes;
	};

	// 囲んだ範囲の時間を、起動時の読み込みの時間として足す（FrameProfiler::AddStartupTime）。
	class ScopedStartupTimer {
	public:
		explicit ScopedStartupTimer(const char* label) noexcept
			: m_label(label), m_start(std::chrono::steady_clock::now()) {
		}
		~ScopedStartupTimer() {
			FrameProfiler::Instance().AddStartupTime(m_label,
				std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_start).count());
		}
		ScopedStartupTimer(const ScopedStartupTimer&) = delete;
		ScopedStartupTimer& operator=(const ScopedStartupTimer&) = delete;
	private:
		const char* m_label;
		std::chrono::steady_clock::time_point m_start;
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
