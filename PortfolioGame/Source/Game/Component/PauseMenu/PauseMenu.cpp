//! @file PauseMenu.cpp
//! @brief PauseMenuコンポーネントの実装

#include "PauseMenu.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

#include "../../Core/GamePause.h"
#include "../../Manager/SceneManager/SceneManager.h"
#include "../../Scene/SceneType.h"
#include "../../UI/MenuSounds/MenuSounds.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Resource/Texture/TextureResource.h"
#include "../../../Engine/Utility/DebugUI/DebugUI.h"
#include "../../../Engine/Utility/GameUI/GameUI.h"

namespace Game {
	namespace Component {
		namespace {
			//! 画像を置いているフォルダー。
			constexpr const char* ImageFolder = "Assets/Texture/Title/";
			//! 画像の名前（拡張子なし。PauseMenu::Imageの順）。
			constexpr const char* ImageFiles[] = { "menu_restart", "menu_options", "menu_quit", "spray_band", "pause_heading", "vignette", "noise" };
			static_assert(std::size(ImageFiles) == 7, "Imageと画像の名前の数を合わせる");

			//! 見出し「PAUSED」の中心の高さ（絵の座標）。
			constexpr float HeadingCenterY = 252.0f;
			//! 見出しの画像を作った倍率（画像は2倍の大きさで作ってある）。
			constexpr float HeadingImageScale = 2.0f;
			//! 開く時に幕と文字が出切るまでの秒数（企画書「画面の切り替わり」）。
			constexpr float OpenSeconds = 0.2f;
			//! 閉じる時に薄れきるまでの秒数（企画書「画面の切り替わり」）。
			constexpr float CloseSeconds = 0.2f;
			constexpr float OpenRiseDistance = 8.0f;	//!< 開く時に下から上がってくる距離（絵の座標）
			//! 粒状感の画像の1辺の画素数（粒状感はタイトル画面と同じ細かさと濃さ）。
			constexpr float GrainTexturePixels = 256.0f;
			constexpr float GrainPixelScale = 1.5f;		//!< 粒状感の画像を広げる倍率
			constexpr float GrainOpacity = 0.045f;		//!< 粒状感の不透明度

			//! メニューと見出しの中心のX（画面の中央に、中央寄せで縦に並べる）。
			constexpr float MenuCenterX = 640.0f;
			constexpr float MenuFirstY = 410.0f;		//!< メニューの最初の項目のY（絵の座標）
			constexpr float MenuSpacing = 58.0f;		//!< メニューの項目の間隔
			//! 止めた場面の上に掛ける暗い幕の不透明度。
			constexpr float VeilOpacity = 0.65f;
		}

		//----------------------------------------------------------------------------
		//! 閉じた状態で作る。画像はInitで読む。
		//----------------------------------------------------------------------------
		PauseMenu::PauseMenu() noexcept = default;
		//----------------------------------------------------------------------------
		//! 破棄する。持っている画像・メニュー・設定画面も一緒に破棄される。
		//----------------------------------------------------------------------------
		PauseMenu::~PauseMenu() = default;

		//----------------------------------------------------------------------------
		//! 画像と設定画面を読み、メニューを並べ、描画の関数をGameUIへ登録する。
		//! @detail 閉じた状態から始め、ゲームを止める旗も下ろしておく。
		//----------------------------------------------------------------------------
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
			m_options.Load();
			m_isOpen = false;
			m_isDecided = false;
			GamePause::SetPaused(false);
			m_uiFunctionId = Engine::GameUI::Register([this]() {
				DrawOverlay();
			});
		}

		//----------------------------------------------------------------------------
		//! GameUIへの登録を外し、ゲームを止める旗を下ろして、メニュー・設定画面・画像を手放す。
		//----------------------------------------------------------------------------
		void PauseMenu::Uninit()
		{
			Engine::GameUI::Unregister(m_uiFunctionId);
			m_uiFunctionId = Engine::InvalidGameUIFunctionId;
			// Sceneが替わったら、必ず動き出す（止めたまま次のSceneへ持ち越さない）。
			GamePause::SetPaused(false);
			m_isOpen = false;
			m_menu.Clear();
			m_options.Unload();
			for (auto& image : m_images) {
				image.reset();
			}
		}

