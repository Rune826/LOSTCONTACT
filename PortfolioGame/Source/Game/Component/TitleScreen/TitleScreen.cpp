#include "TitleScreen.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

#include <Windows.h>
#include <d3d11.h>

#include "../../Manager/SceneManager/SceneManager.h"
#include "../../Scene/SceneType.h"
#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Manager/TextureManager/TextureManager.h"
#include "../../../Engine/Renderer/Renderer.h"
#include "../../../Engine/Resource/Texture/TextureResource.h"
#include "../../../Engine/Utility/Debug.h"
#include "../../../Engine/Utility/DebugUI.h"
#include "../../../Library/Imgui/imgui.h"

namespace Game {
	namespace Component {
		namespace {
			// 絵を置く座標の大きさ（見本と同じ。画像は1.5倍の1920x1080で持つ）。
			constexpr float CanvasWidth = 1280.0f;
			constexpr float CanvasHeight = 720.0f;
			constexpr const char* LayerFolder = "Assets/Texture/Title/";
			constexpr const char* LayerFiles[] = {
				"dark", "lit_fixture", "lit_exit", "glow_fixture", "glow_exit", "foreground", "vignette",
				"glow_soft", "noise",
				"menu_game_start", "menu_options", "menu_exit",
			};
			static_assert(std::size(LayerFiles) == 12, "Layerと画像の名前の数を合わせる");

			// 蛍光灯のちかちか。間隔ごとの頭からこの秒数が経った所で始まり、下の表の通りに明るさが変わる（最初はタイトルを出して少し後）。
			constexpr float FlickerStartSeconds = 4.6f;
			struct FlickerStep {
				float Time;		// ちかちかが始まってからの秒数
				float Level;	// そこからの明るさ
			};
			constexpr FlickerStep FlickerSteps[] = {
				{ 0.00f, 0.04f }, { 0.06f, 1.0f }, { 0.14f, 0.04f }, { 0.26f, 0.55f }, { 0.32f, 0.04f },
				{ 0.68f, 0.04f }, { 0.74f, 1.0f }, { 0.80f, 0.18f }, { 0.87f, 1.0f },
			};
			// ちかちかの中で火花が散る時（ちかちかが始まってからの秒数。消えた直後と、もう一度点いた所）。
			constexpr float SparkTimes[] = { 0.02f, 0.75f };
			// 火花が散った瞬間の、蛍光灯の右端の閃き。
			constexpr ImVec2 SparkFlashCenter(1012.0f, 182.0f);
			constexpr float SparkFlashRadius = 60.0f;
			constexpr float SparkFlashSeconds = 0.08f;
			const ImVec4 SparkFlashColor(1.0f, 230.0f / 255.0f, 180.0f / 255.0f, 0.8f);
			// 水滴を落とす時（間隔ごとの頭からの秒数）。最初の1滴は、タイトルを出して少し後。
			constexpr float DripOffsetSeconds = 2.4f;
			constexpr float MinimumDripInterval = 0.5f;
			// ちかちかの表が収まるよう、間隔はこれより短くしない。
			constexpr float MinimumFlickerInterval = FlickerStartSeconds + 1.0f;
			// 点いている間の、蛍光灯のかすかなうなり（明るさの揺れ）。
			constexpr float HumDepth = 0.03f;

			// 蛍光管（光っている線）と、古い蛍光管の黒ずんだ両端。
			constexpr float TubeLeft = 250.0f;
			constexpr float TubeTop = 178.0f;
			constexpr float TubeWidth = 780.0f;
			constexpr float TubeHeight = 4.0f;
			constexpr float TubeEndWidth = 24.0f;
			const ImVec4 TubeColor(230.0f / 255.0f, 244.0f / 255.0f, 234.0f / 255.0f, 1.0f);
			const ImVec4 TubeEndColor(26.0f / 255.0f, 28.0f / 255.0f, 24.0f / 255.0f, 0.82f);
			// 消えている時も、蛍光管はうっすら見える。
			constexpr float TubeMinimumOpacity = 0.12f;

