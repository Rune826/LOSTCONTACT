//! @file TitleScreen.cpp
//! @brief TitleScreenコンポーネントの実装

#include "TitleScreen.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

#include <Windows.h>

#include "../PlayerCamera/PlayerCamera.h"
#include "../../Core/UserSettings/UserSettings.h"
#include "../../Manager/SceneManager/SceneManager.h"
#include "../../Scene/SceneType.h"
#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Resource/Texture/TextureResource.h"
#include "../../../Engine/Utility/GameUI/GameUI.h"
#include "../../../Library/Imgui/imgui.h"

namespace Game {
	namespace Component {
		namespace {
			using UI::CanvasHeight;
			using UI::CanvasLayout;
			using UI::ToColor;
			using UI::ToTextureId;

			//! 画像を置いているフォルダ。
			//! @detail 絵は1280x720の座標で置く（画像は1.5倍の1920x1080で持つ）。
			constexpr const char* LayerFolder = "Assets/Texture/Title/";
			//! 層の画像の名前（Layerの順。拡張子 .png を付けて読む）。
			constexpr const char* LayerFiles[] = {
				"dark", "lit_fixture", "lit_exit", "glow_fixture", "glow_exit", "foreground", "vignette",
				"glow_soft", "noise",
				"menu_game_start", "menu_options", "menu_exit", "spray_band",
			};
			static_assert(std::size(LayerFiles) == 13, "Layerと画像の名前の数を合わせる");

			//! 蛍光灯のちかちかが始まる時（間隔ごとの頭からの秒数）。
			//! @detail ここから下の表（FlickerSteps）の通りに明るさが変わる（最初はタイトルを出して少し後）。
			constexpr float FlickerStartSeconds = 4.6f;
			//! 明るさの表の1行。
			struct FlickerStep {
				float Time;		//!< ちかちかが始まってからの秒数
				float Level;	//!< そこからの明るさ
			};
			//! 間隔ごとに蛍光灯が切れかける時の、明るさの表。
			constexpr FlickerStep FlickerSteps[] = {
				{ 0.00f, 0.04f }, { 0.06f, 1.0f }, { 0.14f, 0.04f }, { 0.26f, 0.55f }, { 0.32f, 0.04f },
				{ 0.68f, 0.04f }, { 0.74f, 1.0f }, { 0.80f, 0.18f }, { 0.87f, 1.0f },
			};
			//! ちかちかの中で火花が散る時（ちかちかが始まってからの秒数。消えた直後と、もう一度点いた所）。
			constexpr float SparkTimes[] = { 0.02f, 0.75f };
			//! 火花が散った瞬間の、蛍光灯の右端の閃きの中心（絵の座標）。
			constexpr ImVec2 SparkFlashCenter(1012.0f, 182.0f);
			constexpr float SparkFlashRadius = 60.0f;		//!< 閃きの半径（絵の座標）
			constexpr float SparkFlashSeconds = 0.08f;		//!< 閃きが見えている秒数
			const ImVec4 SparkFlashColor(1.0f, 230.0f / 255.0f, 180.0f / 255.0f, 0.8f);	//!< 閃きの色
			//! 水滴を落とす時（間隔ごとの頭からの秒数）。最初の1滴は、タイトルを出して少し後。
			constexpr float DripOffsetSeconds = 2.4f;
			//! 水滴が垂れる間隔は、これより短くしない（秒）。
			constexpr float MinimumDripInterval = 0.5f;
			//! 出だし：暗い中で蛍光灯が点く。タイトルを出してからの秒数と、そこからの明るさ（最初は消えている）。
			constexpr FlickerStep IntroSteps[] = {
				{ 0.00f, 0.0f }, { 0.90f, 0.55f }, { 0.96f, 0.0f }, { 1.25f, 0.85f }, { 1.30f, 0.05f },
				{ 1.42f, 0.4f }, { 1.47f, 0.0f }, { 1.85f, 1.0f }, { 1.90f, 0.15f }, { 1.98f, 1.0f },
			};
			constexpr float IntroLightOnSeconds = 1.98f;		//!< ここで点き切る（間隔ごとのちかちかは、ここから数える）
			constexpr float IntroSparkTimes[] = { 0.90f, 1.85f };	//!< 点こうとして火花が散る時
			constexpr float IntroBlackSeconds = 0.5f;			//!< 黒から場面へ移る秒数
			constexpr float MenuShowSeconds = 2.4f;			//!< メニューが出始める時
			constexpr float MenuRevealSeconds = 0.6f;			//!< メニューが出切るまでの秒数
			constexpr float MenuRiseDistance = 10.0f;			//!< 出る時に、下から上がってくる距離
			//! 出だしが済む時（メニューが出切った所）。
			constexpr float IntroEndSeconds = MenuShowSeconds + MenuRevealSeconds;
			//! ちかちかの表が収まるよう、間隔はこれより短くしない。
			constexpr float MinimumFlickerInterval = FlickerStartSeconds + 1.0f;
			//! 点いている間の、蛍光灯のかすかなうなり（明るさの揺れ）の深さ。
			constexpr float HumDepth = 0.03f;

