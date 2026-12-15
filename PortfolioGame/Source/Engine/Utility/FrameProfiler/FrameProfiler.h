//! @file FrameProfiler.h
//! @brief 1フレームの処理ごとの時間と回数を数えるFrameProfilerと、範囲を測る補助クラス

#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace Engine {
	//! 1フレームの処理ごとの時間と、衝突・レイ・描画の回数を数える（`--perf` の計測用）。
	//! @detail 時間は有効にした時だけ測る。回数は常に数える（足すだけなので軽い）。
	//! 記録中（StartRecording〜StopRecording）のフレームだけを集計に使う。
	//! GPUが描くのに掛かった時間は、Rendererが数フレーム遅れで受け取って足す（AddGpuSample）。
	//! 起動時の読み込みの時間（シェーダーのコンパイルなど）は、有効かどうかに関係なく、いつも測って覚える。
	class FrameProfiler {
	public:
		//! 1フレームの処理の区切り（Game::Update / Draw の呼び出し順）。
		enum class Section : int {
			Input,			//!< InputManager::Update
			SceneUpdate,	//!< Sceneと全ComponentのUpdate
			Effect,			//!< EffectManager::Update
			Collision,		//!< ColliderManager::Update（衝突判定と押し戻し）
			LateUpdate,		//!< 全ComponentのLateUpdate
			Audio,			//!< AudioManager::Update
			SceneDraw,		//!< 画面の消去と全Componentの描画
			//! そのうち、描く物の一覧作りと、影の地図・明かりの準備（SceneDrawの内訳。合計には足さない）
			DrawPrepare,
			UI,				//!< ImGuiの描画（ゲームUIと、Debugのシーンエディタ）
			Present,		//!< 画面へ出す（垂直同期を待つ時間を含む）
			Count			//!< 区切りの数
		};
		//! 1フレームで数える回数。
		enum class Counter : int {
			Colliders,			//!< 衝突判定に加わった有効なCollider
			BroadPairs,			//!< 大まかな判定で調べた組
			NarrowCandidates,	//!< 詳細な判定へ進んだ組
			Contacts,			//!< 実際に接触していた組
			Raycasts,			//!< レイの本数
			RaycastTargets,		//!< レイが形状まで調べたColliderの数（全レイの合計）
			DrawCalls,			//!< DrawIndexedの回数（影の地図・深度の下描きへ描いた分を含む）
			ShadowDrawCalls,	//!< そのうち、影の地図（平行光源・照明）へ描いた回数
			PrepassDrawCalls,	//!< そのうち、深度の下描き（カメラから見た深度だけ）へ描いた回数
			//! 画面（影の地図では、その地図に映る範囲）の外にあって、描かなかった物の数
			CulledOutOfView,
			CulledTooSmall,		//!< 画面上で小さすぎて、描かなかった物の数（描画設定）
			Count				//!< 回数の種類の数
		};
		//! GPUが描くのに掛かった時間の区切り（Game::Draw の中の順）。
		enum class GpuSection : int {
			Shadow,		//!< 影の地図（平行光源と、照明ごと）
			Scene,		//!< 本番の描画（画面の消去と全Component）
			UI,			//!< ImGui
			Count		//!< 区切りの数
		};
		static constexpr int GpuSectionCount = static_cast<int>(GpuSection::Count);	//!< GPUの時間の区切りの数
		static constexpr int SectionCount = static_cast<int>(Section::Count);		//!< 処理の区切りの数
		static constexpr int CounterCount = static_cast<int>(Counter::Count);		//!< 数える回数の種類の数

		//! 集計（平均・95%の値・最大）。時間はミリ秒、回数は1フレームあたり。
		struct Summary {
			double Average = 0.0;		//!< 平均
			double Percentile95 = 0.0;	//!< 小さい方から数えて95%の位置の値
			double Max = 0.0;			//!< 最大
		};

		//  ただ1つのインスタンスを返す。
		//! @return ただ1つのインスタンス
		static FrameProfiler& Instance();

		//! 時間を測るかを設定する。
		//! @param [in] enabled trueで時間を測る
		void SetEnabled(bool enabled) noexcept { m_isEnabled = enabled; }
		//! 時間を測っているかを返す。
		//! @retval true  測っている
		//! @retval false 測っていない（回数だけ数える）
		bool IsEnabled() const noexcept { return m_isEnabled; }

		//  フレームの最初に1回呼ぶ（Game::RunFrame）。
		void BeginFrame() noexcept;
		//  フレームの最後に1回呼ぶ（Game::RunFrame）。
		void EndFrame();
		//  区切りの時間を測り始める。
		//! @param [in] section 測る区切り
		void Begin(Section section) noexcept;
		//  区切りの時間を測り終え、このフレームの分へ足す。
		//! @param [in] section 測る区切り
		void End(Section section) noexcept;
		//! 回数を数える。
		//! @param [in] counter 数える回数の種類
		//! @param [in] amount  足す数
		void Add(Counter counter, std::uint32_t amount = 1) noexcept {
			m_currentCounters[static_cast<std::size_t>(counter)] += amount;
		}

		//  集計を空にして記録を始める。
		void StartRecording();
		//! 記録を止める。
		void StopRecording() noexcept { m_isRecording = false; }
		//! 記録したフレームの数を返す。
		//! @return 記録したフレームの数
		std::size_t GetSampleCount() const noexcept { return m_frameIntervals.size(); }

		//  区切りの時間を集計する。
		//! @param [in] section 集計する区切り
		//! @return 集計（ミリ秒）
		Summary GetSectionSummary(Section section) const;
		//  Present（垂直同期の待ち）を除いた、CPUが働いた時間の合計を集計する。
		//! @return 集計（ミリ秒）
		Summary GetWorkSummary() const;
		//  フレームの始まりから次の始まりまでの間隔を集計する。
		//! @return 集計（ミリ秒）
		Summary GetFrameIntervalSummary() const;
		//! 画面へ出し終えた時刻（Presentから戻った時刻）の間隔を返す。
		//! @detail 垂直同期を待っている時は、絵が画面に出ていた長さの目安になる。
		//! フレームの始まりの間隔がそろっていても、こちらが不ぞろいなら、動きはカクついて見える（60コマを144Hzの画面へ出す時など）。
		//! @return 記録中の間隔（ミリ秒）の並び
		const std::vector<double>& GetPresentIntervals() const noexcept { return m_presentIntervals; }
		//! 直前の2回の「画面へ出し終えた時刻」の間隔を返す。
		//! @detail 記録中でなくても測る。
		//! @return 間隔（ミリ秒）。まだ2回出していなければ0
		double GetLastPresentInterval() const noexcept { return m_lastPresentInterval; }
		//  回数を集計する。
		//! @param [in] counter 集計する回数の種類
		//! @return 集計（1フレームあたり）
		Summary GetCounterSummary(Counter counter) const;
		//! 直前に終わったフレームの回数を返す。
		//! @detail エディタの「描画設定」の窓が、設定を変えた効果をその場で見せるのに使う。
		//! @param [in] counter 回数の種類
		//! @return 直前に終わったフレームの回数
		std::uint32_t GetLastCounter(Counter counter) const noexcept {
			return m_lastCounters[static_cast<std::size_t>(counter)];
		}

		//  GPUの時間を1フレーム分足す。
		//! @param [in] milliseconds          区切りごとのGPUの時間（ミリ秒）
		//! @param [in] occlusionMilliseconds 本番の描画のうち、深度の下描きと環境光の遮蔽（SSAO）の計算に掛かった分（使わなかったフレームは0）
		void AddGpuSample(const std::array<double, GpuSectionCount>& milliseconds, double occlusionMilliseconds = 0.0);
		//! 記録したGPUの時間の数を返す。
		//! @return 記録したGPUの時間の数（フレームの数）
		std::size_t GetGpuSampleCount() const noexcept { return m_gpuSamples.size(); }
		//  GPUの時間を区切りごとに集計する。
		//! @param [in] section 集計する区切り
		//! @return 集計（ミリ秒）
		Summary GetGpuSummary(GpuSection section) const;
		//  3つの区切りを足した、GPUの1フレームの時間を集計する。
		//! @return 集計（ミリ秒）
		Summary GetGpuTotalSummary() const;
		//  本番の描画のうち、深度の下描きと環境光の遮蔽の計算に掛かった時間を集計する。
		//! @return 集計（ミリ秒）。GetGpuTotalSummaryには二重に足さない
		Summary GetGpuOcclusionSummary() const;

		//  起動時の読み込みの時間を足す。同じ名前は足し合わせる。
		//! @param [in] label        読み込みの名前
		//! @param [in] milliseconds 掛かった時間（ミリ秒）
		void AddStartupTime(const char* label, double milliseconds);
		//! 起動時の読み込みの時間を返す。
		//! @return 名前と時間（ミリ秒）の組の並び（足した順）
		const std::vector<std::pair<std::string, double>>& GetStartupTimes() const noexcept { return m_startupTimes; }

		//  処理の区切りの表示名を返す。
		//! @param [in] section 区切り
		//! @return 表示名。知らない値なら"?"
		static const char* GetSectionName(Section section) noexcept;
		//  回数の種類の表示名を返す。
		//! @param [in] counter 回数の種類
		//! @return 表示名。知らない値なら"?"
		static const char* GetCounterName(Counter counter) noexcept;
		//  GPUの時間の区切りの表示名を返す。
		//! @param [in] section 区切り
		//! @return 表示名。知らない値なら"?"
		static const char* GetGpuSectionName(GpuSection section) noexcept;

	private:
		//! 時間を測る時計。
		using Clock = std::chrono::steady_clock;
		FrameProfiler() = default;
		//  値の並びから、平均・95%の値・最大を求める。
		//! @param [in] values 値の並び（並べ替えるので値で受け取る）
		//! @return 集計。空なら全部0
		static Summary Summarize(std::vector<double> values);

		bool m_isEnabled = false;										//!< 時間を測るか
		bool m_isRecording = false;										//!< 記録中か
		bool m_hasFrameStart = false;									//!< m_frameStartが使えるか
		Clock::time_point m_frameStart{};								//!< このフレームの始まりの時刻
		double m_lastFrameInterval = 0.0;								//!< 前のフレームの始まりからの間隔（ミリ秒）
		std::array<Clock::time_point, SectionCount> m_sectionStart{};	//!< 区切りごとの、測り始めた時刻
		std::array<double, SectionCount> m_currentSections{};			//!< このフレームの、区切りごとの時間（ミリ秒）
		std::array<std::uint32_t, CounterCount> m_currentCounters{};	//!< このフレームの回数
		std::array<std::uint32_t, CounterCount> m_lastCounters{};		//!< 直前に終わったフレームの回数
		std::vector<std::array<double, SectionCount>> m_sectionSamples;	//!< 記録した、フレームごとの区切りの時間
		std::vector<std::array<std::uint32_t, CounterCount>> m_counterSamples;	//!< 記録した、フレームごとの回数
		std::vector<double> m_frameIntervals;							//!< 記録した、フレームの始まりの間隔（ミリ秒）
		bool m_hasPresentEnd = false;									//!< m_presentEndが使えるか
		Clock::time_point m_presentEnd{};								//!< 前に画面へ出し終えた時刻
		double m_lastPresentInterval = 0.0;								//!< 直前の2回の、画面へ出し終えた時刻の間隔（ミリ秒）
		std::vector<double> m_presentIntervals;							//!< 記録した、画面へ出し終えた時刻の間隔（ミリ秒）
		std::vector<std::array<double, GpuSectionCount>> m_gpuSamples;	//!< 記録した、フレームごとのGPUの時間（ミリ秒）
		std::vector<double> m_gpuOcclusionSamples;						//!< 記録した、深度の下描きとSSAOのGPUの時間（ミリ秒）
		std::vector<std::pair<std::string, double>> m_startupTimes;		//!< 起動時の読み込みの名前と時間（ミリ秒）
	};

	//! 囲んだ範囲の時間を、起動時の読み込みの時間として足す（FrameProfiler::AddStartupTime）。
	class ScopedStartupTimer {
	public:
		//! 測り始める。
		//! @param [in] label 読み込みの名前。文字列は、このオブジェクトより長く残る物を渡す
		explicit ScopedStartupTimer(const char* label) noexcept
			: m_label(label), m_start(std::chrono::steady_clock::now()) {
		}
		//! 測り終え、FrameProfilerへ足す。
		~ScopedStartupTimer() {
			FrameProfiler::Instance().AddStartupTime(m_label,
				std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_start).count());
		}
		ScopedStartupTimer(const ScopedStartupTimer&) = delete;
		ScopedStartupTimer& operator=(const ScopedStartupTimer&) = delete;
	private:
		const char* m_label;							//!< 読み込みの名前
		std::chrono::steady_clock::time_point m_start;	//!< 測り始めた時刻
	};

	//! 囲んだ範囲の時間を、FrameProfilerの1つの区切りとして測る。
	class ScopedProfileSection {
	public:
		//! 区切りの時間を測り始める。
		//! @param [in] section 測る区切り
		explicit ScopedProfileSection(FrameProfiler::Section section) noexcept
			: m_section(section) {
			FrameProfiler::Instance().Begin(m_section);
		}
		//! 区切りの時間を測り終える。
		~ScopedProfileSection() {
			FrameProfiler::Instance().End(m_section);
		}
		ScopedProfileSection(const ScopedProfileSection&) = delete;
		ScopedProfileSection& operator=(const ScopedProfileSection&) = delete;
	private:
		FrameProfiler::Section m_section;	//!< 測る区切り
	};
} // namespace Engine