			// 真ん中のロッカーの通気口から覗く、主人公の目。時々まばたきする。
			constexpr ImVec2 EyePositions[] = { ImVec2(216.0f, 386.5f), ImVec2(232.0f, 386.5f) };
			constexpr float EyeGlowRadius = 7.0f;
			constexpr ImVec2 EyeRadius(2.6f, 1.5f);
			constexpr float EyeOpacity = 0.9f;
			constexpr float BlinkIntervalSeconds = 4.3f;
			constexpr float BlinkSeconds = 0.13f;
			const ImVec4 EyeColor(240.0f / 255.0f, 245.0f / 255.0f, 235.0f / 255.0f, 1.0f);
			const ImVec4 EyeGlowColor(230.0f / 255.0f, 240.0f / 255.0f, 225.0f / 255.0f, 0.6f);

			// 粒状感。ノイズの画像（256画素四方）を、画像の1画素が絵の約1.5画素になる細かさで敷き、毎フレームずらす。
			constexpr float GrainTexturePixels = 256.0f;
			constexpr float GrainPixelScale = 1.5f;
			constexpr float GrainOpacity = 0.045f;

			// メニュー（左下に左寄せで縦に並べる）。字の画像は2倍の大きさで作ってあり、左に2の余白がある。
			constexpr float MenuX = 200.0f;
			constexpr float MenuY = 634.0f;		// 1つ目の項目の中心の高さ
			constexpr float MenuSpacing = 30.0f;
			constexpr float MenuImageScale = 2.0f;
			constexpr float MenuImagePadding = 2.0f;
			// 指している範囲（項目の中心からの上下と、左右の端）。
			constexpr float MenuHitHalfHeight = 14.0f;
			constexpr float MenuHitLeft = MenuX - 24.0f;
			constexpr float MenuHitRight = MenuX + 220.0f;
			// 選んでいる項目の左の縦線。
			constexpr float MarkerOffsetX = -16.0f;
			constexpr float MarkerWidth = 4.0f;
			constexpr float MarkerHalfHeight = 9.0f;
			const ImVec4 SelectedColor(235.0f / 255.0f, 230.0f / 255.0f, 217.0f / 255.0f, 1.0f);
			const ImVec4 UnselectedColor(148.0f / 255.0f, 156.0f / 255.0f, 162.0f / 255.0f, 0.62f);
			const ImVec4 MarkerColor(200.0f / 255.0f, 168.0f / 255.0f, 104.0f / 255.0f, 1.0f);

			// OPTIONSを決めた時の知らせ（設定画面はまだ無い）。
			constexpr const char* OptionsNotice = "設定画面は準備中です";
			constexpr float OptionsNoticeSeconds = 2.5f;
			constexpr float OptionsNoticeFadeSeconds = 0.5f;
			constexpr float OptionsNoticeFontSize = 18.0f;
			constexpr float OptionsNoticeOffsetX = 150.0f;

			// 1280x720の絵の座標を、画面の画素へ移す。画面いっぱいに覆うよう拡大し、はみ出た端を切る。
			struct CanvasLayout {
				float Scale = 1.0f;
				float OriginX = 0.0f;
				float OriginY = 0.0f;

				ImVec2 ToScreen(float x, float y) const noexcept { return ImVec2(OriginX + x * Scale, OriginY + y * Scale); }
				ImVec2 ToCanvas(float x, float y) const noexcept { return ImVec2((x - OriginX) / Scale, (y - OriginY) / Scale); }
			};

			CanvasLayout ComputeLayout(float x, float y, float width, float height) noexcept
			{
				CanvasLayout layout;
				layout.Scale = (std::max)(width / CanvasWidth, height / CanvasHeight);
				if (!(layout.Scale > 0.0f)) {
					layout.Scale = 1.0f;
				}
				layout.OriginX = x + (width - CanvasWidth * layout.Scale) * 0.5f;
				layout.OriginY = y + (height - CanvasHeight * layout.Scale) * 0.5f;
				return layout;
			}

			ImTextureID ToTextureId(const std::shared_ptr<Engine::Resource::TextureResource>& texture) noexcept
			{
				return texture ? reinterpret_cast<ImTextureID>(texture->GetShaderResourceView()) : nullptr;
			}

