#include "TitleScreen.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

#include <Windows.h>

#include "../../Manager/SceneManager/SceneManager.h"
#include "../../Scene/SceneType.h"
#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Editor/PropertyVisitor.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Manager/TextureManager/TextureManager.h"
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
				"dark", "lit_fixture", "lit_exit", "foreground", "vignette",
				"menu_game_start", "menu_options", "menu_exit",
			};
			static_assert(std::size(LayerFiles) == 8, "Layerと画像の名前の数を合わせる");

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
			UpdateMenu(deltaTime);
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
			DrawFullLayer(*drawList, layout, layer(Layer::Dark));
			DrawFullLayer(*drawList, layout, layer(Layer::LitFixture));
			DrawFullLayer(*drawList, layout, layer(Layer::LitExit));
			DrawFullLayer(*drawList, layout, layer(Layer::Foreground));
			DrawFullLayer(*drawList, layout, layer(Layer::Vignette));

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
			(void)visitor;
		}
	} // namespace Component
} // namespace Game
