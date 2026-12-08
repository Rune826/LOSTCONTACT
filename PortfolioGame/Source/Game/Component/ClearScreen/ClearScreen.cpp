#include "ClearScreen.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

#include "../PlayerCamera/PlayerCamera.h"
#include "../../Manager/SceneManager/SceneManager.h"
#include "../../Scene/SceneType.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Resource/Texture/TextureResource.h"
#include "../../../Engine/Utility/GameUI/GameUI.h"
#include "../../../Library/Imgui/imgui.h"

namespace Game {
	namespace Component {
		namespace {
			constexpr const char* ImageFolder = "Assets/Texture/Title/";
			constexpr const char* ImageFiles[] = {
				"dark", "lit_exit", "glow_exit", "vignette", "noise", "clear_heading", "menu_retry", "menu_title", "spray_band",
			};
			static_assert(std::size(ImageFiles) == 9, "Imageと画像の名前の数を合わせる");

			// 廊下の絵に掛ける暗い幕（壁に描いてあるタイトルの字を、見出しの邪魔にならないよう沈める）。
			constexpr float VeilOpacity = 0.55f;

			// 見出し「MISSION COMPLETE」（画像は2倍の大きさで作ってある）。横に長いので、さらに縮めて置く。
			constexpr float HeadingImageScale = 2.0f;
			constexpr float HeadingDrawScale = 0.75f;
			constexpr float HeadingCenterX = 640.0f;
			constexpr float HeadingCenterY = 290.0f;

			// メニュー（見出しの下に、中央寄せで縦に並べる。一時停止と同じ間）。
			constexpr float MenuCenterX = 640.0f;
			constexpr float MenuFirstY = 432.0f;
			constexpr float MenuSpacing = 58.0f;

			// Sceneの暗転が明け始めてから、見出しとメニューが出始めるまでの秒数と、出し切るまでの秒数・下から上がってくる距離。
			constexpr float RevealDelaySeconds = 0.3f;
			constexpr float RevealSeconds = 0.4f;
			constexpr float RevealRiseDistance = 8.0f;

			// 粒状感（タイトル画面と同じ細かさと濃さ）。
			constexpr float GrainTexturePixels = 256.0f;
			constexpr float GrainPixelScale = 1.5f;
			constexpr float GrainOpacity = 0.045f;

			// 層の画像を、絵全体（1280x720）へ重ねる。
			void DrawFullLayer(ImDrawList& drawList, const UI::CanvasLayout& layout,
				const std::shared_ptr<Engine::Resource::TextureResource>& texture, ImU32 color = IM_COL32_WHITE)
			{
				if (const ImTextureID id = UI::ToTextureId(texture)) {
					drawList.AddImage(id, layout.ToScreen(0.0f, 0.0f), layout.ToScreen(UI::CanvasWidth, UI::CanvasHeight),
						ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), color);
				}
			}
		}

		ClearScreen::ClearScreen() noexcept = default;
		ClearScreen::~ClearScreen() = default;

		void ClearScreen::Init()
		{
			for (std::size_t i = 0; i < m_images.size(); ++i) {
				m_images[i] = UI::LoadOverlayTexture(std::string(ImageFolder) + ImageFiles[i] + ".png", "クリア画面");
			}
			// 加算の重ね方（色×不透明度を、下の色へ足す）。作れなければ、光のにじみはふだんの重ね方で描く。
			m_additive.Create();
			UI::MenuList::Layout layout;
			layout.Alignment = UI::MenuList::Align::Center;
			layout.AnchorX = MenuCenterX;
			layout.FirstY = MenuFirstY;
			layout.Spacing = MenuSpacing;
			m_menu.Setup({ m_images[static_cast<std::size_t>(Image::Retry)], m_images[static_cast<std::size_t>(Image::Title)] },
				m_images[static_cast<std::size_t>(Image::SprayBand)], layout);
			m_menu.Select(static_cast<int>(Item::Retry), true);
			m_seconds = 0.0f;
			m_isDecided = false;
			// カーソルを出して、メニューをマウスでも選べるようにする。
			Engine::Manager::InputManager::Instance().SetMouseLocked(false);
			m_uiFunctionId = Engine::GameUI::Register([this]() {
				DrawOverlay();
			});
		}