			ImU32 ToColor(const ImVec4& color, float opacity = 1.0f) noexcept
			{
				return ImGui::ColorConvertFloat4ToU32(ImVec4(color.x, color.y, color.z, std::clamp(color.w * opacity, 0.0f, 1.0f)));
			}

			// 間隔intervalごとに、頭からoffset秒の時を、previousからcurrentまでの間に過ぎたか。
			bool HasPassed(float previous, float current, float interval, float offset) noexcept
			{
				if (!(current > previous) || !(interval > 0.0f)) {
					return false;
				}
				return std::floor((current - offset) / interval) > std::floor((previous - offset) / interval);
			}

			// 加算の重ね方へ切り替える（ImGuiの描画の途中で呼ばれる）。
			void SetAdditiveBlend(const ImDrawList* drawList, const ImDrawCmd* command)
			{
				(void)drawList;
				ID3D11DeviceContext* context = Engine::Renderer::GetDeviceContext();
				if (context && command && command->UserCallbackData) {
					const float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
					context->OMSetBlendState(static_cast<ID3D11BlendState*>(command->UserCallbackData), blendFactor, 0xffffffffu);
				}
			}

			// 丸くぼけた光を、中心と半径（絵の座標）で置く。
			void DrawGlow(ImDrawList& drawList, const CanvasLayout& layout, ImTextureID glow, ImVec2 center, float radius, ImU32 color)
			{
				if (glow) {
					drawList.AddImage(glow, layout.ToScreen(center.x - radius, center.y - radius),
						layout.ToScreen(center.x + radius, center.y + radius), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), color);
				}
			}