			//! 蛍光管（光っている線）の左端（絵の座標）。
			//! @detail 蛍光管と、古い蛍光管の黒ずんだ両端を描くのに使う。
			constexpr float TubeLeft = 250.0f;
			constexpr float TubeTop = 178.0f;			//!< 蛍光管の上端（絵の座標）
			constexpr float TubeWidth = 780.0f;			//!< 蛍光管の長さ
			constexpr float TubeHeight = 4.0f;			//!< 蛍光管の太さ
			constexpr float TubeEndWidth = 24.0f;		//!< 黒ずんだ両端の長さ
			const ImVec4 TubeColor(230.0f / 255.0f, 244.0f / 255.0f, 234.0f / 255.0f, 1.0f);		//!< 蛍光管の色
			const ImVec4 TubeEndColor(26.0f / 255.0f, 28.0f / 255.0f, 24.0f / 255.0f, 0.82f);	//!< 黒ずんだ両端の色
			//! 消えている時も、蛍光管はうっすら見える（その時の不透明度）。
			constexpr float TubeMinimumOpacity = 0.12f;

			//! 真ん中のロッカーの通気口から覗く、Playerの目の位置（絵の座標）。時々まばたきする。
			constexpr ImVec2 EyePositions[] = { ImVec2(216.0f, 386.5f), ImVec2(232.0f, 386.5f) };
			constexpr float EyeGlowRadius = 7.0f;			//!< 目の周りの光の半径
			constexpr ImVec2 EyeRadius(2.6f, 1.5f);			//!< 目の楕円の半径（横・縦）
			constexpr float EyeOpacity = 0.9f;				//!< 目の不透明度
			constexpr float BlinkIntervalSeconds = 4.3f;	//!< まばたきの間隔（秒）
			constexpr float BlinkSeconds = 0.13f;			//!< 1回のまばたきで目を閉じている秒数
			const ImVec4 EyeColor(240.0f / 255.0f, 245.0f / 255.0f, 235.0f / 255.0f, 1.0f);		//!< 目の色
			const ImVec4 EyeGlowColor(230.0f / 255.0f, 240.0f / 255.0f, 225.0f / 255.0f, 0.6f);	//!< 目の周りの光の色

			//! 粒状感のノイズの画像の大きさ（256画素四方）。
			//! @detail ノイズの画像を、画像の1画素が絵の約1.5画素になる細かさで敷き、毎フレームずらす。
			constexpr float GrainTexturePixels = 256.0f;
			constexpr float GrainPixelScale = 1.5f;		//!< 画像の1画素を、絵の何画素に広げるか
			constexpr float GrainOpacity = 0.045f;		//!< 粒状感の濃さ

