#include "PauseMenu.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <iterator>
#include <string>

#include "../../Core/GamePause.h"
#include "../../Manager/SceneManager/SceneManager.h"
#include "../../Scene/SceneType.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Resource/Texture/TextureResource.h"
#include "../../../Engine/Utility/DebugUI.h"
#include "../../../Engine/Utility/GameUI.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr const char* ImageFolder = "Assets/Texture/Title/";
			constexpr const char* ImageFiles[] = { "menu_restart", "menu_options", "menu_quit", "spray_band" };
			static_assert(std::size(ImageFiles) == 4, "Imageと画像の名前の数を合わせる");

			// メニュー（画面の中央に、中央寄せで縦に並べる）。
			constexpr float MenuCenterX = 640.0f;
			constexpr float MenuFirstY = 410.0f;
			constexpr float MenuSpacing = 58.0f;
			// 止めた場面の上に掛ける暗い幕。
			constexpr float VeilOpacity = 0.65f;

			// OPTIONSを決めた時の知らせ（設定画面はまだ無い）。メニューの下に中央寄せで出す。
			constexpr const char* OptionsNotice = "設定画面は準備中です";
			constexpr float OptionsNoticeSeconds = 2.5f;
			constexpr float OptionsNoticeFadeSeconds = 0.5f;
			constexpr float OptionsNoticeFontSize = 20.0f;
			constexpr float OptionsNoticeGap = 58.0f;	// 最後の項目の中心からの下への距離
			const ImVec4 NoticeColor(170.0f / 255.0f, 178.0f / 255.0f, 184.0f / 255.0f, 1.0f);
		}

		PauseMenu::PauseMenu() noexcept = default;
		PauseMenu::~PauseMenu() = default;

		void PauseMenu::Init()
		{
			for (std::size_t i = 0; i < m_images.size(); ++i) {
				m_images[i] = UI::LoadOverlayTexture(std::string(ImageFolder) + ImageFiles[i] + ".png", "一時停止");
			}
			UI::MenuList::Layout layout;
			layout.Alignment = UI::MenuList::Align::Center;
			layout.AnchorX = MenuCenterX;
			layout.FirstY = MenuFirstY;
			layout.Spacing = MenuSpacing;
			m_menu.Setup({ m_images[static_cast<std::size_t>(Image::Restart)], m_images[static_cast<std::size_t>(Image::Options)],
				m_images[static_cast<std::size_t>(Image::Quit)] }, m_images[static_cast<std::size_t>(Image::SprayBand)], layout);
			m_isOpen = false;
			m_isDecided = false;
			GamePause::SetPaused(false);
			m_uiFunctionId = Engine::GameUI::Register([this]() {
				DrawOverlay();
			});
		}

		void PauseMenu::Uninit()
		{
			Engine::GameUI::Unregister(m_uiFunctionId);
			m_uiFunctionId = Engine::InvalidGameUIFunctionId;
			// Sceneが替わったら、必ず動き出す（止めたまま次のSceneへ持ち越さない）。
			GamePause::SetPaused(false);
			m_isOpen = false;
			m_menu.Clear();
			for (auto& image : m_images) {
				image.reset();
			}
		}

		void PauseMenu::Tick(float deltaTime)
		{
			if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
				m_optionsNoticeSeconds = (std::max)(0.0f, m_optionsNoticeSeconds - deltaTime);
			}
			if (m_isDecided) {
				return;
			}
			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			// エディタを出している間（Debug）は、ESCをエディタの窓に任せる。
			const bool escPressed = input.IsKeyTriggered(DIK_ESCAPE) && !Engine::DebugUI::IsEditing();
			if (!m_isOpen) {
				if (escPressed) {
					Open();
				}
				return;
			}
			if (escPressed) {
				Close();
				return;
			}
			m_menu.Update(deltaTime);
			const int decided = m_menu.HandleInput();
			if (decided >= 0) {
				Decide(static_cast<Item>(decided));
			}
		}

		void PauseMenu::Open()
		{
			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			m_wasMouseLocked = input.IsMouseLocked();
			// カーソルを出して、メニューをマウスでも選べるようにする。
			input.SetMouseLocked(false);
			// うっかりEnterで、やり直し・タイトルへ戻るを起こさないよう、OPTIONSを選んで開く。
			m_menu.Select(static_cast<int>(Item::Options), true);
			m_optionsNoticeSeconds = 0.0f;
			m_isOpen = true;
			GamePause::SetPaused(true);
		}

		void PauseMenu::Close()
		{
			m_isOpen = false;
			GamePause::SetPaused(false);
			if (m_wasMouseLocked) {
				Engine::Manager::InputManager::Instance().SetMouseLocked(true);
			}
		}

		void PauseMenu::Decide(Item item)
		{
			switch (item) {
			case Item::Restart:
				// マウスの取り込みを開く前に戻してから作り直す（カメラが作り直しの後も取り込み直せるように）。
				if (m_wasMouseLocked) {
					Engine::Manager::InputManager::Instance().SetMouseLocked(true);
				}
				// 切り替えは次のフレームの冒頭（今のSceneを、更新の途中で壊さない）。止める旗はUninitで下ろす。
				Manager::SceneManager::Instance().ChangeScene(Scene::SceneType::Game);
				m_isDecided = true;
				break;
			case Item::Options:
				m_optionsNoticeSeconds = OptionsNoticeSeconds;
				break;
			case Item::Quit:
				Manager::SceneManager::Instance().ChangeScene(Scene::SceneType::Title);
				m_isDecided = true;
				break;
			default:
				break;
			}
		}

		void PauseMenu::DrawOverlay()
		{
			if (!m_isOpen || !ImGui::GetCurrentContext()) {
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
			const UI::CanvasLayout layout = UI::ComputeLayout(viewport->Pos.x, viewport->Pos.y, viewport->Size.x, viewport->Size.y);
			const ImVec2 viewportMax(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y);

			// 止めた場面の上に暗い幕。
			drawList->AddRectFilled(viewport->Pos, viewportMax, UI::ToColor(ImVec4(0.0f, 0.0f, 0.0f, VeilOpacity)));

			m_menu.Draw(*drawList, layout, 1.0f, 0.0f);

			if (m_optionsNoticeSeconds > 0.0f) {
				ImFont* font = Engine::GameUI::GetInstructionFont();
				const float opacity = std::clamp(m_optionsNoticeSeconds / OptionsNoticeFadeSeconds, 0.0f, 1.0f);
				const float fontSize = OptionsNoticeFontSize * layout.Scale;
				const ImVec2 textSize = font ? font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, OptionsNotice) : ImVec2(0.0f, 0.0f);
				const float y = m_menu.GetItemCenterY(m_menu.GetCount() - 1) + OptionsNoticeGap;
				const ImVec2 center = layout.ToScreen(MenuCenterX, y);
				drawList->AddText(font, fontSize, ImVec2(center.x - textSize.x * 0.5f, center.y - textSize.y * 0.5f),
					UI::ToColor(NoticeColor, opacity), OptionsNotice);
			}
		}
	} // namespace Component
} // namespace Game