			// 層の画像を、絵全体（1280x720）へ重ねる。
			void DrawFullLayer(ImDrawList& drawList, const CanvasLayout& layout,
				const std::shared_ptr<Engine::Resource::TextureResource>& texture, ImU32 color = IM_COL32_WHITE)
			{
				const ImTextureID id = ToTextureId(texture);
				if (id) {
					drawList.AddImage(id, layout.ToScreen(0.0f, 0.0f), layout.ToScreen(CanvasWidth, CanvasHeight),
						ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), color);
				}
			}
		}

		TitleScreen::TitleScreen() noexcept = default;
		TitleScreen::~TitleScreen() = default;

		void TitleScreen::Init()
		{
			LoadLayers();
			// 加算の重ね方（色×不透明度を、下の色へ足す）。作れなければ、光のにじみはふだんの重ね方で描く。
			if (ID3D11Device* device = Engine::Renderer::GetDevice()) {
				D3D11_BLEND_DESC desc = {};
				desc.RenderTarget[0].BlendEnable = TRUE;
				desc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
				desc.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
				desc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
				desc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
				desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
				desc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
				desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
				if (FAILED(device->CreateBlendState(&desc, m_additiveBlend.ReleaseAndGetAddressOf()))) {
					Engine::LogError("タイトル画面の加算の重ね方を作れませんでした（光のにじみは、ふだんの重ね方で描きます）。");
					m_additiveBlend.Reset();
				}
			}
			// ゲームから戻ってきた時も、カーソルを出してメニューをマウスで選べるようにする。
			Engine::Manager::InputManager::Instance().SetMouseLocked(false);
			m_overlayFunctionId = Engine::DebugUI::RegisterOverlayFunction([this]() {
				DrawOverlay();
			});
		}

		void TitleScreen::LoadLayers()
		{
			Engine::Manager::TextureManager& textures = Engine::Manager::TextureManager::Instance();
			for (std::size_t i = 0; i < m_layers.size(); ++i) {
				const std::string path = std::string(LayerFolder) + LayerFiles[i] + ".png";
				// ImGuiは書き出し先（8ビットのUNORM）へ値をそのまま書くので、色の画像でもsRGBからリニアへ直させない。
				m_layers[i] = textures.Load(path, Engine::Resource::TextureColorSpace::Linear);
				if (!m_layers[i]) {
					Engine::LogError("タイトル画面の画像を読み込めませんでした（その層は描きません）: " + path + " " + textures.GetLastError());
				}
			}
		}

		void TitleScreen::Update(float deltaTime)
		{
			if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
				const float previousSeconds = m_elapsedSeconds;
				// 長く出したままでも秒数の細かさが落ちないよう、1時間ごとに巻き戻す（その時だけ、明滅とまばたきの間合いが少しずれる）。
				m_elapsedSeconds += deltaTime;
				if (m_elapsedSeconds > 3600.0f) {
					m_elapsedSeconds -= 3600.0f;
				}
				EmitParticles(previousSeconds);
				m_particles.Update(deltaTime, m_particleSettings);
			}
			m_grainSeed = m_grainSeed * 1664525u + 1013904223u;
			UpdateMenu(deltaTime);
		}

		float TitleScreen::GetLightLevel() const noexcept
		{
			const float interval = (std::max)(m_flickerIntervalSeconds, MinimumFlickerInterval);
			const float cycleTime = std::fmod(m_elapsedSeconds, interval) - FlickerStartSeconds;
			float level = 1.0f;
			for (const FlickerStep& step : FlickerSteps) {
				if (cycleTime >= step.Time) {
					level = step.Level;
				}
			}
			if (cycleTime < 0.0f) {
				level = 1.0f;
			}
			const float hum = 1.0f - HumDepth + HumDepth * std::sin(m_elapsedSeconds * 53.0f) * std::sin(m_elapsedSeconds * 7.3f);
			return std::clamp(level * hum, 0.0f, 1.0f);
		}

		void TitleScreen::EmitParticles(float previousSeconds)
		{
			const float flickerInterval = (std::max)(m_flickerIntervalSeconds, MinimumFlickerInterval);
			for (std::size_t i = 0; i < std::size(SparkTimes); ++i) {
				if (HasPassed(previousSeconds, m_elapsedSeconds, flickerInterval, FlickerStartSeconds + SparkTimes[i])) {
					// ちかちかの回ごと・1回の中の何度目かで、散り方を変える。
					const unsigned int round = static_cast<unsigned int>(m_elapsedSeconds / flickerInterval);
					m_particles.EmitSparks(round * 31u + static_cast<unsigned int>(i) * 7u + 3u, m_particleSettings);
				}
			}
			const float dripInterval = (std::max)(m_dripIntervalSeconds, MinimumDripInterval);
			if (HasPassed(previousSeconds, m_elapsedSeconds, dripInterval, DripOffsetSeconds)) {
				m_particles.ReleaseDrop();
			}
		}

		void TitleScreen::BeginAdditive(ImDrawList& drawList) const
		{
			if (m_additiveBlend) {
				drawList.AddCallback(SetAdditiveBlend, m_additiveBlend.Get());
			}
		}

		void TitleScreen::EndAdditive(ImDrawList& drawList)
		{
			drawList.AddCallback(ImDrawCallback_ResetRenderState, nullptr);
		}

		void TitleScreen::UpdateMenu(float deltaTime)
		{
			if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
				m_optionsNoticeSeconds = (std::max)(0.0f, m_optionsNoticeSeconds - deltaTime);
			}
			if (m_isDecided) {
				return;
			}

			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			constexpr int ItemCount = static_cast<int>(MenuItem::Count);
			if (input.IsKeyTriggered(DIK_UP) || input.IsKeyTriggered(DIK_W)) {
				m_selected = (m_selected + ItemCount - 1) % ItemCount;
			}
			if (input.IsKeyTriggered(DIK_DOWN) || input.IsKeyTriggered(DIK_S)) {
				m_selected = (m_selected + 1) % ItemCount;
			}

			const int mouseX = input.GetMouseX();
			const int mouseY = input.GetMouseY();
			const bool mouseMoved = mouseX != m_lastMouseX || mouseY != m_lastMouseY;
			m_lastMouseX = mouseX;
			m_lastMouseY = mouseY;
			const int hovered = HitTestMenu(static_cast<float>(mouseX), static_cast<float>(mouseY));
			if (mouseMoved && hovered >= 0) {
				m_selected = hovered;
			}

			if (input.IsKeyTriggered(DIK_RETURN) || input.IsKeyTriggered(DIK_NUMPADENTER) || input.IsKeyTriggered(DIK_SPACE)) {
				Decide(static_cast<MenuItem>(m_selected));
			}
			else if (hovered >= 0 && input.IsMouseTriggered(Engine::Manager::InputManager::LEFT)) {
				m_selected = hovered;
				Decide(static_cast<MenuItem>(hovered));
			}
		}

		void TitleScreen::Decide(MenuItem item)
		{
			switch (item) {
			case MenuItem::GameStart:
				// 切り替えは次のフレームの冒頭（今のSceneを、更新の途中で壊さない）。
				Manager::SceneManager::Instance().ChangeScene(Scene::SceneType::Game);
				m_isDecided = true;
				break;
			case MenuItem::Options:
				m_optionsNoticeSeconds = OptionsNoticeSeconds;
				break;
			case MenuItem::Exit:
				// 窓の閉じるボタンと同じ経路で終える。
				PostMessage(Engine::Application::GetWindowHandle(), WM_CLOSE, 0, 0);
				m_isDecided = true;
				break;
			default:
				break;
			}
		}

		int TitleScreen::HitTestMenu(float screenX, float screenY) const
		{
			const float width = static_cast<float>(Engine::Application::GetScreenWidth());
			const float height = static_cast<float>(Engine::Application::GetScreenHeight());
			if (width <= 0.0f || height <= 0.0f) {
				return -1;
			}
			const ImVec2 point = ComputeLayout(0.0f, 0.0f, width, height).ToCanvas(screenX, screenY);
			if (point.x < MenuHitLeft || point.x > MenuHitRight) {
				return -1;
			}
			for (int i = 0; i < static_cast<int>(MenuItem::Count); ++i) {
				if (std::abs(point.y - (MenuY + MenuSpacing * static_cast<float>(i))) <= MenuHitHalfHeight) {
					return i;
				}
			}
			return -1;
		}

		void TitleScreen::Uninit()
		{
			Engine::DebugUI::UnregisterOverlayFunction(m_overlayFunctionId);
			m_overlayFunctionId = Engine::InvalidDebugFunctionId;
			for (auto& layer : m_layers) {
				layer.reset();
			}
			m_additiveBlend.Reset();
			m_particles.Clear();
		}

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
			const CanvasLayout layout = ComputeLayout(viewport->Pos.x, viewport->Pos.y, viewport->Size.x, viewport->Size.y);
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
			BeginAdditive(*drawList);
			DrawFullLayer(*drawList, layout, layer(Layer::GlowFixture), ToColor(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), light));
			DrawFullLayer(*drawList, layout, layer(Layer::GlowExit));
			drawList->AddRectFilled(layout.ToScreen(TubeLeft, TubeTop), layout.ToScreen(TubeLeft + TubeWidth, TubeTop + TubeHeight),
				ToColor(TubeColor, TubeMinimumOpacity + (1.0f - TubeMinimumOpacity) * light));
			EndAdditive(*drawList);
			drawList->AddRectFilled(layout.ToScreen(TubeLeft, TubeTop), layout.ToScreen(TubeLeft + TubeEndWidth, TubeTop + TubeHeight), ToColor(TubeEndColor));
			drawList->AddRectFilled(layout.ToScreen(TubeLeft + TubeWidth - TubeEndWidth, TubeTop),
				layout.ToScreen(TubeLeft + TubeWidth, TubeTop + TubeHeight), ToColor(TubeEndColor));

			// ロッカーの通気口の目（まばたきの間は描かない）。
			if (std::fmod(m_elapsedSeconds, BlinkIntervalSeconds) >= BlinkSeconds) {
				const ImTextureID glow = ToTextureId(layer(Layer::GlowSoft));
				BeginAdditive(*drawList);
				for (const ImVec2& eye : EyePositions) {
					DrawGlow(*drawList, layout, glow, eye, EyeGlowRadius, ToColor(EyeGlowColor, EyeOpacity));
					drawList->AddEllipseFilled(layout.ToScreen(eye.x, eye.y), ImVec2(EyeRadius.x * layout.Scale, EyeRadius.y * layout.Scale),
						ToColor(EyeColor, EyeOpacity));
				}
				EndAdditive(*drawList);
			}

			// 火花・水滴・ほこりと、火花が散った瞬間の閃き（加算）。
			{
				const ImTextureID glow = ToTextureId(layer(Layer::GlowSoft));
				const float dripInterval = (std::max)(m_dripIntervalSeconds, MinimumDripInterval);
				float dripPhase = std::fmod(m_elapsedSeconds - DripOffsetSeconds, dripInterval) / dripInterval;
				if (dripPhase < 0.0f) {
					dripPhase += 1.0f;
				}
				BeginAdditive(*drawList);
				m_particles.Draw(*drawList, layout.Scale, layout.OriginX, layout.OriginY, glow, light, dripPhase, m_elapsedSeconds);
				const float flickerTime = std::fmod(m_elapsedSeconds, (std::max)(m_flickerIntervalSeconds, MinimumFlickerInterval)) - FlickerStartSeconds;
				for (const float sparkTime : SparkTimes) {
					const float sinceSpark = flickerTime - sparkTime;
					if (sinceSpark >= 0.0f && sinceSpark <= SparkFlashSeconds) {
						DrawGlow(*drawList, layout, glow, SparkFlashCenter, SparkFlashRadius, ToColor(SparkFlashColor));
					}
				}
				EndAdditive(*drawList);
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

			// メニュー。
			for (int i = 0; i < static_cast<int>(MenuItem::Count); ++i) {
				const float y = MenuY + MenuSpacing * static_cast<float>(i);
				const bool isSelected = i == m_selected;
				const auto& image = layer(static_cast<Layer>(static_cast<int>(Layer::MenuGameStart) + i));
				if (isSelected) {
					drawList->AddRectFilled(layout.ToScreen(MenuX + MarkerOffsetX, y - MarkerHalfHeight),
						layout.ToScreen(MenuX + MarkerOffsetX + MarkerWidth, y + MarkerHalfHeight), ToColor(MarkerColor));
				}
				const ImTextureID id = ToTextureId(image);
				if (id) {
					const float width = static_cast<float>(image->GetWidth()) / MenuImageScale;
					const float height = static_cast<float>(image->GetHeight()) / MenuImageScale;
					const float left = MenuX - MenuImagePadding;
					drawList->AddImage(id, layout.ToScreen(left, y - height * 0.5f), layout.ToScreen(left + width, y + height * 0.5f),
						ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), ToColor(isSelected ? SelectedColor : UnselectedColor));
				}
			}

			if (m_optionsNoticeSeconds > 0.0f) {
				ImFont* font = Engine::DebugUI::GetOverlayInstructionFont();
				const float opacity = std::clamp(m_optionsNoticeSeconds / OptionsNoticeFadeSeconds, 0.0f, 1.0f);
				const float y = MenuY + MenuSpacing * static_cast<float>(static_cast<int>(MenuItem::Options));
				const float fontSize = OptionsNoticeFontSize * layout.Scale;
				drawList->AddText(font, fontSize, layout.ToScreen(MenuX + OptionsNoticeOffsetX, y - OptionsNoticeFontSize * 0.5f),
					ToColor(UnselectedColor, opacity / UnselectedColor.w), OptionsNotice);
			}
		}

		void TitleScreen::Reflect(Engine::Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Editor::PropertyScope::Kind);
			visitor.Float("flickerInterval", "蛍光灯がちかちかする間隔（秒）", m_flickerIntervalSeconds, { MinimumFlickerInterval, 120.0f, "%.1f" });
			visitor.Int("sparkCount", "1回に散る火花の数", m_particleSettings.SparkCount, 0, 60);
			visitor.Float("sparkBounce", "火花が跳ね返った後に残る縦の速さの割合", m_particleSettings.SparkBounce, { 0.0f, 0.9f, "%.2f" });
			visitor.Float("dripInterval", "水滴が垂れる間隔（秒）", m_dripIntervalSeconds, { MinimumDripInterval, 30.0f, "%.1f" });
		}
	} // namespace Component
} // namespace Game