			//! メニューの左端（左下に左寄せで縦に並べる）。選び方と描き方はMenuList。
			constexpr float MenuX = 200.0f;
			constexpr float MenuY = 596.0f;		//!< 1つ目の項目の中心の高さ
			constexpr float MenuSpacing = 42.0f;	//!< 項目の中心の間
			//! メニューの後ろを、左下から暗くして字を読みやすくする帯の左端。
			constexpr float MenuShadeLeft = 0.0f;
			constexpr float MenuShadeTop = 552.0f;		//!< 暗くする帯の上端
			constexpr float MenuShadeRight = 720.0f;	//!< 暗くする帯の右端
			constexpr float MenuShadeOpacity = 0.7f;	//!< 暗くする帯の、いちばん暗い所の濃さ

			//----------------------------------------------------------------------------
			//! 間隔intervalごとに、頭からoffset秒の時を、previousからcurrentまでの間に過ぎたかを調べる。
			//! @param [in] previous 前のフレームの秒数
			//! @param [in] current  今のフレームの秒数
			//! @param [in] interval 間隔（秒）。0以下なら過ぎない扱い
			//! @param [in] offset   間隔ごとの頭からの秒数
			//! @retval true  過ぎた
			//! @retval false 過ぎていない（currentがprevious以下の時も）
			//----------------------------------------------------------------------------
			bool HasPassed(float previous, float current, float interval, float offset) noexcept
			{
				if (!(current > previous) || !(interval > 0.0f)) {
					return false;
				}
				return std::floor((current - offset) / interval) > std::floor((previous - offset) / interval);
			}

			//----------------------------------------------------------------------------
			//! 丸くぼけた光を、中心と半径（絵の座標）で置く。
			//! @param [in,out] drawList 描き足す先
			//! @param [in]     layout   絵の座標を画面へ写す配置
			//! @param [in]     glow     丸くぼけた光の画像。無ければ何もしない
			//! @param [in]     center   中心（絵の座標）
			//! @param [in]     radius   半径（絵の座標）
			//! @param [in]     color    掛ける色
			//----------------------------------------------------------------------------
			void DrawGlow(ImDrawList& drawList, const CanvasLayout& layout, ImTextureID glow, ImVec2 center, float radius, ImU32 color)
			{
				if (glow) {
					drawList.AddImage(glow, layout.ToScreen(center.x - radius, center.y - radius),
						layout.ToScreen(center.x + radius, center.y + radius), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), color);
				}
			}