		//----------------------------------------------------------------------------
		//! ESCで開閉し、開いている間はメニューを動かす。
		//! @detail GameSceneが毎フレーム、ほかの物の更新より先に呼ぶ（止めている間も）。
		//! 出ている度合いと粒状感の乱数の種は、決めた後も進め続ける。
		//----------------------------------------------------------------------------
		void PauseMenu::Tick(float deltaTime)
		{
			if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
				m_visibility = m_isOpen ? (std::min)(m_visibility + deltaTime / OpenSeconds, 1.0f)
					: (std::max)(m_visibility - deltaTime / CloseSeconds, 0.0f);
			}
			m_grainSeed = m_grainSeed * 1664525u + 1013904223u;
			if (m_isDecided) {
				return;
			}
			// 設定画面を開いている間は、設定画面だけが入力を受け取る（ESC で閉じると、一時停止のメニューへ戻る）。
			// 閉じた後も、薄れきるまで動かす（閉じたフレームの ESC は、一時停止へ渡さない）。
			const bool optionsWasOpen = m_isOpen && m_options.IsOpen();
			if (m_options.IsVisible()) {
				m_options.Update(deltaTime);
			}
			if (optionsWasOpen) {
				return;
			}
			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			// エディタを出している間（Debug）は、ESCをエディタの窓に任せる。
			const bool escPressed = input.IsKeyTriggered(DIK_ESCAPE) && !Engine::DebugUI::IsEditing();
			if (!m_isOpen) {
				// 暗転して次のSceneへ向かう途中（R のやり直しなど）は開かない。
				// 開くとマウスの取り込みを解いたままSceneが替わり、作り直したカメラが取り込み直さない。
				if (escPressed && !Manager::SceneManager::Instance().IsFadingOut()) {
					Open();
				}
				return;
			}
			// ESCで閉じてゲームへ戻る時は、選択の音を鳴らす。
			if (escPressed) {
				UI::MenuSounds::PlayMove();
				Close();
				return;
			}
			m_menu.Update(deltaTime);
			const int decided = m_menu.HandleInput();
			if (decided >= 0) {
				Decide(static_cast<Item>(decided));
			}
		}

		//----------------------------------------------------------------------------
		//! 開いてゲームを止め、カーソルを出してOPTIONSを選ぶ。
		//! @detail 開いた時にマウスを取り込んでいたかを覚えておき、閉じる時・やり直す時に戻す。
		//----------------------------------------------------------------------------
		void PauseMenu::Open()
		{
			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			m_wasMouseLocked = input.IsMouseLocked();
			// カーソルを出して、メニューをマウスでも選べるようにする。
			input.SetMouseLocked(false);
			// うっかりEnterで、やり直し・タイトルへ戻るを起こさないよう、OPTIONSを選んで開く。
			m_menu.Select(static_cast<int>(Item::Options), true);
			// 閉じて薄れている途中で開き直した時は、今の濃さから戻す。
			m_isOpen = true;
			GamePause::SetPaused(true);
		}

		//----------------------------------------------------------------------------
		//! 閉じてゲームを動かし、開く前にマウスを取り込んでいれば取り込み直す。
		//! @detail 見た目は、この後Tickで薄れて消える。
		//----------------------------------------------------------------------------
		void PauseMenu::Close()
		{
			m_isOpen = false;
			GamePause::SetPaused(false);
			if (m_wasMouseLocked) {
				Engine::Manager::InputManager::Instance().SetMouseLocked(true);
			}
		}

		//----------------------------------------------------------------------------
		//! 選んだ項目を実行する。
		//! @detail RESTARTはステージを作り直し、QUITはタイトル画面へ切り替える（どちらも、それ以降の入力は受け付けない）。
		//! OPTIONSは設定画面を開く（閉じると一時停止のメニューへ戻る）。
		//----------------------------------------------------------------------------
		void PauseMenu::Decide(Item item)
		{
			switch (item) {
			case Item::Restart:
				// マウスの取り込みを開く前に戻してから作り直す（カメラが作り直しの後も取り込み直せるように）。
				if (m_wasMouseLocked) {
					Engine::Manager::InputManager::Instance().SetMouseLocked(true);
				}
				// 暗転してから切り替える（今のSceneを、更新の途中で壊さない）。止める旗はUninitで下ろす。
				Manager::SceneManager::Instance().ChangeScene(Scene::SceneType::Game);
				m_isDecided = true;
				break;
			case Item::Options:
				m_options.Open();
				break;
			case Item::Quit:
				Manager::SceneManager::Instance().ChangeScene(Scene::SceneType::Title);
				m_isDecided = true;
				break;
			default:
				break;
			}
		}

		//----------------------------------------------------------------------------
		//! 止めた場面の上に、暗い幕・周辺減光・見出し・メニュー・設定画面・粒状感を描く。
		//! @detail GameUIから呼ばれる。閉じて薄れきった後・ImGuiが無い・画面の大きさが0の時は何もしない。
		//----------------------------------------------------------------------------
		void PauseMenu::DrawOverlay()
		{
			// 閉じた後も、薄れきるまで描く。
			if ((!m_isOpen && m_visibility <= 0.0f) || !ImGui::GetCurrentContext()) {
				return;
			}
			const ImGuiViewport* viewport = ImGui::GetMainViewport();
			if (!viewport || viewport->Size.x <= 0.0f || viewport->Size.y <= 0.0f) {
				return;
			}
			// 結果の表示（GAME OVERなど）はImGuiのウィンドウで描くので、それより上へ重ねるため、前面の描画先へ描く。
			ImDrawList* drawList = ImGui::GetForegroundDrawList();
			if (!drawList) {
				return;
			}
			const UI::CanvasLayout layout = UI::ComputeLayout(viewport->Pos.x, viewport->Pos.y, viewport->Size.x, viewport->Size.y);
			const ImVec2 viewportMax(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y);

			const auto image = [this](Image kind) -> const std::shared_ptr<Engine::Resource::TextureResource>& {
				return m_images[static_cast<std::size_t>(kind)];
			};
			// 開く時に少し下からふわっと出て、閉じる時は薄れて消える。
			const float openEased = 1.0f - (1.0f - m_visibility) * (1.0f - m_visibility);
			const float rise = OpenRiseDistance * (1.0f - openEased);
			// 設定画面の開け閉めの間は、見出し・メニューと設定画面が入れ替わるように薄れる。
			const float menuOpacity = openEased * (1.0f - m_options.GetVisibility());

			// 止めた場面の上に、暗い幕と周辺減光。
			drawList->AddRectFilled(viewport->Pos, viewportMax, UI::ToColor(ImVec4(0.0f, 0.0f, 0.0f, VeilOpacity), openEased));
			if (const ImTextureID vignette = UI::ToTextureId(image(Image::Vignette))) {
				drawList->AddImage(vignette, layout.ToScreen(0.0f, 0.0f), layout.ToScreen(UI::CanvasWidth, UI::CanvasHeight),
					ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), UI::ToColor(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), openEased));
			}

			// 見出し「PAUSED」（壁の塗装と同じ、はげた塗料のステンシル）。
			const auto& heading = image(Image::Heading);
			// 設定画面を開いている間は、見出しとメニューの代わりに設定画面を描く。
			if (const ImTextureID id = menuOpacity > 0.0f ? UI::ToTextureId(heading) : ImTextureID{}) {
				const float width = static_cast<float>(heading->GetWidth()) / HeadingImageScale;
				const float height = static_cast<float>(heading->GetHeight()) / HeadingImageScale;
				const float top = HeadingCenterY - height * 0.5f + rise;
				drawList->AddImage(id, layout.ToScreen(MenuCenterX - width * 0.5f, top), layout.ToScreen(MenuCenterX + width * 0.5f, top + height),
					ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), UI::ToColor(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), menuOpacity));
			}

			if (menuOpacity > 0.0f) {
				m_menu.Draw(*drawList, layout, menuOpacity, rise);
			}
			if (m_options.IsVisible()) {
				m_options.Draw(*drawList, layout, viewport->Pos, viewportMax, openEased);
			}

			// 粒状感（タイトル画面と同じ）。
			if (const ImTextureID noise = UI::ToTextureId(image(Image::Noise))) {
				const float span = GrainTexturePixels * GrainPixelScale * layout.Scale;
				const float offsetU = static_cast<float>(m_grainSeed & 0xffu) / 256.0f;
				const float offsetV = static_cast<float>((m_grainSeed >> 8) & 0xffu) / 256.0f;
				drawList->AddImage(noise, viewport->Pos, viewportMax,
					ImVec2(offsetU, offsetV), ImVec2(offsetU + viewport->Size.x / span, offsetV + viewport->Size.y / span),
					UI::ToColor(ImVec4(1.0f, 1.0f, 1.0f, GrainOpacity), openEased));
			}
		}
	} // namespace Component
} // namespace Game
