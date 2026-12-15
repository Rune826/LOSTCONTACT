//! @file Game.cpp
//! @brief Gameの実装

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <utility>
#include <vector>
#include "Game.h"
#include "../FrameTime.h"
#include "../GamePause.h"
#include "../UserSettings/UserSettings.h"
#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Editor/SceneEditor/SceneEditor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Renderer/AmbientOcclusionRenderer/AmbientOcclusionRenderer.h"
#include "../../../Engine/Renderer/GpuTimer/GpuTimer.h"
#include "../../../Engine/Renderer/PostProcessRenderer/PostProcessRenderer.h"
#include "../../../Engine/Renderer/GraphicsSettings/GraphicsSettings.h"
#include "../../../Engine/Renderer/Renderer.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../../Engine/Utility/DirectInput.h"
#include "../../../Engine/Utility/DisplayPacer.h"
#include "../../../Engine/Utility/ImGuiSystem/ImGuiSystem.h"
#include "../../../Engine/Utility/LaunchOptions/LaunchOptions.h"
#include "../../../Engine/Utility/FpsController.h"
#include "../../../Engine/Utility/FrameProfiler/FrameProfiler.h"
#include "../../../Engine/Utility/FrameRateLimit.h"
#include "../../Manager/NavigationManager/NavigationManager.h"
#include "../../Manager/SceneManager/SceneManager.h"
#include "../../UI/OptionsScreen/OptionsScreen.h"
#include "../../Utility/DiagnosticRun/DiagnosticRun.h"
#include "../../../Engine/Manager/AnimationManager/AnimationManager.h"
#include "../../../Engine/Manager/ModelManager/ModelManager.h"
#include "../../../Engine/Manager/ShaderManager/ShaderManager.h"
#include "../../../Engine/Manager/TextureManager/TextureManager.h"
#include "../../../Engine/Manager/EffectManager/EffectManager.h"
#include "../../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../../Engine/Manager/GameObjectManager/GameObjectManager.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Manager/AudioManager/AudioManager.h"

using namespace Engine;
using namespace Engine::Manager;
using namespace Game::Manager;

namespace Game {
	namespace {
		//! 起動を始めた時刻（起動の内訳を出すために覚える）。
		std::chrono::steady_clock::time_point s_startupBegin{};

		//----------------------------------------------------------------------------
		//! 起動引数 `--fps=N`（1〜1000）の N を読む。
		//! @detail 付けると、画面のリフレッシュレートに合わせるのをやめ、毎秒 N コマになるよう待つ
		//! （コマの数で動きが変わらない事を確かめる時に使う）。
		//! 起動した後は、シーンエディタのツールバーでも変えられる（→ Engine::FrameRateLimit）。
		//! @return 毎秒のコマの数。無い・範囲の外なら0
		//----------------------------------------------------------------------------
		int ReadRequestedFps() noexcept
		{
			const std::optional<std::wstring> text = LaunchOptions::GetValue(L"--fps=");
			if (!text) {
				return 0;
			}
			const long value = std::wcstol(text->c_str(), nullptr, 10);
			return value >= FrameRateLimit::MinimumFps && value <= FrameRateLimit::MaximumFps ? static_cast<int>(value) : 0;
		}

		//----------------------------------------------------------------------------
		//! 起動引数 `--display=windowed` / `borderless` / `fullscreen` で選んだ画面への出し方を読む。
		//! @param [in,out] mode 選んだ出し方を入れる。無ければ書き換えない
		//! @retval true  起動引数で選んであった
		//! @retval false 選んでいなかった
		//----------------------------------------------------------------------------
		bool ReadRequestedDisplayMode(DisplayMode& mode) noexcept
		{
			if (LaunchOptions::Has(L"--display=windowed")) {
				mode = DisplayMode::Windowed;
				return true;
			}
			if (LaunchOptions::Has(L"--display=borderless")) {
				mode = DisplayMode::Borderless;
				return true;
			}
			if (LaunchOptions::Has(L"--display=fullscreen")) {
				mode = DisplayMode::Fullscreen;
				return true;
			}
			return false;
		}