			//----------------------------------------------------------------------------
			//! 層の画像を、絵全体（1280x720）へ重ねる。
			//! @param [in,out] drawList 描き足す先
			//! @param [in]     layout   絵の座標を画面へ写す配置
			//! @param [in]     texture  重ねる層の画像。読めていなければ何もしない
			//! @param [in]     color    掛ける色（不透明度もここで掛ける）
			//----------------------------------------------------------------------------
			void DrawFullLayer(ImDrawList& drawList, const CanvasLayout& layout,
				const std::shared_ptr<Engine::Resource::TextureResource>& texture, ImU32 color = IM_COL32_WHITE)
			{
				const ImTextureID id = ToTextureId(texture);
				if (id) {
					drawList.AddImage(id, layout.ToScreen(0.0f, 0.0f), layout.ToScreen(UI::CanvasWidth, CanvasHeight),
						ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), color);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 作る（画像などはInitで読む）。
		//----------------------------------------------------------------------------
		TitleScreen::TitleScreen() noexcept = default;
		//----------------------------------------------------------------------------
		//! 破棄する（中身は既定のまま）。
		//----------------------------------------------------------------------------
		TitleScreen::~TitleScreen() = default;

		//----------------------------------------------------------------------------
		//! 画像・加算の重ね方・メニュー・設定画面を用意し、ゲームUIへ描く関数を登録する。
		//! @detail 初めての起動では、明るさの調整画面を開く。ゲームから戻ってきた時のため、カーソルを出す。
		//----------------------------------------------------------------------------
		void TitleScreen::Init()
		{
			LoadLayers();
			// 加算の重ね方（色×不透明度を、下の色へ足す）。作れなければ、光のにじみはふだんの重ね方で描く。
			m_additive.Create();
			UI::MenuList::Layout menuLayout;
			menuLayout.Alignment = UI::MenuList::Align::Left;
			menuLayout.AnchorX = MenuX;
			menuLayout.FirstY = MenuY;
			menuLayout.Spacing = MenuSpacing;
			m_menu.Setup({ m_layers[static_cast<std::size_t>(Layer::MenuGameStart)], m_layers[static_cast<std::size_t>(Layer::MenuOptions)],
				m_layers[static_cast<std::size_t>(Layer::MenuExit)] }, m_layers[static_cast<std::size_t>(Layer::SprayBand)], menuLayout);
			m_options.Load();
			// 初めての起動（ふだんの起動で、明るさの調整を済ませていない）では、出だしの前に明るさの調整画面を出す。
			const UserSettings& userSettings = UserSettings::Instance();
			m_isCalibratingBrightness = userSettings.IsPersistent() && !userSettings.Get().BrightnessCalibrated;
			if (m_isCalibratingBrightness) {
				m_options.OpenFirstRunBrightness();
			}
			// ゲームから戻ってきた時も、カーソルを出してメニューをマウスで選べるようにする。
			Engine::Manager::InputManager::Instance().SetMouseLocked(false);
			m_uiFunctionId = Engine::GameUI::Register([this]() {
				DrawOverlay();
			});
		}

		//----------------------------------------------------------------------------
		//! 層ごとの画像を全部読む。
		//----------------------------------------------------------------------------
		void TitleScreen::LoadLayers()
		{
			for (std::size_t i = 0; i < m_layers.size(); ++i) {
				m_layers[i] = UI::LoadOverlayTexture(std::string(LayerFolder) + LayerFiles[i] + ".png", "タイトル画面");
			}
		}

		//----------------------------------------------------------------------------
		//! 出だし・蛍光灯・粒の秒数を進め、メニューの入力を受け付ける。
		//! @detail 初めての起動の明るさの調整画面を出している間は、その画面だけを動かす。
		//----------------------------------------------------------------------------
		void TitleScreen::Update(float deltaTime)
		{
			// 明るさの調整を済ませるまでは、出だしを始めない。
			// 決めるか ESC で、出だしへ進む。調整画面は、出だしの黒の上で薄れて消える。
			if (m_isCalibratingBrightness) {
				m_options.Update(deltaTime);
				m_isCalibratingBrightness = m_options.IsOpen();
				return;
			}
			if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
				const float previousElapsed = m_elapsedSeconds;
				const float previousIntro = m_introSeconds;
				const float previousCycle = m_cycleSeconds;
				// 長く出したままでも秒数の細かさが落ちないよう、1時間ごとに巻き戻す。
				// その時だけ、明滅とまばたきの間合いが少しずれる。
				m_elapsedSeconds += deltaTime;
				if (m_elapsedSeconds > 3600.0f) {
					m_elapsedSeconds -= 3600.0f;
				}
				// 点き切ってから後の分だけ、間隔ごとのちかちかの秒数を進める。
				const float lightOnBefore = (std::max)(previousIntro, IntroLightOnSeconds);
				m_introSeconds = (std::min)(m_introSeconds + deltaTime, IntroEndSeconds);
				const float lightOnAfter = (std::max)(previousIntro + deltaTime, IntroLightOnSeconds);
				m_cycleSeconds += lightOnAfter - lightOnBefore;
				if (m_cycleSeconds > 3600.0f) {
					m_cycleSeconds -= 3600.0f;
				}
				EmitParticles(previousIntro, previousCycle, previousElapsed);
				m_particles.Update(deltaTime, m_particleSettings);
			}
			m_grainSeed = m_grainSeed * 1664525u + 1013904223u;
			m_menu.Update(deltaTime);
			UpdateMenu(deltaTime);
		}

