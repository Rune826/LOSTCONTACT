//! @file PerfProbe.cpp
//! @brief PerfProbeコンポーネントの実装

#include "PerfProbe.h"

#include "../../../Engine/Renderer/GraphicsSettings/GraphicsSettings.h"
#include "../../../Engine/Renderer/Renderer.h"
#include "../../../Engine/Utility/ImGuiSystem/ImGuiSystem.h"

#include <cmath>
#include <cstdio>
#include <cwchar>
#include <fstream>
#include <utility>

#include "../EnemyVision/EnemyVision.h"
#include "../PlayerCamera/PlayerCamera.h"
#include "../PlayerController/PlayerController.h"
#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Utility/CommonTypes.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../Utility/DiagnosticRun/DiagnosticRun.h"
#include "../../../Engine/Utility/FrameProfiler/FrameProfiler.h"
#include "../../../Engine/Utility/LaunchOptions/LaunchOptions.h"

namespace Game {
	namespace Component {
		namespace {
			//! この計測を始める起動引数。
			constexpr const wchar_t* PerfArgument = L"--perf";
			//! 結果を書くファイルの名前（実行フォルダ）。
			constexpr const char* ResultFileName = "perf_result.txt";
			//! 慣らしの段階の長さ（ゲーム時間の秒）。
			//! @detail 慣らしは読み込み直後の揺れを集計へ入れないため。
			constexpr float WarmupSeconds = 2.0f;
			constexpr float IdleSeconds = 10.0f;	//!< 止まって計測する段階の長さ（ゲーム時間の秒）
			constexpr float WalkSeconds = 10.0f;	//!< 歩いて計測する段階の長さ（ゲーム時間の秒）
			//! 歩く段階で、入力の向きが1周する秒数（歩き90で半径約57の円を描く）。
			constexpr float WalkCircleSeconds = 4.0f;

			//----------------------------------------------------------------------------
			//! printfの書式で、数を3つまで埋めた文字列を作る。
			//! @detail 結果は256バイトまで。それより長い分は切り捨てる。
			//! @param [in] format printfの書式。埋める数はdoubleで渡す
			//! @param [in] a      1つ目の数
			//! @param [in] b      2つ目の数
			//! @param [in] c      3つ目の数
			//! @return 作った文字列
			//----------------------------------------------------------------------------
			std::string Format(const char* format, double a, double b = 0.0, double c = 0.0)
			{
				char buffer[256];
				std::snprintf(buffer, sizeof(buffer), format, a, b, c);
				return buffer;
			}
		}

		//----------------------------------------------------------------------------
		//! 起動引数に `--perf` があるかを返す。
		//----------------------------------------------------------------------------
		bool PerfProbe::IsRequested() noexcept
		{
			return Engine::LaunchOptions::Has(PerfArgument);
		}

		//----------------------------------------------------------------------------
		//! Playerの操作と、全てのEnemyの視界を受け取って作る。
		//----------------------------------------------------------------------------
		PerfProbe::PerfProbe(PlayerController* playerControl, std::vector<EnemyVision*> enemyVisions) noexcept
			: m_playerControl(playerControl),
			m_enemyVisions(std::move(enemyVisions))
		{
		}

