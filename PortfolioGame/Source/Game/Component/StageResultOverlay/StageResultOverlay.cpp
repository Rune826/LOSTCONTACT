//! @file StageResultOverlay.cpp
//! @brief StageResultOverlayコンポーネントの実装

#include "StageResultOverlay.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

#include "../PlayerCamera/PlayerCamera.h"
#include "../StageFlow/StageFlow.h"
#include "../../Manager/SceneManager/SceneManager.h"
#include "../../Scene/SceneType.h"
#include "../../../Engine/Reflection/PropertyVisitor.h"
#include "../../../Engine/GameObject/GameObject.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Resource/Texture/TextureResource.h"
#include "../../../Engine/Utility/Debug/Debug.h"
#include "../../../Engine/Utility/DebugUI/DebugUI.h"
#include "../../../Engine/Utility/GameUI/GameUI.h"
#include "../../../Library/Imgui/imgui_internal.h"	// 字の色を上下でぼかす（ShadeVertsLinearColorGradientKeepAlpha）

namespace Game {
	namespace Component {
		namespace {
			//! 暗転の秒数が正しくない時に使う秒数。
			constexpr float DefaultFadeDuration = 0.5f;
			//! 画像を置いているフォルダ。
			constexpr const char* ImageFolder = "Assets/Texture/Title/";
			//! 画像の名前（Imageの順。拡張子 .png を付けて読む）。
			constexpr const char* ImageFiles[] = { "menu_retry", "menu_title", "spray_band", "gameover_heading", "vignette", "noise" };
			static_assert(std::size(ImageFiles) == 6, "Imageと画像の名前の数を合わせる");

			//! 止めた場面の上に掛ける暗い幕（いちばん濃い時）。
			constexpr float MaximumBackgroundOpacity = 0.6f;

			//! 見出し「GAME OVER」の画像の大きさの倍率。
			//! @detail 画像は `Tools/TitleArt/title_art.html` の gameover_heading。2倍の大きさで作ってある。
			//! 字の大きさ150・周りの余白24で作り、字の上の端と下の線（画像の上からの高さ）は下のとおり。
			constexpr float HeadingImageScale = 2.0f;
			constexpr float HeadingTextSize = 150.0f;		//!< 見出しの画像を作った時の字の大きさ
			constexpr float HeadingPadding = 24.0f;			//!< 見出しの画像の周りの余白
			constexpr float HeadingGlyphTop = 31.0f;		//!< 字の上の端（画像の上からの高さ）
			constexpr float HeadingGlyphBottom = 153.0f;	//!< 字の下の線（画像の上からの高さ）
			constexpr float HeadingCenterX = 640.0f;		//!< 見出しの中心のX（1280x720の絵の座標）
			constexpr float HeadingCenterY = 302.0f;		//!< 見出しの中心のY（1280x720の絵の座標）
			//! 出始めの大きさ（倍）。暗転の間にこの大きさから縮み、叩きつけるように止まる。
			constexpr float HeadingSlamScale = 1.6f;
			//! 字の上の色（塗ったばかりの鮮やかな赤い塗料）。
			constexpr ImVec4 PaintTopColor(0.80f, 0.11f, 0.08f, 1.0f);
			//! 字の下の色（暗い塗料）。
			constexpr ImVec4 PaintBottomColor(0.44f, 0.03f, 0.024f, 1.0f);
			//! 字の影の濃さ（暗く赤い画面の上でも、形が読めるように）。
			constexpr float HeadingShadowOpacity = 0.75f;
			//! 字の影を下へずらす距離（字の大きさに対する割合）。
			constexpr float HeadingShadowOffsetRatio = 0.05f;

			//! 叩きつけた後、飛び散った塗料が広がり切るまでの秒数。
			constexpr float SplatterSpreadSeconds = 0.15f;
			//! 字の後ろに飛び散った塗料の色（字より暗くして、字を読みにくくしない）。
			constexpr ImVec4 SplatterColor(0.26f, 0.02f, 0.016f, 0.85f);
			constexpr int MistCount = 320;				//!< 吹き付けの細かい霧の粒の数
			constexpr float MistSpreadRatio = 0.62f;	//!< 霧の広がり（字の幅に対する割合）