		//----------------------------------------------------------------------------
		//! 蛍光灯の明るさを返す。
		//! @detail 出だしの間は出だしの表、点き切った後は間隔ごとのちかちかの表で決め、かすかなうなりを掛ける。
		//----------------------------------------------------------------------------
		float TitleScreen::GetLightLevel() const noexcept
		{
			float level = 1.0f;
			if (m_introSeconds < IntroLightOnSeconds) {
				// 出だし：点こうとしてちかちかする。
				for (const FlickerStep& step : IntroSteps) {
					if (m_introSeconds >= step.Time) {
						level = step.Level;
					}
				}
			}
			else {
				const float interval = (std::max)(m_flickerIntervalSeconds, MinimumFlickerInterval);
				const float cycleTime = std::fmod(m_cycleSeconds, interval) - FlickerStartSeconds;
				for (const FlickerStep& step : FlickerSteps) {
					if (cycleTime >= step.Time) {
						level = step.Level;
					}
				}
				if (cycleTime < 0.0f) {
					level = 1.0f;
				}
			}
			const float hum = 1.0f - HumDepth + HumDepth * std::sin(m_elapsedSeconds * 53.0f) * std::sin(m_elapsedSeconds * 7.3f);
			return std::clamp(level * hum, 0.0f, 1.0f);
		}

		//----------------------------------------------------------------------------
		//! 前のフレームから今のフレームまでに、火花を散らす時・水滴を落とす時を過ぎたら出す。
		//! @detail 引数は前のフレームの各秒数。今のフレームの秒数は、メンバーの値を使う（Updateで進めた後に呼ぶ）。
		//----------------------------------------------------------------------------
		void TitleScreen::EmitParticles(float previousIntroSeconds, float previousCycleSeconds, float previousElapsedSeconds)
		{
			// 出だしで、点こうとした時の火花（1回きり）。
			for (std::size_t i = 0; i < std::size(IntroSparkTimes); ++i) {
				if (previousIntroSeconds < IntroSparkTimes[i] && m_introSeconds >= IntroSparkTimes[i]) {
					m_particles.EmitSparks(1000u + static_cast<unsigned int>(i) * 7u, m_particleSettings);
				}
			}
			const float flickerInterval = (std::max)(m_flickerIntervalSeconds, MinimumFlickerInterval);
			for (std::size_t i = 0; i < std::size(SparkTimes); ++i) {
				if (HasPassed(previousCycleSeconds, m_cycleSeconds, flickerInterval, FlickerStartSeconds + SparkTimes[i])) {
					// ちかちかの回ごと・1回の中の何度目かで、散り方を変える。
					const unsigned int round = static_cast<unsigned int>(m_cycleSeconds / flickerInterval);
					m_particles.EmitSparks(round * 31u + static_cast<unsigned int>(i) * 7u + 3u, m_particleSettings);
				}
			}
			const float dripInterval = (std::max)(m_dripIntervalSeconds, MinimumDripInterval);
			if (HasPassed(previousElapsedSeconds, m_elapsedSeconds, dripInterval, DripOffsetSeconds)) {
				m_particles.ReleaseDrop();
			}
		}

		//----------------------------------------------------------------------------
		//! 出だしが済んでメニューを受け付けるかを返す。
		//----------------------------------------------------------------------------
		bool TitleScreen::IsMenuReady() const noexcept
		{
			return m_introSeconds >= IntroEndSeconds;
		}

