#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <utility>
#include <vector>
#include "Game.h"
#include "../../Engine/Application/Application.h"
#include "../../Engine/Component/Collider/Collider.h"
#include "../../Engine/Component/LocalLight/LocalLight.h"
#include "../../Engine/Editor/SceneEditor.h"
#include "../../Engine/GameObject/GameObject.h"
#include "../../Engine/Renderer/Renderer.h"
#include "../../Engine/Utility/Debug.h"
#include "../../Engine/Utility/DirectInput.h"
#include "../../Engine/Utility/DebugUI.h"
#include "../../Engine/Utility/FpsController.h"
#include "../../Engine/Utility/FrameProfiler.h"
#include "../Manager/SceneManager/SceneManager.h"
#include "../Utility/DiagnosticRun.h"
#include "../../Engine/Manager/AnimationManager/AnimationManager.h"
#include "../../Engine/Manager/ModelManager/ModelManager.h"
#include "../../Engine/Manager/ShaderManager/ShaderManager.h"
#include "../../Engine/Manager/TextureManager/TextureManager.h"
#include "../../Engine/Manager/EffectManager/EffectManager.h"
#include "../../Engine/Manager/ColliderManager/ColliderManager.h"
#include "../../Engine/Manager/GameObjectManager/GameObjectManager.h"
#include "../../Engine/Manager/InputManager/InputManager.h"
#include "../../Engine/Manager/AudioManager/AudioManager.h"

using namespace Engine;
using namespace Engine::Manager;
using namespace Game::Manager;

namespace {
	// 影を落とす範囲（シャドウマップで覆う球）を、動かない当たり判定（床・壁・柱・箱など）の広がりから決める。
	// 動く物（プレイヤー・警備兵）は使わない。使うと、歩くたびに範囲が変わって影の縁がちらつく。
	// 範囲が少し変わっただけで影が揺れないよう、中心と半径は切りのよい値へ丸める。
	bool ComputeShadowRange(Vector3& outCenter, float& outRadius)
	{
		constexpr float RangeStep = 64.0f;
		constexpr float RangeMargin = 64.0f;
		bool hasBounds = false;
		Vector3 minimum;
		Vector3 maximum;
		for (GameObject* object : GameObjectManager::Instance().GetGameObjects()) {
			if (!object) {
				continue;
			}
			auto* collider = object->GetComponent<Engine::Component::Collider>();
			if (!collider || !collider->IsActive() || !collider->IsStatic() || !collider->SyncBounds()) {
				continue;
			}
			const Engine::Component::AxisAlignedBoundingBox& bounds = collider->GetBroadPhaseBounds();
			if (!hasBounds) {
				minimum = bounds.Min;
				maximum = bounds.Max;
				hasBounds = true;
			}
			else {
				minimum = Vector3::Min(minimum, bounds.Min);
				maximum = Vector3::Max(maximum, bounds.Max);
			}
		}
		if (!hasBounds) {
			return false;
		}
		const Vector3 center = (minimum + maximum) * 0.5f;
		outCenter = Vector3(
			std::round(center.x / RangeStep) * RangeStep,
			std::round(center.y / RangeStep) * RangeStep,
			std::round(center.z / RangeStep) * RangeStep);
		const float radius = (maximum - minimum).Length() * 0.5f + RangeMargin;
		outRadius = std::ceil(radius / RangeStep) * RangeStep;
		return true;
	}

	// 全ての場所ごとの明かり（LocalLight）を集めて、Rendererへ渡す。
	// 一度に描ける数（Renderer::MaxLocalLights）より多い時は、カメラに近い順に選ぶ（カメラの位置は、直前に描いた時の物）。
	void UploadLocalLights()
	{
		static std::vector<std::pair<float, LocalLightData>> lights;
		lights.clear();
		const Vector3 eye = Renderer::GetCurrentViewMatrix().Invert().Translation();
		for (GameObject* object : GameObjectManager::Instance().GetGameObjects()) {
			if (!object) {
				continue;
			}
			const auto* light = object->GetComponent<Engine::Component::LocalLight>();
			LocalLightData data;
			if (light && light->BuildLightData(data)) {
				lights.emplace_back(Vector3::DistanceSquared(eye, light->GetPosition()), data);
			}
		}
		if (lights.size() > Renderer::MaxLocalLights) {
			std::sort(lights.begin(), lights.end(), [](const auto& left, const auto& right) { return left.first < right.first; });
			lights.resize(Renderer::MaxLocalLights);
		}
		static std::vector<LocalLightData> selected;
		selected.clear();
		for (const auto& entry : lights) {
			selected.push_back(entry.second);
		}
		Renderer::SetLocalLights(selected.empty() ? nullptr : selected.data(), static_cast<uint32_t>(selected.size()));
	}
}

namespace Game {
	namespace {
		// 1フレームで進めるゲーム時間の上限。タイトルバー操作やブレークポイントで止まった後も、
		// プレイヤーが1歩で壁(厚み15)をすり抜けない長さに抑える。60×0.1=6は抜ける境目の約13より十分短い。
		constexpr float MaxDeltaTime = 0.1f;

		// 起動引数に指定の文字列が含まれているか。
		bool HasCommandLineOption(const wchar_t* option) noexcept
		{
			const wchar_t* commandLine = GetCommandLineW();
			return commandLine && std::wcsstr(commandLine, option) != nullptr;
		}
	}