		void ClearScreen::Update(float deltaTime)
		{
			if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
				m_seconds = (std::min)(m_seconds + deltaTime, RevealDelaySeconds + RevealSeconds);
			}
			m_grainSeed = m_grainSeed * 1664525u + 1013904223u;
			m_menu.Update(deltaTime);
			// 出し切るまでと、決めた後と、暗転して次のSceneへ向かう途中は受け付けない。
			if (GetReveal() < 1.0f || m_isDecided || Manager::SceneManager::Instance().IsFadingOut()) {
				return;
			}
			const int decided = m_menu.HandleInput();
			if (decided >= 0) {
				Decide(static_cast<Item>(decided));
			}
		}

		void ClearScreen::Decide(Item item)
		{
			switch (item) {
			case Item::Retry:
				// ステージが始まった時から、クリックせずにマウスで視点を回せるよう、作られるカメラに取り込みを頼む（タイトル画面と同じ）。
				PlayerCamera::RequestMouseLockOnNextInit();
				Manager::SceneManager::Instance().ChangeScene(Scene::SceneType::Game);
				m_isDecided = true;
				break;
			case Item::Title:
				Manager::SceneManager::Instance().ChangeScene(Scene::SceneType::Title);
				m_isDecided = true;
				break;
			default:
				break;
			}
		}

		void ClearScreen::Uninit()
		{
			Engine::GameUI::Unregister(m_uiFunctionId);
			m_uiFunctionId = Engine::InvalidGameUIFunctionId;
			m_menu.Clear();
			m_additive.Reset();
			for (auto& image : m_images) {
				image.reset();
			}
		}

		float ClearScreen::GetReveal() const noexcept
		{
			return std::clamp((m_seconds - RevealDelaySeconds) / RevealSeconds, 0.0f, 1.0f);
		}

		void ClearScreen::DrawOverlay()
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
			const UI::CanvasLayout layout = UI::ComputeLayout(viewport->Pos.x, viewport->Pos.y, viewport->Size.x, viewport->Size.y);
			const ImVec2 viewportMax(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y);
			const auto image = [this](Image kind) -> const std::shared_ptr<Engine::Resource::TextureResource>& {
				return m_images[static_cast<std::size_t>(kind)];
			};

			// 絵が画面を覆いきらない時（画像が無い時など）の下地と、蛍光灯の消えた廊下・非常口の明かり。
			drawList->AddRectFilled(viewport->Pos, viewportMax, IM_COL32(4, 6, 8, 255));
			DrawFullLayer(*drawList, layout, image(Image::Dark));
			DrawFullLayer(*drawList, layout, image(Image::LitExit));
			m_additive.Begin(*drawList);
			DrawFullLayer(*drawList, layout, image(Image::GlowExit));
			UI::AdditiveBlend::End(*drawList);
			drawList->AddRectFilled(viewport->Pos, viewportMax, UI::ToColor(ImVec4(0.0f, 0.0f, 0.0f, VeilOpacity)));
			DrawFullLayer(*drawList, layout, image(Image::Vignette));

			// 見出しとメニュー（少し下からふわっと出る）。
			const float reveal = GetReveal();
			const float eased = 1.0f - (1.0f - reveal) * (1.0f - reveal);
			const float rise = RevealRiseDistance * (1.0f - eased);
			const auto& heading = image(Image::Heading);
			if (const ImTextureID id = eased > 0.0f ? UI::ToTextureId(heading) : ImTextureID{}) {
				const float width = static_cast<float>(heading->GetWidth()) / HeadingImageScale * HeadingDrawScale;
				const float height = static_cast<float>(heading->GetHeight()) / HeadingImageScale * HeadingDrawScale;
				const float left = HeadingCenterX - width * 0.5f;
				const float top = HeadingCenterY - height * 0.5f + rise;
				drawList->AddImage(id, layout.ToScreen(left, top), layout.ToScreen(left + width, top + height),
					ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), UI::ToColor(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), eased));
			}
			if (eased > 0.0f) {
				m_menu.Draw(*drawList, layout, eased, rise);
			}

			// 粒状感（タイトル画面と同じ）。
			if (const ImTextureID noise = UI::ToTextureId(image(Image::Noise))) {
				const float span = GrainTexturePixels * GrainPixelScale * layout.Scale;
				const float offsetU = static_cast<float>(m_grainSeed & 0xffu) / 256.0f;
				const float offsetV = static_cast<float>((m_grainSeed >> 8) & 0xffu) / 256.0f;
				drawList->AddImage(noise, viewport->Pos, viewportMax,
					ImVec2(offsetU, offsetV), ImVec2(offsetU + viewport->Size.x / span, offsetV + viewport->Size.y / span),
					UI::ToColor(ImVec4(1.0f, 1.0f, 1.0f, GrainOpacity)));
			}
		}
	} // namespace Component
} // namespace Game