		//----------------------------------------------------------------------------
		//! 設定画面・出だしを飛ばす操作・メニューの選択を受け付ける。
		//! @detail 決めた後は受け付けない。ただし EXIT の後に閉じるのをやめた時は、受け付け直す。
		//----------------------------------------------------------------------------
		void TitleScreen::UpdateMenu(float deltaTime)
		{
			if (m_isDecided) {
				// EXIT の後に閉じるのをやめた時（Debug のエディタの保存の確認で断った時）は、
				// 黒から戻った所でメニューを受け付け直す。
				if (!m_isQuitting || Manager::SceneManager::Instance().IsFadingOut()) {
					return;
				}
				m_isDecided = false;
				m_isQuitting = false;
			}
			// 設定画面を開いている間は、設定画面だけが入力を受け取る（ESC で閉じると、メニューへ戻る）。
			// 閉じた後も、薄れきるまで動かす（閉じたフレームの ESC・Enter は、メニューへ渡さない）。
			const bool optionsWasOpen = m_options.IsOpen();
			if (m_options.IsVisible()) {
				m_options.Update(deltaTime);
			}
			if (optionsWasOpen) {
				return;
			}

			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			// 出だしの間は、決める操作（Enter・Space・Escape・クリック）で出だしを飛ばす。同じ押し方で項目は決めない。
			if (!IsMenuReady()) {
				if (input.IsKeyTriggered(DIK_RETURN) || input.IsKeyTriggered(DIK_NUMPADENTER) || input.IsKeyTriggered(DIK_SPACE) ||
					input.IsKeyTriggered(DIK_ESCAPE) || input.IsMouseTriggered(Engine::Manager::InputManager::LEFT)) {
					m_introSeconds = IntroEndSeconds;
				}
				return;
			}
			const int decided = m_menu.HandleInput();
			if (decided >= 0) {
				Decide(static_cast<MenuItem>(decided));
			}
		}

		//----------------------------------------------------------------------------
		//! メニューで決めた項目を行う。
		//! @detail GAME START はゲームのSceneへ切り替え、OPTIONS は設定画面を開き、EXIT は暗転してから終える。
		//----------------------------------------------------------------------------
		void TitleScreen::Decide(MenuItem item)
		{
			switch (item) {
			case MenuItem::GameStart:
				// 暗転してから切り替える（今のSceneを、更新の途中で壊さない）。
				// ステージが始まった時から、クリックせずにマウスで視点を回せるよう、作られるカメラに取り込みを頼む
				// （企画書「プレイヤーの操作」）。
				PlayerCamera::RequestMouseLockOnNextInit();
				Manager::SceneManager::Instance().ChangeScene(Scene::SceneType::Game);
				m_isDecided = true;
				break;
			case MenuItem::Options:
				m_options.Open();
				break;
			case MenuItem::Exit:
				// 暗転してから、窓の閉じるボタンと同じ経路で終える。
				Manager::SceneManager::Instance().QuitWithFade();
				m_isDecided = true;
				m_isQuitting = true;
				break;
			default:
				break;
			}
		}

		//----------------------------------------------------------------------------
		//! ゲームUIへの登録を解き、画像・加算の重ね方・メニュー・設定画面・粒を手放す。
		//----------------------------------------------------------------------------
		void TitleScreen::Uninit()
		{
			Engine::GameUI::Unregister(m_uiFunctionId);
			m_uiFunctionId = Engine::InvalidGameUIFunctionId;
			for (auto& layer : m_layers) {
				layer.reset();
			}
			m_additive.Reset();
			m_menu.Clear();
			m_options.Unload();
			m_particles.Clear();
		}

		//----------------------------------------------------------------------------
		//! タイトルの絵・光・粒・メニュー・設定画面を、ゲームUIの背景へ描く。
		//! @detail ゲームUIから毎フレーム呼ばれる。ImGuiの背景の描画先（GetBackgroundDrawList）へ描く。
		//! 初めての明るさの調整の間は、調整画面だけを描く。
		//----------------------------------------------------------------------------
		void TitleScreen::DrawOverlay()
		{
			if (!ImGui::GetCurrentContext()) {
				return;
			}
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			if (!viewport || viewport->Size.x <= 0.0f || viewport->Size.y <= 0.0f) {
				return;
			}
			ImDrawList* drawList = ImGui::GetBackgroundDrawList();
			if (!drawList) {
				return;
			}
			const CanvasLayout layout = UI::ComputeLayout(viewport->Pos.x, viewport->Pos.y, viewport->Size.x, viewport->Size.y);
			const ImVec2 viewportMax(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y);
			// 初めての明るさの調整は、タイトルの絵より前（黒い画面だけ）。
			if (m_isCalibratingBrightness) {
				m_options.Draw(*drawList, layout, viewport->Pos, viewportMax, 1.0f);
				return;
			}
			const auto layer = [this](Layer kind) -> const std::shared_ptr<Engine::Resource::TextureResource>& {
				return m_layers[static_cast<std::size_t>(kind)];
			};

			// 絵が画面を覆いきらない時（画像が無い時など）の下地。
			drawList->AddRectFilled(viewport->Pos, ImVec2(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y), IM_COL32(4, 6, 8, 255));
			const float light = GetLightLevel();
			// 暗い絵の上へ、明かりの当たった絵を「光の形×その時の明るさ」の不透明度で重ねる。
			DrawFullLayer(*drawList, layout, layer(Layer::Dark));
			DrawFullLayer(*drawList, layout, layer(Layer::LitFixture), ToColor(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), light));
			DrawFullLayer(*drawList, layout, layer(Layer::LitExit));