		//----------------------------------------------------------------------------
		//! 画面への出し方を、描画設定の値に合わせる。
		//! @detail 毎フレーム、BackBufferの作り直しより前に呼ぶ。
		//! 変わった時：画面を独占していればやめてから、窓の形を変える。大きさの変更はWM_SIZEで届き、同じフレームで作り直される。
		//! フルスクリーンの時：独占していなければ（切り替えた直後・ほかのアプリから戻った時）、窓が前にある間に独占し直す。
		//! 独占できなかった時は、枠の無い窓のまま描き、1秒ほど置いてもう一度試す。
		//----------------------------------------------------------------------------
		void ApplyDisplayMode()
		{
			static int s_fullscreenRetryCountdown = 0;
			constexpr int FullscreenRetryFrames = 60;
			const GraphicsSettings& settings = GraphicsSettings::Instance();
			// 窓の大きさ（窓の時はすぐ置き直す。窓でない時は、次に窓へ戻した時に使う）。出し方を変えるより先に合わせる。
			Application::SetWindowedClientSize(settings.GetWindowWidth(), settings.GetWindowHeight());
			const DisplayMode wanted = settings.GetDisplayMode();
			if (wanted != Application::GetDisplayMode()) {
				if (Renderer::IsExclusiveFullscreen()) {
					Renderer::SetExclusiveFullscreen(false);
				}
				Application::SetDisplayMode(wanted);
				s_fullscreenRetryCountdown = 0;
			}
			if (wanted != DisplayMode::Fullscreen || Application::IsMinimized() ||
				GetForegroundWindow() != Application::GetWindowHandle() || Renderer::IsExclusiveFullscreen()) {
				return;
			}
			if (--s_fullscreenRetryCountdown <= 0 && !Renderer::SetExclusiveFullscreen(true)) {
				s_fullscreenRetryCountdown = FullscreenRetryFrames;
			}
		}

		//----------------------------------------------------------------------------
		//! 遊ぶ人の設定（`Settings/Game.json`）のうち、Engine側が持つ値（明るさ・音量）を渡す。
		//! @detail 毎フレーム呼ぶので、設定画面で変えるとすぐ効く。
		//----------------------------------------------------------------------------
		void ApplyUserSettings()
		{
			const ::Game::UserSettingsData& settings = ::Game::UserSettings::Instance().Get();
			PostProcessRenderer::SetBrightness(settings.Brightness);
			AudioManager::Instance().SetVolumes(settings.MasterVolume, settings.EffectsVolume, settings.AmbienceVolume);
		}

		//! このコマを始めた時刻。出す間隔を決めるのに使う（Engine::DisplayPacer）。
		std::chrono::steady_clock::time_point s_frameBegin{};
		//! このコマで画面へ出す前までに働いた時間（秒）。出す間隔を決めるのに使う（Engine::DisplayPacer）。
		double s_frameWorkSeconds = 0.0;
	}

