#include "PerfProbe.h"

#include "../../../Engine/Renderer/GraphicsSettings.h"
#include "../../../Engine/Renderer/Renderer.h"
#include "../../../Engine/Utility/DebugUI.h"

#include <cmath>
#include <cstdio>
#include <cwchar>
#include <fstream>
#include <utility>

#include "../EnemyVision/EnemyVision.h"
#include "../PlayerController/PlayerController.h"
#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Utility/CommonTypes.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../Utility/DiagnosticRun.h"
#include "../../../Engine/Utility/FrameProfiler.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr const wchar_t* PerfArgument = L"--perf";
			constexpr const char* ResultFileName = "perf_result.txt";
			// 段階の長さ（ゲーム時間の秒）。慣らしは読み込み直後の揺れを集計へ入れないため。
			constexpr float WarmupSeconds = 2.0f;
			constexpr float IdleSeconds = 10.0f;
			constexpr float WalkSeconds = 10.0f;
			// 歩く段階で、入力の向きが1周する秒数（歩き90で半径約57の円を描く）。
			constexpr float WalkCircleSeconds = 4.0f;

			std::string Format(const char* format, double a, double b = 0.0, double c = 0.0)
			{
				char buffer[256];
				std::snprintf(buffer, sizeof(buffer), format, a, b, c);
				return buffer;
			}
		}

		bool PerfProbe::IsRequested() noexcept
		{
			const wchar_t* commandLine = GetCommandLineW();
			return commandLine && std::wcsstr(commandLine, PerfArgument) != nullptr;
		}

		PerfProbe::PerfProbe(PlayerController* playerControl, std::vector<EnemyVision*> enemyVisions) noexcept
			: m_playerControl(playerControl),
			m_enemyVisions(std::move(enemyVisions))
		{
		}

		void PerfProbe::Init()
		{
			if (!m_playerControl) {
				Game::Utility::DiagnosticRun::Abort("性能の計測には主人公の操作が必要です。");
				SetActive(false);
				return;
			}
			// 計測の途中で見つかって捕まると、操作が止まって「歩く」段階の負荷が変わってしまう。
			// 鬼は巡回させたまま（足音を聞けば調べにも来る）、主人公だけを見えない扱いにする。
			for (EnemyVision* vision : m_enemyVisions) {
				if (vision) {
					vision->SetTarget(nullptr);
				}
			}
			// 手で触った入力を読まず、主人公は止まった入力から始める。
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
			{
				int atlasWidth = 0;
				int atlasHeight = 0;
				Engine::DebugUI::GetFontAtlasSize(atlasWidth, atlasHeight);
				m_lines.push_back(Format("文字の画像: %.0f x %.0f 画素（GPUで約 %.0f MB）",
					static_cast<double>(atlasWidth), static_cast<double>(atlasHeight),
					static_cast<double>(atlasWidth) * static_cast<double>(atlasHeight) * 4.0 / (1024.0 * 1024.0)));
			}
			m_lines.push_back(Engine::Renderer::IsVSyncEnabled()
				? "垂直同期あり（60FPSで待つ。フレームの間隔は16.67msになる）"
				: "垂直同期なし（待たない。フレームの間隔が、1フレームに掛かる本当の時間）");
			Engine::LogInfo("性能の計測を開始します。");
		}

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
			const auto work = profiler.GetWorkSummary();
			m_lines.push_back(Format("CPUが働いた時間（画面へ出すのを除く。ms）: 平均 %.3f / 95%% %.3f / 最大 %.3f", work.Average, work.Percentile95, work.Max));
			m_lines.push_back("処理ごとの時間（ms）: 平均 / 95% / 最大");
			for (int index = 0; index < Engine::FrameProfiler::SectionCount; ++index) {
				const Section section = static_cast<Section>(index);
				const auto summary = profiler.GetSectionSummary(section);
				m_lines.push_back(std::string("  ") + Engine::FrameProfiler::GetSectionName(section) +
					Format(": %.3f / %.3f / %.3f", summary.Average, summary.Percentile95, summary.Max));
			}
			// GPUが描くのに掛かった時間。測れたフレームだけの集計（結果が数フレーム遅れて出るので、フレーム数は少し少ない）。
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
				? "計測の終わりまで操作できた（捕まっていない）"
				: "計測の途中で操作が止まった（捕まった・クリアした）");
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