		//----------------------------------------------------------------------------
		//! 計測の準備をし、結果の頭に、ビルド・場所・描画設定・GPU・画面の情報を書く。
		//! @detail Playerの操作が無ければ、診断の実行を止めてこのコンポーネントを止める。
		//! EnemyからPlayerを見えない扱いにし、手で触った入力を止め、FrameProfilerを有効にする。
		//----------------------------------------------------------------------------
		void PerfProbe::Init()
		{
			if (!m_playerControl) {
				Game::Utility::DiagnosticRun::Abort("性能の計測には主人公の操作が必要です。");
				SetActive(false);
				return;
			}
			// 計測の途中で見つかって撃たれ、倒れると、操作が止まって「歩く」段階の負荷が変わってしまう。
			// Enemyは巡回させたまま（足音を聞けば調べにも来る）、Playerだけを見えない扱いにする。
			for (EnemyVision* vision : m_enemyVisions) {
				if (vision) {
					vision->SetTarget(nullptr);
				}
			}
			// 手で触った入力を読まず、Playerは止まった入力から始める。
			Engine::Manager::InputManager::Instance().SetDeviceInputBlocked(true);
			m_playerControl->SetScriptedInput(0.0f, 0.0f, false, true);
			Engine::FrameProfiler::Instance().SetEnabled(true);
#ifdef _DEBUG
			m_lines.push_back("性能の計測（Debugビルド。最適化なしなので、比べる時はReleaseの結果を使う）");
#else
			m_lines.push_back("性能の計測（Releaseビルド）");
#endif
			m_lines.push_back("場所: 企画書のステージ。鬼3体は巡回（主人公は見えない扱い。足音は聞く）、消音、手で触った入力は読まない");
			m_lines.push_back(Engine::GraphicsSettings::Instance().Describe());
			m_lines.push_back("GPU: " + Engine::Renderer::GetAdapterName());
			// 描く大きさと画面への出し方。
			// 既定は 1280×720 の窓。--display= を付けると、その出し方と画面の大きさで測る。
			m_lines.push_back(Format("描く大きさ: %.0f x %.0f 画素",
				static_cast<double>(Engine::Application::GetScreenWidth()), static_cast<double>(Engine::Application::GetScreenHeight())) +
				"（" + Engine::GraphicsSettings::GetDisplayModeLabel(Engine::Application::GetDisplayMode()) + "）");
			{
				int atlasWidth = 0;
				int atlasHeight = 0;
				Engine::ImGuiSystem::GetFontAtlasSize(atlasWidth, atlasHeight);
				m_lines.push_back(Format("文字の画像: %.0f x %.0f 画素（GPUで約 %.0f MB）",
					static_cast<double>(atlasWidth), static_cast<double>(atlasHeight),
					static_cast<double>(atlasWidth) * static_cast<double>(atlasHeight) * 4.0 / (1024.0 * 1024.0)));
			}
			m_refreshRate = Engine::Renderer::GetDisplayRefreshRate();
			m_lines.push_back(Engine::Renderer::IsVSyncEnabled()
				? Format("垂直同期あり（画面は %.2f Hz ＝ %.2f ms ごとに絵が替わる）", m_refreshRate, 1000.0 / m_refreshRate)
				: "垂直同期なし（待たない。フレームの間隔が、1フレームに掛かる本当の時間）");
			Engine::LogInfo("性能の計測を開始します。");
		}