			//! メニューの中心のX（見出しの下に、中央寄せで縦に並べる。一時停止と同じ間）。
			constexpr float MenuCenterX = 640.0f;
			constexpr float MenuFirstY = 432.0f;		//!< 最初の項目の中心のY
			constexpr float MenuSpacing = 58.0f;		//!< 項目の中心の間
			constexpr float MenuFadeInSeconds = 0.4f;	//!< メニューがふわっと出るまでの秒数
			constexpr float MenuRiseDistance = 8.0f;	//!< メニューが出る時に、下から上がってくる距離

			//! 粒状感の画像の大きさ（タイトル画面と同じ細かさと濃さ）。
			constexpr float GrainTexturePixels = 256.0f;
			constexpr float GrainPixelScale = 1.5f;		//!< 粒状感の画像の1画素を、絵の何画素に広げるか
			constexpr float GrainOpacity = 0.045f;		//!< 粒状感の濃さ

			//----------------------------------------------------------------------------
			//! 0〜1の決まった値を返す（同じ番号なら毎回同じ）。
			//! @detail 塗料の形を、毎フレーム同じに描くための乱数。
			//! @param [in] n 番号
			//! @return 0〜1の値
			//----------------------------------------------------------------------------
			float Hash01(unsigned int n) noexcept
			{
				n = (n << 13u) ^ n;
				n = n * (n * n * 15731u + 789221u) + 1376312589u;
				return static_cast<float>(n & 0x7fffffffu) / 2147483647.0f;
			}

			//----------------------------------------------------------------------------
			//! 速く動き出して、ゆっくり止まる（0〜1）。
			//! @param [in] t 進み具合（0〜1の外は収める）
			//! @return 動いた割合（0〜1）
			//----------------------------------------------------------------------------
			float EaseOutCubic(float t) noexcept
			{
				const float u = 1.0f - std::clamp(t, 0.0f, 1.0f);
				return 1.0f - u * u * u;
			}

			//----------------------------------------------------------------------------
			//! 値が有限で、0より大きいかを調べる。
			//! @param [in] value 調べる値
			//! @retval true  有限で0より大きい
			//! @retval false 0以下か、有限でない
			//----------------------------------------------------------------------------
			bool IsPositiveFinite(float value) noexcept
			{
				return std::isfinite(value) && value > 0.0f;
			}
		}

		//----------------------------------------------------------------------------
		//! 倒れた時の暗転の秒数を受け取って作る。
		//----------------------------------------------------------------------------
		StageResultOverlay::StageResultOverlay(float fadeDuration) noexcept
			: m_fadeDuration(IsPositiveFinite(fadeDuration) ? fadeDuration : DefaultFadeDuration)
		{
		}

		//----------------------------------------------------------------------------
		//! 破棄する（中身は既定のまま）。
		//----------------------------------------------------------------------------
		StageResultOverlay::~StageResultOverlay() = default;

		//----------------------------------------------------------------------------
		//! 同じGameObjectのStageFlowを探し、画像とメニューを用意して、ゲームUIへ描く関数を登録する。
		//! @detail StageFlowが無ければ、エラーを出してこのコンポーネントを止める。
		//----------------------------------------------------------------------------
		void StageResultOverlay::Init()
		{
			Engine::GameObject* owner = GetOwner();
			m_stageFlow = owner
				? owner->GetComponent<StageFlow>()
				: nullptr;
			if (!m_stageFlow) {
				Engine::LogError("StageResultOverlayには、先に追加したStageFlowが必要です。");
				SetActive(false);
				return;
			}

			for (std::size_t i = 0; i < m_images.size(); ++i) {
				m_images[i] = UI::LoadOverlayTexture(std::string(ImageFolder) + ImageFiles[i] + ".png", "結果の表示");
			}
			UI::MenuList::Layout layout;
			layout.Alignment = UI::MenuList::Align::Center;
			layout.AnchorX = MenuCenterX;
			layout.FirstY = MenuFirstY;
			layout.Spacing = MenuSpacing;
			m_menu.Setup({ m_images[static_cast<std::size_t>(Image::Retry)], m_images[static_cast<std::size_t>(Image::Title)] },
				m_images[static_cast<std::size_t>(Image::SprayBand)], layout);
			ResetProgress();

			// ゲームUIへ登録し、毎フレーム描いてもらう。
			m_uiFunctionId = Engine::GameUI::Register(
				[this]() {
					DrawOverlay();
				});
		}