			// 光のにじみと蛍光管は、加算で重ねる。
			m_additive.Begin(*drawList);
			DrawFullLayer(*drawList, layout, layer(Layer::GlowFixture), ToColor(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), light));
			DrawFullLayer(*drawList, layout, layer(Layer::GlowExit));
			drawList->AddRectFilled(layout.ToScreen(TubeLeft, TubeTop), layout.ToScreen(TubeLeft + TubeWidth, TubeTop + TubeHeight),
				ToColor(TubeColor, TubeMinimumOpacity + (1.0f - TubeMinimumOpacity) * light));
			UI::AdditiveBlend::End(*drawList);
			drawList->AddRectFilled(layout.ToScreen(TubeLeft, TubeTop), layout.ToScreen(TubeLeft + TubeEndWidth, TubeTop + TubeHeight), ToColor(TubeEndColor));
			drawList->AddRectFilled(layout.ToScreen(TubeLeft + TubeWidth - TubeEndWidth, TubeTop),
				layout.ToScreen(TubeLeft + TubeWidth, TubeTop + TubeHeight), ToColor(TubeEndColor));

			// ロッカーの通気口の目（まばたきの間は描かない）。
			if (std::fmod(m_elapsedSeconds, BlinkIntervalSeconds) >= BlinkSeconds) {
				const ImTextureID glow = ToTextureId(layer(Layer::GlowSoft));
				m_additive.Begin(*drawList);
				for (const ImVec2& eye : EyePositions) {
					DrawGlow(*drawList, layout, glow, eye, EyeGlowRadius, ToColor(EyeGlowColor, EyeOpacity));
					drawList->AddEllipseFilled(layout.ToScreen(eye.x, eye.y), ImVec2(EyeRadius.x * layout.Scale, EyeRadius.y * layout.Scale),
						ToColor(EyeColor, EyeOpacity));
				}
				UI::AdditiveBlend::End(*drawList);
			}

			// 火花・水滴・ほこりと、火花が散った瞬間の閃き（加算）。
			{
				const ImTextureID glow = ToTextureId(layer(Layer::GlowSoft));
				const float dripInterval = (std::max)(m_dripIntervalSeconds, MinimumDripInterval);
				float dripPhase = std::fmod(m_elapsedSeconds - DripOffsetSeconds, dripInterval) / dripInterval;
				if (dripPhase < 0.0f) {
					dripPhase += 1.0f;
				}
				m_additive.Begin(*drawList);
				m_particles.Draw(*drawList, layout.Scale, layout.OriginX, layout.OriginY, glow, light, dripPhase, m_elapsedSeconds);
				// 火花を出す所（EmitParticles）と同じく、点き切ってからの秒数で数える。
				// 閃きだけが先に出ないようにするため。
				const float flickerTime = std::fmod(m_cycleSeconds, (std::max)(m_flickerIntervalSeconds, MinimumFlickerInterval)) - FlickerStartSeconds;
				for (const float sparkTime : SparkTimes) {
					const float sinceSpark = flickerTime - sparkTime;
					if (sinceSpark >= 0.0f && sinceSpark <= SparkFlashSeconds) {
						DrawGlow(*drawList, layout, glow, SparkFlashCenter, SparkFlashRadius, ToColor(SparkFlashColor));
					}
				}
				UI::AdditiveBlend::End(*drawList);
			}