		//----------------------------------------------------------------------------
		//! 段階の時間を進め、段階の切れ目で記録を始める・止めて集計する。
		//! @detail 歩く段階では、入力の向きを回してPlayerを円に歩かせ、カメラの見かけの速さも記録する。
		//! 歩く段階が終わったら、結果を書いてゲームを閉じる。
		//----------------------------------------------------------------------------
		void PerfProbe::LateUpdate(float deltaTime)
		{
			if (m_phase == Phase::Done || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			Engine::FrameProfiler& profiler = Engine::FrameProfiler::Instance();
			m_phaseTime += deltaTime;
			switch (m_phase) {
			case Phase::Warmup:
				if (m_phaseTime >= WarmupSeconds) {
					m_phase = Phase::Idle;
					m_phaseTime = 0.0f;
					profiler.StartRecording();
				}
				break;
			case Phase::Idle:
				if (m_phaseTime >= IdleSeconds) {
					profiler.StopRecording();
					AppendSummary("止まっている（10秒）");
					m_phase = Phase::Walk;
					m_phaseTime = 0.0f;
					profiler.StartRecording();
				}
				break;
			case Phase::Walk: {
				RecordApparentCameraSpeed();
				// 入力の向きを回して、開始地点の近くで円を描いて歩く（壁に当たれば押し戻しも起きる）。
				const float angle = m_phaseTime / WalkCircleSeconds * 2.0f * Engine::PI;
				m_playerControl->SetScriptedInput(std::cos(angle), std::sin(angle), false, true);
				if (m_phaseTime >= WalkSeconds) {
					profiler.StopRecording();
					AppendSummary("円を描いて歩く（10秒）");
					Finish();
				}
				break;
			}
			case Phase::Done:
				break;
			}
		}

		//----------------------------------------------------------------------------
		//! Playerの操作と入力を元に戻し、FrameProfilerを止めて、参照を手放す。
		//----------------------------------------------------------------------------
		void PerfProbe::Uninit()
		{
			if (m_playerControl) {
				m_playerControl->ClearScriptedInput();
			}
			Engine::Manager::InputManager::Instance().SetDeviceInputBlocked(false);
			Engine::FrameProfiler::Instance().StopRecording();
			Engine::FrameProfiler::Instance().SetEnabled(false);
			m_playerControl = nullptr;
			m_enemyVisions.clear();
		}

		//----------------------------------------------------------------------------
		//! カメラの「見かけの速さ」（1コマで動いた量 ÷ その絵が画面に出ていた長さ）を1つ記録する。
		//! @detail 動いているPlayerCameraが無い時は何もしない。カメラの位置を2コマ分覚えるまでは、速さを記録しない。
		//----------------------------------------------------------------------------
		void PerfProbe::RecordApparentCameraSpeed()
		{
			// このコマで分かるのは、「1つ前のコマの絵」が「2つ前のコマの絵」から替わるまでの長さ
			// （画面へ出し終えた時刻の間隔）。
			// その間にカメラが動いた量（1つ前の位置 − 2つ前の位置）を、その長さで割る。
			// 全部のコマで同じ値なら、動きは滑らかに見える。
			const PlayerCamera* camera = PlayerCamera::GetActive();
			if (!camera) {
				return;
			}
			const Engine::Vector3 position = camera->GetViewPosition();
			double interval = Engine::FrameProfiler::Instance().GetLastPresentInterval();
			// 垂直同期を待っている時、絵が実際に替わるのは「絵が替わる間隔」の整数倍の時刻だけ。
			// 測った間隔（戻って来た時刻の差。少し揺れる）を、その整数倍へ直す。
			if (Engine::Renderer::IsVSyncEnabled() && m_refreshRate > 0.0) {
				const double period = 1000.0 / m_refreshRate;
				interval = (std::max)(1.0, std::round(interval / period)) * period;
			}
			if (m_viewPositionCount >= 2 && interval > 0.0) {
				m_apparentSpeeds.push_back(
					static_cast<double>(Engine::Vector3::Distance(m_previousViewPosition, m_olderViewPosition)) / (interval / 1000.0));
			}
			m_olderViewPosition = m_previousViewPosition;
			m_previousViewPosition = position;
			++m_viewPositionCount;
		}

		//----------------------------------------------------------------------------
		//! 記録した段階の集計を、結果の行へ足す。
		//! @detail フレームの間隔・画面へ出した間隔・カメラの見かけの速さ（歩く段階だけ）・CPUの時間・処理ごとの時間・
		//! GPUの時間・1フレームあたりの回数を、この順に足す。カメラの見かけの速さの記録は、足したら空にする。
		//----------------------------------------------------------------------------
		void PerfProbe::AppendSummary(const char* title)
		{
			const Engine::FrameProfiler& profiler = Engine::FrameProfiler::Instance();
			using Section = Engine::FrameProfiler::Section;
			using Counter = Engine::FrameProfiler::Counter;
			m_lines.push_back("");
			m_lines.push_back(std::string("[") + title + "] " +
				Format("%.0f フレーム", static_cast<double>(profiler.GetSampleCount())));
			const auto interval = profiler.GetFrameIntervalSummary();
			m_lines.push_back(Format("フレームの間隔（ms）: 平均 %.2f / 95%% %.2f / 最大 %.2f", interval.Average, interval.Percentile95, interval.Max));
			// 画面へ出した間隔。
			// 垂直同期を待っている時は、画面の「絵が替わる間隔」の何回ぶんだったかも数える（全部同じ回数なら、そろっている）。
			{
				const std::vector<double>& presents = profiler.GetPresentIntervals();
				if (!presents.empty()) {
					double total = 0.0;
					for (const double value : presents) {
						total += value;
					}
					const double average = total / static_cast<double>(presents.size());
					double squared = 0.0;
					for (const double value : presents) {
						squared += (value - average) * (value - average);
					}
					const double deviation = std::sqrt(squared / static_cast<double>(presents.size()));
					m_lines.push_back(Format("画面へ出した間隔（ms）: 平均 %.2f / ばらつき（標準偏差） %.2f（平均の %.0f%%）",
						average, deviation, average > 0.0 ? deviation / average * 100.0 : 0.0));
					if (Engine::Renderer::IsVSyncEnabled() && m_refreshRate > 0.0) {
						const double period = 1000.0 / m_refreshRate;
						int counts[5] = {};
						for (const double value : presents) {
							const int periods = static_cast<int>(std::lround(value / period));
							++counts[(std::min)((std::max)(periods, 0), 4)];
						}
						std::string text = "  絵が替わる間隔の何回ぶん画面に出ていたか（コマの数）:";
						static constexpr const char* Labels[5] = { " 1回未満 ", " / 1回 ", " / 2回 ", " / 3回 ", " / 4回以上 " };
						for (int index = 0; index < 5; ++index) {
							text += Labels[index] + std::to_string(counts[index]);
						}
						m_lines.push_back(text);
					}
				}
			}
			// カメラの見かけの速さ（歩く段階だけ）。
			if (!m_apparentSpeeds.empty()) {
				double total = 0.0;
				for (const double value : m_apparentSpeeds) {
					total += value;
				}
				const double average = total / static_cast<double>(m_apparentSpeeds.size());
				double squared = 0.0;
				for (const double value : m_apparentSpeeds) {
					squared += (value - average) * (value - average);
				}
				const double deviation = std::sqrt(squared / static_cast<double>(m_apparentSpeeds.size()));
				// 隣り合うコマの速さの差（平均）。
				// カメラが実際に速さを変えた分（壁を避けて寄る・離れる）は小さくしか効かず、コマごとの引っ掛かりがよく出る。
				double stepTotal = 0.0;
				for (std::size_t index = 1; index < m_apparentSpeeds.size(); ++index) {
					stepTotal += std::abs(m_apparentSpeeds[index] - m_apparentSpeeds[index - 1]);
				}
				const double step = m_apparentSpeeds.size() > 1 ? stepTotal / static_cast<double>(m_apparentSpeeds.size() - 1) : 0.0;
				m_lines.push_back(Format("カメラの見かけの速さ（1コマで動いた量 ÷ 画面に出ていた長さ。毎秒）: 平均 %.1f / ばらつき（標準偏差） %.1f（平均の %.0f%%）",
					average, deviation, average > 0.0 ? deviation / average * 100.0 : 0.0));
				m_lines.push_back(Format("  隣のコマとの速さの差（カクつきの目安）: 平均 %.2f（平均の速さの %.1f%%）",
					step, average > 0.0 ? step / average * 100.0 : 0.0));
				m_apparentSpeeds.clear();
			}
			const auto work = profiler.GetWorkSummary();
			m_lines.push_back(Format("CPUが働いた時間（画面へ出すのを除く。ms）: 平均 %.3f / 95%% %.3f / 最大 %.3f", work.Average, work.Percentile95, work.Max));
			m_lines.push_back("処理ごとの時間（ms）: 平均 / 95% / 最大");
			for (int index = 0; index < Engine::FrameProfiler::SectionCount; ++index) {
				const Section section = static_cast<Section>(index);
				const auto summary = profiler.GetSectionSummary(section);
				m_lines.push_back(std::string("  ") + Engine::FrameProfiler::GetSectionName(section) +
					Format(": %.3f / %.3f / %.3f", summary.Average, summary.Percentile95, summary.Max));
			}
			// GPUが描くのに掛かった時間。測れたフレームだけの集計
			// （結果が数フレーム遅れて出るので、フレーム数は少し少ない）。
			using GpuSection = Engine::FrameProfiler::GpuSection;
			if (profiler.GetGpuSampleCount() > 0) {
				const auto gpuTotal = profiler.GetGpuTotalSummary();
				m_lines.push_back(Format("GPUが描くのに掛かった時間（ms。%.0f フレーム）: ", static_cast<double>(profiler.GetGpuSampleCount())) +
					Format("平均 %.3f / 95%% %.3f / 最大 %.3f", gpuTotal.Average, gpuTotal.Percentile95, gpuTotal.Max));
				for (int index = 0; index < Engine::FrameProfiler::GpuSectionCount; ++index) {
					const GpuSection section = static_cast<GpuSection>(index);
					const auto summary = profiler.GetGpuSummary(section);
					m_lines.push_back(std::string("  ") + Engine::FrameProfiler::GetGpuSectionName(section) +
						Format(": %.3f / %.3f / %.3f", summary.Average, summary.Percentile95, summary.Max));
					if (section == GpuSection::Scene) {
						// 本番の描画の内訳（合計には二重に足さない）。
						const auto occlusion = profiler.GetGpuOcclusionSummary();
						m_lines.push_back(std::string("    うち、深度の下描きと環境光の遮蔽（SSAO）") +
							Format(": %.3f / %.3f / %.3f", occlusion.Average, occlusion.Percentile95, occlusion.Max));
					}
				}
			}
			else {
				m_lines.push_back("GPUが描くのに掛かった時間: 測れなかった");
			}
			m_lines.push_back("1フレームあたりの回数: 平均 / 最大");
			for (int index = 0; index < Engine::FrameProfiler::CounterCount; ++index) {
				const Counter counter = static_cast<Counter>(index);
				const auto summary = profiler.GetCounterSummary(counter);
				m_lines.push_back(std::string("  ") + Engine::FrameProfiler::GetCounterName(counter) +
					Format(": %.1f / %.0f", summary.Average, summary.Max));
			}
		}

		//----------------------------------------------------------------------------
		//! 起動の内訳と、最後まで操作できたかを足して `perf_result.txt` へ書き、ゲームを閉じる。
		//! @detail 書き込めなければエラーを出す。閉じるのは、通常の終了と同じく窓へWM_CLOSEを送って行う。
		//----------------------------------------------------------------------------
		void PerfProbe::Finish()
		{
			m_phase = Phase::Done;
			m_lines.push_back("");
			m_lines.push_back("起動の内訳（ms。読み込みは、同じ名前の分を足した合計）");
			for (const auto& entry : Engine::FrameProfiler::Instance().GetStartupTimes()) {
				m_lines.push_back(std::string("  ") + entry.first + Format(": %.0f", entry.second));
			}
			m_lines.push_back("");
			m_lines.push_back(m_playerControl->IsControlEnabled()
				? "計測の終わりまで操作できた（倒れていない）"
				: "計測の途中で操作が止まった（倒れた・クリアした）");
			std::ofstream file(ResultFileName, std::ios::binary | std::ios::trunc);
			if (file) {
				for (const std::string& line : m_lines) {
					file << line << "\n";
				}
			}
			else {
				Engine::LogError("perf_result.txt を書き込めませんでした。");
			}
			Engine::LogInfo("性能の計測を終えました（perf_result.txt）。");
			// 通常の終了と同じ経路で閉じる（WM_CLOSE → WM_DESTROY → メッセージループの終了）。
			PostMessage(Engine::Application::GetWindowHandle(), WM_CLOSE, 0, 0);
		}
	} // namespace Component
} // namespace Game