		//----------------------------------------------------------------------------
		//! 結果の表示の進み具合を、決着前の状態へ戻す。
		//! @detail 秒数・暗転・カーソルと見回しの記録・決めた記録・クリアの切り替えの記録を戻す。
		//! 調整値とSceneの切り替えを止める指定は戻さない。
		//----------------------------------------------------------------------------
		void StageResultOverlay::ResetProgress() noexcept
		{
			m_elapsedTime = 0.0f;
			m_delayElapsed = 0.0f;
			m_shownSeconds = 0.0f;
			m_afterFadeSeconds = 0.0f;
			m_opacity = 0.0f;
			m_clearElapsed = 0.0f;
			m_isVisible = false;
			m_hasReleasedMouse = false;
			m_hasStoppedLook = false;
			m_isDecided = false;
			m_isClearSceneRequested = false;
		}

		//----------------------------------------------------------------------------
		//! StageFlowの決着を読み、倒れた時・クリアした時の表示を進める。
		//! @detail 決着前（自己検証が決着を取り消した時も）は、止めた見回しを戻し、進み具合を戻す。
		//----------------------------------------------------------------------------
		void StageResultOverlay::LateUpdate(float deltaTime)
		{
			if (!m_stageFlow || !m_stageFlow->IsFinished()) {
				// Scene生成直後は必ず非表示から始め、古いSceneの進行率を持ち越さない（自己検証が結果を戻した時も）。
				if (m_hasStoppedLook) {
					if (PlayerCamera* camera = PlayerCamera::GetActive()) {
						camera->SetLookEnabled(true);
					}
				}
				ResetProgress();
				return;
			}
			m_grainSeed = m_grainSeed * 1664525u + 1013904223u;
			if (m_stageFlow->GetResult() == StageFlow::Result::Cleared) {
				UpdateCleared(deltaTime);
				return;
			}
			UpdateDown(deltaTime);
		}

		//----------------------------------------------------------------------------
		//! 倒れた時の表示を進め、メニューの選択を受け付ける。
		//! @detail 見回しを止める → 待つ → 暗転と見出し → 間を置いてメニュー、の順に進める。
		//! メニューが出し切るまでと、決めた後・暗転して切り替える途中は、選択を受け付けない。
		//----------------------------------------------------------------------------
		void StageResultOverlay::UpdateDown(float deltaTime)
		{
			const bool hasTime = IsPositiveFinite(deltaTime);
			// 倒れた瞬間から見回しを止め、倒れる様子をその向きのまま見せる（企画書「体力とリトライ」）。
			if (!m_hasStoppedLook) {
				m_hasStoppedLook = true;
				if (PlayerCamera* camera = PlayerCamera::GetActive()) {
					camera->SetLookEnabled(false);
				}
			}
			// 倒れる動きと赤く暗くなる画面を先に見せてから、結果を出し始める。
			if (m_delayElapsed < m_downDelaySeconds) {
				if (hasTime) {
					m_delayElapsed += deltaTime;
				}
				if (m_delayElapsed < m_downDelaySeconds) {
					return;
				}
			}

			// StageFlowは同じGameObjectで先にLateUpdateするので、決着したフレームから数え始められる。
			m_isVisible = true;
			if (!hasTime) {
				return;
			}
			// 飛び散り切った後は使わないので、長く出したままでも増え続けないよう止める。
			m_shownSeconds = (std::min)(m_shownSeconds + deltaTime, 60.0f);
			if (m_opacity < 1.0f) {
				m_elapsedTime = (std::min)(m_elapsedTime + deltaTime, m_fadeDuration);
				// 秒数が0以下なら（手で書いたJSONなど）、すぐに出し切る（0で割って不透明度をNaNにしない）。
				m_opacity = m_fadeDuration > 0.0f ? std::clamp(m_elapsedTime / m_fadeDuration, 0.0f, 1.0f) : 1.0f;
				return;
			}
			// 暗転し終わった後の秒数（メニューを出すまでの間と、ふわっと出る動き）。出し切った後は使わないので止める。
			m_afterFadeSeconds = (std::min)(m_afterFadeSeconds + deltaTime, m_menuDelaySeconds + 60.0f);
			if (!IsMenuShown()) {
				return;
			}

			if (!m_hasReleasedMouse) {
				// メニューをマウスでも選べるよう、カーソルを出す（見回しは倒れた瞬間に止めてあるので、クリックで取り込み直さない）。
				m_hasReleasedMouse = true;
				Engine::Manager::InputManager::Instance().SetMouseLocked(false);
				m_menu.Select(static_cast<int>(Item::Retry), true);
			}
			m_menu.Update(deltaTime);
			// 出し切るまでは決めさせない（出始めのEnterの押しっぱなしや、うっかりのクリックで決めない）。
			const bool isMenuSettled = m_afterFadeSeconds - m_menuDelaySeconds >= MenuFadeInSeconds;
			if (!isMenuSettled || m_isDecided || Manager::SceneManager::Instance().IsFadingOut()) {
				return;
			}
			const int decided = m_menu.HandleInput();
			if (decided >= 0) {
				Decide(static_cast<Item>(decided));
			}
		}