	//----------------------------------------------------------------------------
	//! GPU、入力、UI、Sceneの順に、後段が必要とする基盤から初期化する。
	//! @detail 描画設定・遊ぶ人の設定・起動引数（コマの速さ・描画の段階・画面への出し方など）を先に読んでから、
	//! Rendererを作る。Rendererを作れなければ、知らせて窓を閉じ、ほかは初期化しない。
	//----------------------------------------------------------------------------
	void Game::Init()
	{
		// GPU、入力、UI、Sceneの順に、後段が必要とする基盤から初期化する。
		// 起動に掛かった時間の内訳を覚える（最初のフレームを描き終えた時に、ログへ出す）。
		s_startupBegin = std::chrono::steady_clock::now();
		// 描画設定。実行フォルダの設定ファイルを読む（無ければ「標準」）。
		// 自己検証とステージの検査は、設定ファイルに左右されないよう読まない。
		// 起動引数 --quality=high / standard / low があれば、その段階にする（設定ファイルより優先。性能を段階ごとに測る時にも使う）。
		if (!LaunchOptions::Has(L"--selftest") && !LaunchOptions::Has(L"--stagecheck")) {
			GraphicsSettings::Instance().Load();
		}
		// 遊ぶ人の設定（明るさ・マウス・視野角・音量。Settings/Game.json）。自己検証・ステージの検査・性能の計測は、
		// 撮った絵と動きが設定に左右されないよう読まない（初めの値で動かす）。コマを進める速さも、計測の時は設定から渡さない。
		const bool isMeasuring = LaunchOptions::Has(L"--selftest") || LaunchOptions::Has(L"--stagecheck") || LaunchOptions::Has(L"--perf");
		if (!isMeasuring) {
			::Game::UserSettings::Instance().SetPersistent(true);
			::Game::UserSettings::Instance().Load();
			GraphicsSettings::Instance().ApplyFrameRateLimit();
		}
		// --perf --uncapped：垂直同期と60FPSの待ちを切って、1フレームに掛かる本当の時間を測る。
		// --gpudebug：Direct3Dのデバッグ層を付ける（使い方の間違いをログへ出す。重くなるので、調べる時だけ）。
		if (LaunchOptions::Has(L"--gpudebug")) {
			Renderer::SetDebugLayerEnabled(true);
		}
		// 描くGPUは、高性能な方（外付けのNVIDIA）。--igpu の時だけ、消費電力の低い方（内蔵GPU）にする（前と比べる時に使う）。
		if (LaunchOptions::Has(L"--igpu")) {
			Renderer::SetHighPerformanceGpuPreferred(false);
		}
		// コマを進める速さの決め方（→ FrameRateLimit.h）。垂直同期を待つかは、RunFrame が毎コマこの決め方に合わせ直す。
		// ここでも合わせておくのは、最初の RunFrame より前（Sceneを作る時）に、性能の計測が垂直同期の有無を読むため。
		if (LaunchOptions::Has(L"--perf") && LaunchOptions::Has(L"--uncapped")) {
			FrameRateLimit::SetUnlimited();
		}
		if (const int requestedFps = ReadRequestedFps(); requestedFps > 0) {
			FrameRateLimit::SetFixed(requestedFps);
		}
		Renderer::SetVSyncEnabled(FrameRateLimit::GetMode() != FrameRateLimit::Mode::Unlimited);
		if (LaunchOptions::Has(L"--quality=high")) {
			GraphicsSettings::Instance().SetQuality(GraphicsQuality::High);
		}
		else if (LaunchOptions::Has(L"--quality=standard")) {
			GraphicsSettings::Instance().SetQuality(GraphicsQuality::Standard);
		}
		else if (LaunchOptions::Has(L"--quality=low")) {
			GraphicsSettings::Instance().SetQuality(GraphicsQuality::Low);
		}
		// --aoview：環境光の遮蔽（SSAO）の値だけを描く（調整用。白：遮られていない）。
		if (LaunchOptions::Has(L"--aoview")) {
			AmbientOcclusionRenderer::SetDebugView(true);
		}
		// 画面への出し方。初期値は仮想フルスクリーン（設定ファイルに書いてあればその値）。
		// 自己検証・ステージの検査・性能の計測は、前の結果と比べられるよう、表示倍率に関係なく 1280×720 の窓で描く。
		// 起動引数 --display=windowed / borderless / fullscreen があれば、その出し方にする（診断でも優先）。
		{
			DisplayMode displayMode = GraphicsSettings::Instance().GetDisplayMode();
			if (LaunchOptions::Has(L"--selftest") || LaunchOptions::Has(L"--stagecheck") || LaunchOptions::Has(L"--perf")) {
				Application::SetWindowedSizeScaledByDpi(false);
				displayMode = DisplayMode::Windowed;
				GraphicsSettings::Instance().SetWindowSize(0, 0);
			}
			ReadRequestedDisplayMode(displayMode);
			GraphicsSettings::Instance().SetDisplayMode(displayMode);
			Application::SetWindowedClientSize(GraphicsSettings::Instance().GetWindowWidth(), GraphicsSettings::Instance().GetWindowHeight());
			// 窓の形は、Rendererを作る前に変える（BackBufferを初めから画面の大きさで作るため）。画面の独占は、作った後で行う。
			Application::SetDisplayMode(displayMode);
			uint32_t width = 0;
			uint32_t height = 0;
			Application::ConsumeResize(width, height);
		}
		// レンダラーの初期化。作れなければ描けないので、知らせて閉じる（理由はコンソールへ出ている）。
		const bool isRendererReady = [] {
			ScopedStartupTimer startupTimer("Rendererの初期化");
			return Renderer::Init();
		}();
		if (!isRendererReady) {
			MessageBoxW(Application::GetWindowHandle(),
				L"Direct3D 11 の初期化に失敗したので、終了します。", L"初期化の失敗", MB_OK | MB_ICONERROR);
			PostMessage(Application::GetWindowHandle(), WM_CLOSE, 0, 0);
			return;
		}
		ApplyDisplayMode();

		// DirectInputの初期化。作れなかった入力は、押されていない扱いで続ける。
		if (!DirectInput::Instance().Init(Application::GetInstanceHandle(),
			Application::GetWindowHandle(),
			Application::GetScreenWidth(),
			Application::GetScreenHeight())) {
			LogError("DirectInputを初期化できませんでした。キーボード・マウスの入力が効かないことがあります。");
		}

		// ImGuiの初期化（ゲームUIとデバッグ表示の土台と、文字の画像の準備）
		{
			ScopedStartupTimer startupTimer("文字の画像の準備（ImGuiの初期化）");
			// メニューの太字には、設定画面（明るさの調整画面を含む）に出す字だけを持たせる。
			ImGuiSystem::Init(Renderer::GetDevice(), Renderer::GetDeviceContext(), ::Game::UI::OptionsScreen::GetAllText());
		}

		// 音の再生。--mute・--selftest・--stagecheck・--perf を付けて起動したら、初期化より前に消音して一度も鳴らさない。
		AudioManager::Instance().SetMuted(
			LaunchOptions::Has(L"--mute") || LaunchOptions::Has(L"--selftest") ||
			LaunchOptions::Has(L"--stagecheck") || LaunchOptions::Has(L"--perf"));
		AudioManager::Instance().Init();

		// 診断を頼まれていれば、前回の結果ファイルを消してから始める（始められなかった時に、前回の合格を読み違えないように）。
		Utility::DiagnosticRun::ClearPreviousResult();
#ifndef _DEBUG
		// 自己検証とステージの検査はDebugビルドにしか無い。Releaseで頼まれたら、無音のゲームを動かし続けずに閉じる。
		if (LaunchOptions::Has(L"--selftest") || LaunchOptions::Has(L"--stagecheck")) {
			Utility::DiagnosticRun::Abort("自己検証とステージの検査はDebugビルドでしか行えません。");
		}
#endif

		// シーンマネージャー初期化
		{
			ScopedStartupTimer startupTimer("Sceneの組み立て（下の読み込みを含む）");
			SceneManager::Instance().Init();
		}
		m_isInitialized = true;
	}