			DrawFullLayer(*drawList, layout, layer(Layer::Foreground));
			DrawFullLayer(*drawList, layout, layer(Layer::Vignette));

			// 粒状感。
			if (const ImTextureID noise = ToTextureId(layer(Layer::Noise))) {
				const float span = GrainTexturePixels * GrainPixelScale * layout.Scale;
				const float offsetU = static_cast<float>(m_grainSeed & 0xffu) / 256.0f;
				const float offsetV = static_cast<float>((m_grainSeed >> 8) & 0xffu) / 256.0f;
				drawList->AddImage(noise, viewport->Pos, ImVec2(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y),
					ImVec2(offsetU, offsetV), ImVec2(offsetU + viewport->Size.x / span, offsetV + viewport->Size.y / span),
					ToColor(ImVec4(1.0f, 1.0f, 1.0f, GrainOpacity)));
			}

			// 出だしの黒から場面へ。
			const float black = 1.0f - std::clamp(m_introSeconds / IntroBlackSeconds, 0.0f, 1.0f);
			if (black > 0.0f) {
				drawList->AddRectFilled(viewport->Pos, ImVec2(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y),
					ToColor(ImVec4(0.0f, 0.0f, 0.0f, 1.0f), black));
			}

			// メニューは、明かりが落ち着いてから下からふわっと出る。
			const float reveal = std::clamp((m_introSeconds - MenuShowSeconds) / MenuRevealSeconds, 0.0f, 1.0f);
			const float revealEased = 1.0f - (1.0f - reveal) * (1.0f - reveal);
			const float rise = MenuRiseDistance * (1.0f - revealEased);

			// 設定画面を開いている間は、メニューの代わりに設定画面を重ねる（後ろの絵は動いたまま暗くする）。
			// 開け閉めの間は、メニューと設定画面が入れ替わるように薄れる。
			const float menuOpacity = revealEased * (1.0f - m_options.GetVisibility());
			if (menuOpacity > 0.0f) {
				// メニューの後ろの暗い帯（左下ほど暗い）。
				drawList->AddRectFilledMultiColor(layout.ToScreen(MenuShadeLeft, MenuShadeTop), layout.ToScreen(MenuShadeRight, CanvasHeight),
					IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), ToColor(ImVec4(0.0f, 0.0f, 0.0f, MenuShadeOpacity), menuOpacity));

				// メニュー。選んでいる項目の見せ方はMenuList。
				m_menu.Draw(*drawList, layout, menuOpacity, rise);
			}
			if (m_options.IsVisible()) {
				m_options.Draw(*drawList, layout, viewport->Pos, viewportMax, 1.0f);
			}
		}

		//----------------------------------------------------------------------------
		//! 蛍光灯のちかちか・火花・水滴の間隔と量を、タイトル画面の調整値としてvisitorへ渡す。
		//! @detail 値はPropertyScope::Kind（種類ごとの値）で渡す。間隔は、ちかちかの表が収まる長さ・水滴の最短の間隔より短くできない。
		//----------------------------------------------------------------------------
		void TitleScreen::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			visitor.Float("flickerInterval", "蛍光灯がちかちかする間隔（秒）", m_flickerIntervalSeconds, { MinimumFlickerInterval, 120.0f, "%.1f" });
			visitor.Int("sparkCount", "1回に散る火花の数", m_particleSettings.SparkCount, 0, 60);
			visitor.Float("sparkBounce", "火花が跳ね返った後に残る縦の速さの割合", m_particleSettings.SparkBounce, { 0.0f, 0.9f, "%.2f" });
			visitor.Float("dripInterval", "水滴が垂れる間隔（秒）", m_dripIntervalSeconds, { MinimumDripInterval, 30.0f, "%.1f" });
		}
	} // namespace Component
} // namespace Game