		//----------------------------------------------------------------------------
		//! クリアした時、間を置いてからクリアのSceneへ切り替える。
		//! @detail 切り替えを止めている間も、頼む時が来れば「頼んだ」の記録だけは立てる。
		//----------------------------------------------------------------------------
		void StageResultOverlay::UpdateCleared(float deltaTime)
		{
			if (m_isClearSceneRequested) {
				return;
			}
			if (IsPositiveFinite(deltaTime)) {
				m_clearElapsed += deltaTime;
			}
			if (m_clearElapsed < m_clearDelaySeconds) {
				return;
			}
			m_isClearSceneRequested = true;
			if (!m_isSceneChangeSuppressed) {
				// 暗転してから切り替える（今のSceneを、更新の途中で壊さない）。
				Manager::SceneManager::Instance().ChangeScene(Scene::SceneType::Clear);
			}
		}

		//----------------------------------------------------------------------------
		//! メニューで決めた項目のSceneへ切り替える。
		//! @detail RETRYはゲームのSceneを作り直し、TITLEはタイトルへ戻る。切り替えを止めている間は、決めた記録だけを立てる。
		//----------------------------------------------------------------------------
		void StageResultOverlay::Decide(Item item)
		{
			switch (item) {
			case Item::Retry:
				// 作り直したカメラが、クリックしなくても視点を回せるよう、取り込んでから切り替える
				// （カメラは破棄の時に取り込んでいたかを覚え、次のカメラが取り込み直す）。エディタを出している間は取り込まない。
				if (!Engine::DebugUI::IsEditing()) {
					Engine::Manager::InputManager::Instance().SetMouseLocked(true);
				}
				if (!m_isSceneChangeSuppressed) {
					Manager::SceneManager::Instance().ChangeScene(Scene::SceneType::Game);
				}
				m_isDecided = true;
				break;
			case Item::Title:
				if (!m_isSceneChangeSuppressed) {
					Manager::SceneManager::Instance().ChangeScene(Scene::SceneType::Title);
				}
				m_isDecided = true;
				break;
			default:
				break;
			}
		}

		//----------------------------------------------------------------------------
		//! ゲームUIへの登録を解き、StageFlowへの参照・メニュー・画像を手放す。
		//----------------------------------------------------------------------------
		void StageResultOverlay::Uninit()
		{
			// ImGuiSystemの終了後に呼ばれても、解除は安全に何もしない。
			Engine::GameUI::Unregister(m_uiFunctionId);
			m_uiFunctionId = Engine::InvalidGameUIFunctionId;
			m_stageFlow = nullptr;
			m_menu.Clear();
			for (auto& image : m_images) {
				image.reset();
			}
			ResetProgress();
		}