	//----------------------------------------------------------------------------
	//! 1フレーム分、入力・Scene・粒子・衝突・LateUpdate・音を、依存順に更新する。
	//! @detail エディタで止めている間（Debugビルド）と、ゲーム中の設定画面で一時停止している間は、途中までしか進めない。
	//----------------------------------------------------------------------------
	void Game::Update(float deltaTime)
	{
		// 各処理の時間は、--perf の計測中だけFrameProfilerが測る（それ以外は何もしない）。
		using Section = FrameProfiler::Section;
		// 入力状態は全シーン・コンポーネントが参照する前に、1フレームで一度だけ更新する。
		{
			ScopedProfileSection section(Section::Input);
			InputManager::Instance().Update();
		}

		// 動かない物の配置が変わっていれば（エディタで止めたまま壁や箱を動かした時。Sceneの作り直しは通らない）、
		// Enemyが経路を引くメッシュを組み立て直す。気づくのは前のフレームの描画の準備（動かない物のしるしを見比べる所）。
		// 止めている間も組み立て直す（ギズモに出すメッシュを、動かした物に合わせる）。メッシュの側でも当たり判定の置き方を
		// 見比べ、変わっていなければ何もしない。
		if (m_isStaticLayoutChanged) {
			m_isStaticLayoutChanged = false;
			NavigationManager::Instance().RebuildIfChanged();
		}

#ifdef _DEBUG
		// エディタを出して止めている間は、ゲームの進行（Sceneの更新・衝突・LateUpdate）を止める。Sceneは作り直さないので、
		// 物は止めた時の状態のまま残る。エディタが予約したSceneの作り直し（最初の配置へ戻す）だけは、ここで行う。
		// コマ送りを頼まれたフレームは、1/60秒だけ普通に進める。
		if (Editor::SceneEditor::Instance().IsGameStopped()) {
			SceneManager::Instance().ApplyPendingSceneChange();
			if (!Editor::SceneEditor::Instance().ConsumeStep()) {
				AudioManager::Instance().Update();
				return;
			}
			deltaTime = 1.0f / 60.0f;
		}
#endif

		// シーンマネージャー更新
		{
			ScopedProfileSection section(Section::SceneUpdate);
			SceneManager::Instance().Update(deltaTime);
		}

		// ゲーム中の設定画面を開いて止めている間は、粒子・衝突・LateUpdateを飛ばす（Sceneの更新は、Sceneの切り替えと
		// 設定画面のために回した。GameSceneは設定画面だけを動かす）。鳴っている音は、鳴り終わるまで鳴らす。
		if (GamePause::IsPaused()) {
			ScopedProfileSection section(Section::Audio);
			AudioManager::Instance().Update();
			return;
		}

		// Scene内のTransform更新が終わってからEmitter全体の粒子を一括更新する。
		{
			ScopedProfileSection section(Section::Effect);
			EffectManager::Instance().Update(deltaTime);
		}

		// 全GameObjectのTransform更新が終わってから衝突判定とめり込み解消を行う。
		{
			ScopedProfileSection section(Section::Collision);
			ColliderManager::Instance().Update();
		}

		// 衝突解決後の最終Transformを、追従カメラなどへ反映する。
		{
			ScopedProfileSection section(Section::LateUpdate);
			GameObjectManager::Instance().LateUpdate(deltaTime);
		}

		// 鳴り終わった音のボイスを片付ける。
		{
			ScopedProfileSection section(Section::Audio);
			AudioManager::Instance().Update();
		}
	}