	void Game::Init()
	{
		// GPU、入力、UI、Sceneの順に、後段が必要とする基盤から初期化する。
		// レンダラーの初期化。作れなければ描けないので、知らせて閉じる（理由はコンソールへ出ている）。
		if (!Renderer::Init()) {
			MessageBoxW(Application::GetWindowHandle(),
				L"Direct3D 11 の初期化に失敗したので、終了します。", L"初期化の失敗", MB_OK | MB_ICONERROR);
			PostMessage(Application::GetWindowHandle(), WM_CLOSE, 0, 0);
			return;
		}

		// DirectInputの初期化。作れなかった入力は、押されていない扱いで続ける。
		if (!DirectInput::Instance().Init(Application::GetInstanceHandle(),
			Application::GetWindowHandle(),
			Application::GetScreenWidth(),
			Application::GetScreenHeight())) {
			LogError("DirectInputを初期化できませんでした。キーボード・マウスの入力が効かないことがあります。");
		}

		// デバッグUIの初期化
		DebugUI::Init(Renderer::GetDevice(), Renderer::GetDeviceContext());

		// 音の再生。--mute・--selftest・--stagecheck・--perf を付けて起動したら、初期化より前に消音して一度も鳴らさない。
		AudioManager::Instance().SetMuted(
			HasCommandLineOption(L"--mute") || HasCommandLineOption(L"--selftest") ||
			HasCommandLineOption(L"--stagecheck") || HasCommandLineOption(L"--perf"));
		AudioManager::Instance().Init();

		// 診断を頼まれていれば、前回の結果ファイルを消してから始める（始められなかった時に、前回の合格を読み違えないように）。
		Utility::DiagnosticRun::ClearPreviousResult();
#ifndef _DEBUG
		// 自己検証とステージの検査はDebugビルドにしか無い。Releaseで頼まれたら、無音のゲームを動かし続けずに閉じる。
		if (HasCommandLineOption(L"--selftest") || HasCommandLineOption(L"--stagecheck")) {
			Utility::DiagnosticRun::Abort("自己検証とステージの検査はDebugビルドでしか行えません。");
		}
#endif

		// シーンマネージャー初期化
		SceneManager::Instance().Init();
		m_isInitialized = true;
	}

	void Game::Update(float deltaTime)
	{
		// 各処理の時間は、--perf の計測中だけFrameProfilerが測る（それ以外は何もしない）。
		using Section = FrameProfiler::Section;
		// 入力状態は全シーン・コンポーネントが参照する前に、1フレームで一度だけ更新する。
		{
			ScopedProfileSection section(Section::Input);
			InputManager::Instance().Update();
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

	void Game::Draw()
	{
		// 3Dシーンの後へDebugUIを重ね、最後にバックバッファを画面へ表示する。
		using Section = FrameProfiler::Section;
		{
			ScopedProfileSection section(Section::SceneDraw);
			// 影：ふつうの描画の前に、光から見た距離だけをシャドウマップへ描く。
			// 始められない時（影が無効・光が無効・動かない物が無い）は、影なしで描かれる。
			{
				Vector3 shadowCenter;
				float shadowRadius = 0.0f;
				if (ComputeShadowRange(shadowCenter, shadowRadius) && Renderer::BeginShadowPass(shadowCenter, shadowRadius)) {
					GameObjectManager::Instance().DrawShadowCasters();
					Renderer::EndShadowPass();
				}
				else {
					// 範囲を決められなかった時も、前のフレームのシャドウマップを使わせない。
					Renderer::BeginShadowPass(Vector3::Zero, 0.0f);
				}
			}
			// 場所ごとの明かりを集めて、シェーダーへ渡す。
			UploadLocalLights();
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
				// シーンマネージャー描画
				SceneManager::Instance().Draw();
			}
		}

		// デバッグUIの描画
		{
			ScopedProfileSection section(Section::DebugUI);
			DebugUI::Render();
		}

		// レンダリング後処理（垂直同期を待つ）
		{
			ScopedProfileSection section(Section::Present);
			Renderer::End();
		}
	}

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
		// デバッグUIの終了処理
		DebugUI::UninitUI();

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

	bool Game::CanClose()
	{
#ifdef _DEBUG
		return Editor::SceneEditor::Instance().ConfirmClose();
#else
		return true;
#endif
	}

	void Game::RunFrame()
	{
		// 前フレームの実測時間を使い、60FPSを目標に1フレームを進める。
		static FpsController fpsrate(60);

		// FpsControllerのマイクロ秒を、ゲーム内で扱いやすい秒へ一度だけ変換する。
		// 長く止まった分はゲーム内では遅れとして捨て、全システムへ上限内の時間だけを渡す。
		float deltaTime = (std::min)(
			static_cast<float>(fpsrate.StartFrame()) / 1'000'000.0f,
			MaxDeltaTime);
		// 起動直後の1フレーム目は、前回の時刻が無いのでほぼ0になる。0で割る処理へ渡さないよう、1フレーム分とする。
		if (!(deltaTime > 0.0f)) {
			deltaTime = 1.0f / 60.0f;
		}
		if (!m_isInitialized) {
			fpsrate.EndFrame();
			return;
		}

		FrameProfiler::Instance().BeginFrame();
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

		// 規定時間までWAIT
		fpsrate.EndFrame();
	}
} // namespace Game