		//----------------------------------------------------------------------------
		//! 画像を全部読めたかを返す。
		//----------------------------------------------------------------------------
		bool StageResultOverlay::AreImagesLoaded() const noexcept
		{
			return std::all_of(m_images.begin(), m_images.end(), [](const auto& image) { return image != nullptr; });
		}

		//----------------------------------------------------------------------------
		//! 暗い幕・周辺減光・見出し・メニュー・粒状感を、ImGuiの窓へ描く。
		//! @detail ゲームUIから毎フレーム呼ばれる。倒れた時の結果を出し始めるまでは何も描かない。
		//----------------------------------------------------------------------------
		void StageResultOverlay::DrawOverlay()
		{
			if (!m_isVisible || m_opacity <= 0.0f || !m_stageFlow || !ImGui::GetCurrentContext()) {
				return;
			}
			ImGuiViewport* viewport = ImGui::GetMainViewport();
			if (!viewport || viewport->Size.x <= 0.0f || viewport->Size.y <= 0.0f) {
				return;
			}

			// ImGuiの窓へ描く（一時停止は前面の描画先へ描くので、その下になる）。
			ImGui::SetNextWindowPos(viewport->Pos);
			ImGui::SetNextWindowSize(viewport->Size);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
			constexpr ImGuiWindowFlags WindowFlags =
				ImGuiWindowFlags_NoDecoration |
				ImGuiWindowFlags_NoBackground |
				ImGuiWindowFlags_NoMove |
				ImGuiWindowFlags_NoSavedSettings |
				ImGuiWindowFlags_NoInputs |
				ImGuiWindowFlags_NoNav |
				ImGuiWindowFlags_NoBringToFrontOnFocus |
				ImGuiWindowFlags_NoFocusOnAppearing;

			if (ImGui::Begin("##StageResultOverlay", nullptr, WindowFlags)) {
				ImDrawList& drawList = *ImGui::GetWindowDrawList();
				const UI::CanvasLayout layout = UI::ComputeLayout(viewport->Pos.x, viewport->Pos.y, viewport->Size.x, viewport->Size.y);
				const ImVec2 viewportMax(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y);
				const auto image = [this](Image kind) -> const std::shared_ptr<Engine::Resource::TextureResource>& {
					return m_images[static_cast<std::size_t>(kind)];
				};

				// 倒れた場面の上に、暗い幕と周辺減光（一時停止と同じ）。
				drawList.AddRectFilled(viewport->Pos, viewportMax, UI::ToColor(ImVec4(0.0f, 0.0f, 0.0f, MaximumBackgroundOpacity), m_opacity));
				if (const ImTextureID vignette = UI::ToTextureId(image(Image::Vignette))) {
					drawList.AddImage(vignette, layout.ToScreen(0.0f, 0.0f), layout.ToScreen(UI::CanvasWidth, UI::CanvasHeight),
						ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), UI::ToColor(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), m_opacity));
				}

				DrawHeading(drawList, layout);

				// メニュー（暗転し終わって間を置いてから、少し下からふわっと出る）。
				if (IsMenuShown()) {
					const float t = std::clamp((m_afterFadeSeconds - m_menuDelaySeconds) / MenuFadeInSeconds, 0.0f, 1.0f);
					const float eased = 1.0f - (1.0f - t) * (1.0f - t);
					m_menu.Draw(drawList, layout, eased, MenuRiseDistance * (1.0f - eased));
				}