	//----------------------------------------------------------------------------
	//! 1フレーム分、描画の準備・3DのScene・ImGuiを描き、画面へ出す。
	//! @detail 描画の準備で動かない物の配置が変わったと分かったら、次のUpdateで経路探索のメッシュを合わせるよう覚える。
	//----------------------------------------------------------------------------
	void Game::Draw()
	{
		// 3Dシーンの後へImGui（ゲームUIとデバッグ表示）を重ね、最後にバックバッファを画面へ表示する。
		using Section = FrameProfiler::Section;
		// GPUが描くのに掛かった時間は、--perf の計測中だけGpuTimerが測る（それ以外は何もしない）。
		GpuTimer::BeginFrame();
		{
			ScopedProfileSection section(Section::SceneDraw);
			{
				ScopedProfileSection prepareSection(Section::DrawPrepare);
				// 影の地図・場所ごとの明かり・反射のプローブを、描き直しが要る所だけ描いて渡す（→ RenderPreparation）。
				// 動かない物の配置が変わった事は、次のUpdateで経路探索のメッシュを合わせるのにも使う。
				if (m_renderPreparation.Prepare()) {
					m_isStaticLayoutChanged = true;
				}
			}
			GpuTimer::EndStage(GpuTimer::Stage::Shadow);
			// レンダリング前処理
			Renderer::Begin();

#ifdef _DEBUG
			// エディタを出している間は、3Dをシーン窓の画像へ描き、
			// BackBufferはエディタの窓だけにする。
			if (Editor::SceneEditor::Instance().IsEditorOpen()) {
				Editor::SceneEditor::Instance().RenderViews([]() {
					SceneManager::Instance().Draw();
				});
			}
			else
#endif
			{
				// シーンマネージャー描画（HDRの画像へ描き、明るさを画面に収めてBackBufferへ写す）
				SceneManager::Instance().Draw();
				Renderer::ResolveScene();
			}
			GpuTimer::EndStage(GpuTimer::Stage::Scene);
		}

		// ImGuiの描画（ゲームUIと、Debugのシーンエディタ）
		{
			ScopedProfileSection section(Section::UI);
			ImGuiSystem::Render();
			GpuTimer::EndStage(GpuTimer::Stage::UI);
		}
		GpuTimer::EndFrame();

		// レンダリング後処理（垂直同期を待つ）
		{
			ScopedProfileSection section(Section::Present);
			s_frameWorkSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - s_frameBegin).count();
			Renderer::End();
		}
	}

	//----------------------------------------------------------------------------
	//! UI・Scene・音・各Managerの共有リソースを、Rendererより先に破棄し、最後にRendererを破棄する。
	//! @detail 初期化の途中で止めた時は、作れた物（Renderer）だけを片付ける。
	//----------------------------------------------------------------------------
	void Game::Uninit()
	{
		// 初期化の途中で止めた時は、作れた物（Renderer）だけを片付ける。
		if (!m_isInitialized) {
			Renderer::Dispose();
			return;
		}
		// 登録元とGPUリソースをRendererより先に破棄し、残存参照を防ぐ。
#ifdef _DEBUG
		// シーンエディタはシングルトンで最後まで残るので、持っている描画先（GPUの物）をここで手放す。
		Editor::SceneEditor::Instance().ReleaseResources();
#endif
		// ImGuiの終了処理
		ImGuiSystem::Uninit();

		// シーンマネージャーの終了処理
		SceneManager::Instance().Uninit();

		// Sceneが持っていた音を参照するボイスを止め、XAudio2と読み込んだ音を解放する。
		AudioManager::Instance().Uninit();

		// シーン破棄後に残ったCollider参照と接触履歴を確実に消す。
		ColliderManager::Instance().Clear();

		// EffectResourceが共有するGPU Textureを、TextureManagerより先に解放する。
		EffectManager::Instance().Clear();

		// スキンモデルが共有するGPU BufferとTextureを、TextureManagerより先に解放する。
		AnimationManager::Instance().Clear();

		// Rendererを破棄する前に、共有しているモデルのGPUリソースを解放する
		ModelManager::Instance().Clear();

		// Rendererを破棄する前に、共有しているシェーダーのGPUリソースを解放する
		ShaderManager::Instance().Clear();

		// Rendererを破棄する前に、共有しているテクスチャのGPUリソースを解放する
		TextureManager::Instance().Clear();

		// DirectInputのデバイスを解放する（静的オブジェクトの破棄に任せず、窓を壊す前に手放す）。
		DirectInput::Instance().Uninit();

		// レンダラーの終了処理
		Renderer::Dispose();
	}

	//----------------------------------------------------------------------------
	//! 窓を閉じる前に、シーンエディタの保存していない変更を確かめる（Debugビルドだけ）。
	//! @detail Releaseビルドでは、いつも閉じてよい。
	//----------------------------------------------------------------------------
	bool Game::CanClose()
	{
#ifdef _DEBUG
		return Editor::SceneEditor::Instance().ConfirmClose();
#else
		return true;
#endif
	}

	//----------------------------------------------------------------------------
	//! Applicationのメッセージループから呼ばれる1フレーム処理。
	//! @detail 進める時間を決め、画面への出し方・遊ぶ人の設定・窓の大きさを合わせてから、UpdateとDrawを回し、
	//! 次のコマまで待つ。初期化できていない時は、更新も描画もしない。
	//----------------------------------------------------------------------------
	void Game::RunFrame()
	{
		// コマを進める速さは、画面のリフレッシュレートに合わせる（垂直同期の Present が、絵の替わる時まで待つ）。
		// 以前は、これに加えて60FPSになるよう待っていた。
		// 144Hzの画面では、60コマが「2回ぶん・3回ぶん」と不ぞろいに映って、動きがカクついていた。
		// 決め方を変えた時（起動引数 --fps=N・--perf --uncapped、シーンエディタのツールバー。→ FrameRateLimit.h）だけ、
		// 毎秒 N コマになるよう待つ・どれも待たない（試験用）。決め方は途中で変わるので、毎コマ読む。
		static FpsController fpsrate(60);
		const FrameRateLimit::Mode limitMode = FrameRateLimit::GetMode();
		const int requestedFps = limitMode == FrameRateLimit::Mode::Fixed ? FrameRateLimit::GetFixedFps() : 0;
		Renderer::SetVSyncEnabled(limitMode != FrameRateLimit::Mode::Unlimited);
		// 画面のリフレッシュレート。ウィンドウを別の画面へ動かす事があるので、時々聞き直す（OSへ問い合わせるので、毎フレームは聞かない）。
		// 待つ長さは、コマの数を変えた時にも合わせ直す。
		static double s_refreshRate = 60.0;
		static int s_refreshCheckCountdown = 0;
		static int s_appliedFps = -1;
		constexpr int RefreshCheckFrames = 240;
		if (--s_refreshCheckCountdown <= 0 || requestedFps != s_appliedFps) {
			s_refreshCheckCountdown = RefreshCheckFrames;
			s_appliedFps = requestedFps;
			s_refreshRate = Renderer::GetDisplayRefreshRate();
			fpsrate.SetFrameMicroseconds(static_cast<uint64_t>(
				1'000'000.0 / (requestedFps > 0 ? static_cast<double>(requestedFps) : s_refreshRate)));
		}
		// 絵の替わる時まで待つのは、Present の中ではなく、コマの終わりで自分で行う（Renderer::WaitForDisplayRefresh）。
		// Present に待たせると、戻って来る時刻が絵の替わる時からずれて、コマの始まりがそろわなかった。
		// 待てなかったら、Present に待たせる方式へ戻す。
		// 毎秒 N コマで待つ時も、Present には待たせない（待たせると、画面のリフレッシュレートより多いコマの数にできない）。
		// フルスクリーンで画面を独占している間は、窓の合成（DWM）を通らないので、合成を待つ方法は使えない。Present に待たせる。
		static bool s_canWaitForRefresh = true;
		const bool isPacedByDisplay = Renderer::IsVSyncEnabled() && requestedFps <= 0;
		const bool waitsForComposition = s_canWaitForRefresh && !Renderer::IsExclusiveFullscreen();
		Renderer::SetWaitInPresent(isPacedByDisplay && !waitsForComposition);

		// FpsControllerのマイクロ秒を、ゲーム内で扱いやすい秒へ一度だけ変換する。
		// 画面に合わせて進めている時は、絵が替わる間隔の整数倍へそろえる。
		// 長く止まった分はゲーム内では遅れとして捨て、全システムへ上限内の時間だけを渡す。
		// 1コマの処理が間に合わない時は、出す間隔を延ばして、全部のコマが同じ長さだけ映るようにする（144Hzなら72コマ）。
		static DisplayPacer s_pacer;
		double measuredSeconds = static_cast<double>(fpsrate.StartFrame()) / 1'000'000.0;
		s_frameBegin = std::chrono::steady_clock::now();
		if (isPacedByDisplay) {
			const double period = 1.0 / s_refreshRate;
			s_pacer.ReportFrame(s_frameWorkSeconds, measuredSeconds, period);
			measuredSeconds = s_pacer.AlignDeltaTime(measuredSeconds, period);
		}
		s_frameWorkSeconds = 0.0;
		// 長く掛かったフレームは、上限までしか進めない（1歩で壁を抜けないため。→ FrameTime.h）。
		float deltaTime = (std::min)(static_cast<float>(measuredSeconds), MaxFrameDeltaTime);
		// 起動直後の1フレーム目は、前回の時刻が無いのでほぼ0になる。0で割る処理へ渡さないよう、1フレーム分とする。
		if (!(deltaTime > 0.0f)) {
			deltaTime = 1.0f / 60.0f;
		}
#ifdef _DEBUG
		// --fixedstep（Debugの診断用）：かかった時間に関係なく、毎コマ1/60秒ずつ進める。乱数を使わない作りなので、
		// 同じ版を2回走らせると、自己検証・ステージの検査の結果が完全に同じになる（挙動を変えない作り直しの前後を比べる時に使う）。
		static const bool s_isFixedStep = LaunchOptions::Has(L"--fixedstep");
		if (s_isFixedStep) {
			deltaTime = 1.0f / 60.0f;
		}
#endif
		if (!m_isInitialized) {
			fpsrate.EndFrame();
			return;
		}

		FrameProfiler::Instance().BeginFrame();
		// 画面への出し方（エディタの描画設定で変えた時・フルスクリーンでほかのアプリから戻った時）を合わせる。
		ApplyDisplayMode();
		// 遊ぶ人の設定（設定画面で変えた値）を、読む側へ渡す。
		ApplyUserSettings();
		// ウィンドウの大きさが変わっていれば、更新の前にBackBufferを同じ大きさへ作り直す
		// （カメラの投影がUpdateの中で新しい縦横比を使えるように）。作り直しに失敗したら、次のフレームで再試行する。
		static uint32_t s_pendingWidth = 0;
		static uint32_t s_pendingHeight = 0;
		uint32_t width = 0;
		uint32_t height = 0;
		if (Application::ConsumeResize(width, height)) {
			s_pendingWidth = width;
			s_pendingHeight = height;
		}
		if (s_pendingWidth > 0 && s_pendingHeight > 0) {
			if (Renderer::ResizeBackBuffer(s_pendingWidth, s_pendingHeight)) {
				s_pendingWidth = 0;
				s_pendingHeight = 0;
			}
			else {
				LogError("BackBufferを作り直せませんでした。次のフレームでもう一度作ります。");
			}
		}
		Update(deltaTime);	// ゲームの更新処理
		// 最小化中と、描画先を作り直せていない間は描かない（更新は続ける）。
		if (!Application::IsMinimized() && Renderer::IsBackBufferReady()) {
			Draw();			// ゲームの描画処理
		}
		FrameProfiler::Instance().EndFrame();

		// 最初のフレームを描き終えたら、起動に掛かった時間の内訳をログへ出す（1回だけ）。
		static bool s_hasReportedStartup = false;
		if (!s_hasReportedStartup) {
			s_hasReportedStartup = true;
			FrameProfiler::Instance().AddStartupTime("起動から最初のフレームを描き終えるまで",
				std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s_startupBegin).count());
			std::string text = "起動の内訳（ms）:";
			for (const auto& entry : FrameProfiler::Instance().GetStartupTimes()) {
				char buffer[160];
				std::snprintf(buffer, sizeof(buffer), " %s %.0f /", entry.first.c_str(), entry.second);
				text += buffer;
			}
			LogInfo(text);
		}

		// 待つのは、次の時だけ。垂直同期を切っている時（--perf --uncapped・エディタの「上限なし」）は待たない。
		//  - 毎秒 N コマと決めた時（--fps=N・エディタ）：毎秒 N コマになるまで待つ。
		//  - 垂直同期が待ってくれなかった時（最小化して描いていない・ドライバーの設定で切られている）：
		//    絵が替わる間隔の半分も掛からずに1コマが終わったら、その間隔まで待つ（全力で回り続けないように）。
		if (requestedFps > 0) {
			fpsrate.EndFrame();
		}
		else if (isPacedByDisplay && waitsForComposition) {
			// 絵を出した後、絵が替わる時まで待ってから次のコマを始める（始まりがそろうので、どのコマも同じ回数ぶん映る）。
			// 1コマの処理が間に合わない時は、全部のコマを「絵が替わる間隔の n 回ぶん」にそろえる（n は s_pacer が決める）。
			const double wantedMicroseconds = (static_cast<double>(s_pacer.GetSyncInterval()) - 0.5) * 1'000'000.0 / s_refreshRate;
			do {
				if (!Renderer::WaitForDisplayRefresh()) {
					s_canWaitForRefresh = false;
					break;
				}
			} while (static_cast<double>(fpsrate.GetElapsedMicroseconds()) < wantedMicroseconds);
			// 待ったはずなのに、絵が替わる間隔よりずっと早く終わるコマが続いたら、実際には待てていない
			// （「成功」と返るが、すぐ戻って来る。画面の合成が止まっている時など）。そのままだと、上のループが待つ下限
			// （間隔の半分）でコマが回り続け、リフレッシュレートの倍の速さでCPUを使い続ける。
			// 続いた時は、Present に待たせる方式（と、下の保険の待ち）へ戻す。
			// ふつうに待てている時は、コマの始まりから待ち終わりまでが、ほぼ「間隔 × 出す回数」になる。
			static int s_shortFrameCount = 0;
			constexpr int ShortFrameLimit = 120;
			constexpr double ShortFrameRatio = 0.75;
			const double expectedMicroseconds = static_cast<double>(s_pacer.GetSyncInterval()) * 1'000'000.0 / s_refreshRate;
			if (s_canWaitForRefresh &&
				static_cast<double>(fpsrate.GetElapsedMicroseconds()) < ShortFrameRatio * expectedMicroseconds) {
				if (++s_shortFrameCount >= ShortFrameLimit) {
					s_canWaitForRefresh = false;
					LogWarning("画面の絵が替わる時まで待てていません（待ちがすぐ戻ります）。Present に待たせる方式へ切り替えます。");
				}
			}
			else {
				s_shortFrameCount = 0;
			}
		}
		else if (Renderer::IsVSyncEnabled() &&
			static_cast<double>(fpsrate.GetElapsedMicroseconds()) < 0.5 * 1'000'000.0 / s_refreshRate) {
			fpsrate.EndFrame();
		}
	}
} // namespace Game