				// 粒状感（タイトル画面と同じ）。
				if (const ImTextureID noise = UI::ToTextureId(image(Image::Noise))) {
					const float span = GrainTexturePixels * GrainPixelScale * layout.Scale;
					const float offsetU = static_cast<float>(m_grainSeed & 0xffu) / 256.0f;
					const float offsetV = static_cast<float>((m_grainSeed >> 8) & 0xffu) / 256.0f;
					drawList.AddImage(noise, viewport->Pos, viewportMax,
						ImVec2(offsetU, offsetV), ImVec2(offsetU + viewport->Size.x / span, offsetV + viewport->Size.y / span),
						UI::ToColor(ImVec4(1.0f, 1.0f, 1.0f, GrainOpacity), m_opacity));
				}
			}
			ImGui::End();
			ImGui::PopStyleVar(3);
		}

		//----------------------------------------------------------------------------
		//! 見出し「GAME OVER」と、後ろへ飛び散った塗料を描く。
		//! @detail 暗転の進み具合に合わせて大きい所から縮んで止まり、止まる少し前から塗料が飛び散る。
		//! 見出しの画像が読めていなければ何もしない。
		//----------------------------------------------------------------------------
		void StageResultOverlay::DrawHeading(ImDrawList& drawList, const UI::CanvasLayout& layout) const
		{
			const auto& heading = m_images[static_cast<std::size_t>(Image::Heading)];
			const ImTextureID id = UI::ToTextureId(heading);
			if (!id) {
				return;
			}
			const float opacity = m_opacity;
			// 画像の大きさ（絵の座標）。
			const float imageWidth = static_cast<float>(heading->GetWidth()) / HeadingImageScale;
			const float imageHeight = static_cast<float>(heading->GetHeight()) / HeadingImageScale;
			// 字だけの幅と高さ（止まった時。飛び散る範囲に使う）。
			const float textWidth = (std::max)(imageWidth - HeadingPadding * 2.0f, 1.0f);
			const float textHeight = HeadingGlyphBottom - HeadingGlyphTop;

			// 暗転の間に、大きい所から縮んで止まる（叩きつける）。
			const float slam = EaseOutCubic(opacity);
			const float scale = HeadingSlamScale + (1.0f - HeadingSlamScale) * slam;
			const float drawWidth = imageWidth * scale;
			const float drawHeight = imageHeight * scale;
			const float left = HeadingCenterX - drawWidth * 0.5f;
			const float top = HeadingCenterY - drawHeight * 0.5f;
			// 字の真ん中（画像の余白の分、画像の中心から少しずれる）。
			const float textCenterY = HeadingCenterY + ((HeadingGlyphTop + HeadingGlyphBottom) * 0.5f - imageHeight * 0.5f);

			// 叩きつけた瞬間に、字の後ろへ塗料が飛び散る。いくつかの円を重ねて、いびつな染みにする。
			const float splatter = EaseOutCubic((m_shownSeconds - m_fadeDuration * 0.85f) / SplatterSpreadSeconds);
			if (splatter > 0.0f) {
				const ImU32 splatterColor = UI::ToColor(SplatterColor, opacity);
				const auto circle = [&](float x, float y, float radius, int segments) {
					drawList.AddCircleFilled(layout.ToScreen(x, y), radius * layout.Scale, splatterColor, segments);
				};
				constexpr int SplatterCount = 7;
				for (int i = 0; i < SplatterCount; ++i) {
					const unsigned int seed = 101u + static_cast<unsigned int>(i) * 31u;
					const float blobX = HeadingCenterX + (Hash01(seed + 1u) - 0.5f) * textWidth * 1.15f;
					const float blobY = textCenterY + (Hash01(seed + 2u) - 0.5f) * textHeight * 1.3f;
					const float radius = HeadingTextSize * (0.12f + 0.24f * Hash01(seed + 3u)) * splatter;
					circle(blobX, blobY, radius * 0.8f, 24);
					// 染みのふち（いびつな膨らみ）。
					for (int k = 0; k < 7; ++k) {
						const unsigned int s = seed + 10u + static_cast<unsigned int>(k) * 5u;
						const float angle = Hash01(s) * 6.2831853f;
						const float reach = radius * (0.35f + 0.4f * Hash01(s + 2u));
						const float lump = radius * (0.3f + 0.35f * Hash01(s + 1u));
						circle(blobX + std::cos(angle) * reach, blobY + std::sin(angle) * reach, lump, 16);
					}
					// 1つの向きへ飛んだ細かい滴（遠いほど小さい）。
					const float sprayAngle = Hash01(seed + 7u) * 6.2831853f;
					for (int k = 0; k < 6; ++k) {
						const unsigned int s = seed + 50u + static_cast<unsigned int>(k) * 3u;
						const float angle = sprayAngle + (Hash01(s) - 0.5f) * 1.1f;
						const float t = static_cast<float>(k + 1) / 6.0f;
						const float distance = radius * (1.1f + 1.8f * t + 0.3f * Hash01(s + 1u));
						const float drop = (std::max)(1.0f, radius * (0.16f - 0.11f * t) * (0.6f + 0.6f * Hash01(s + 2u)));
						circle(blobX + std::cos(angle) * distance, blobY + std::sin(angle) * distance, drop, 12);
					}
				}
				// 吹き付けの細かい霧（中ほど濃く、外ほどまばら）。
				for (int i = 0; i < MistCount; ++i) {
					const unsigned int s = 7001u + static_cast<unsigned int>(i) * 7u;
					const float angle = Hash01(s) * 6.2831853f;
					const float reach = std::pow(Hash01(s + 1u), 0.6f) * textWidth * MistSpreadRatio * splatter;
					const float radius = 0.4f + 1.8f * Hash01(s + 2u) * Hash01(s + 3u);
					const ImVec4 color(SplatterColor.x, SplatterColor.y, SplatterColor.z, 0.15f + 0.45f * Hash01(s + 4u));
					drawList.AddCircleFilled(layout.ToScreen(HeadingCenterX + std::cos(angle) * reach, textCenterY + std::sin(angle) * reach * 0.55f),
						(std::max)(radius * layout.Scale, 0.5f), UI::ToColor(color, opacity), 8);
				}
			}

			// 影。
			const float shadowOffset = HeadingTextSize * scale * HeadingShadowOffsetRatio;
			drawList.AddImage(id, layout.ToScreen(left, top + shadowOffset), layout.ToScreen(left + drawWidth, top + drawHeight + shadowOffset),
				ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), UI::ToColor(ImVec4(0.0f, 0.0f, 0.0f, HeadingShadowOpacity), opacity));

			// 字。上は鮮やかな赤い塗料、下は暗い塗料の色へ、上下でぼかす（白い画像に頂点の色を掛ける）。
			const int vertexStart = drawList.VtxBuffer.Size;
			drawList.AddImage(id, layout.ToScreen(left, top), layout.ToScreen(left + drawWidth, top + drawHeight),
				ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), UI::ToColor(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), opacity));
			const int vertexEnd = drawList.VtxBuffer.Size;
			ImGui::ShadeVertsLinearColorGradientKeepAlpha(&drawList, vertexStart, vertexEnd,
				layout.ToScreen(left, top + HeadingGlyphTop * scale), layout.ToScreen(left, top + HeadingGlyphBottom * scale),
				ImGui::ColorConvertFloat4ToU32(PaintTopColor), ImGui::ColorConvertFloat4ToU32(PaintBottomColor));
		}

		//----------------------------------------------------------------------------
		//! 結果の表示が出るまでの秒数を、ステージ進行の調整値としてvisitorへ渡す。
		//! @detail 値はPropertyScope::Kind（種類ごとの値）で渡す。暗転・倒れてからの待ち・メニューまでの間・クリアからの切り替えの4つ。
		//----------------------------------------------------------------------------
		void StageResultOverlay::Reflect(Engine::Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Engine::Reflection::PropertyScope::Kind);
			visitor.Float("fadeDuration", "結果が出るまでの秒数", m_fadeDuration, { 0.05f, 3.0f, "%.2f" });
			visitor.Float("downDelaySeconds", "倒れてから結果を出し始めるまでの秒数", m_downDelaySeconds, { 0.0f, 6.0f, "%.2f" });
			// キーの名前は、前の「PRESS R TO RETRY」の案内の時のまま（保存した値をそのまま使う）。
			visitor.Float("instructionDelaySeconds", "暗くなり終わってからメニューを出すまでの秒数", m_menuDelaySeconds, { 0.0f, 5.0f, "%.2f" });
			visitor.Float("clearDelaySeconds", "クリアしてからクリア画面へ切り替え始めるまでの秒数", m_clearDelaySeconds, { 0.0f, 5.0f, "%.2f" });
		}
	} // namespace Component
} // namespace Game
