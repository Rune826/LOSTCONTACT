//! @file MenuList.cpp
//! @brief MenuListの実装

#include "MenuList.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../../../Engine/Application/Application.h"
#include "../../../Engine/Manager/InputManager/InputManager.h"
#include "../../../Engine/Resource/Texture/TextureResource.h"
#include "../MenuSounds/MenuSounds.h"

namespace Game {
	namespace UI {
		namespace {
			//! 字の画像の大きさの倍率。
			//! @detail 字の画像は3倍の大きさで作ってあり、左に2の余白がある。
			constexpr float ImageScale = 3.0f;
			//! 字の画像の左の余白（絵の座標）。
			constexpr float ImagePadding = 2.0f;
			//! 指している範囲の、項目の中心からの上下の量。
			constexpr float HitHalfHeight = 20.0f;
			//! 指している範囲を、字の左の外へはみ出させる量。
			constexpr float HitMarginLeft = 40.0f;
			//! 指している範囲を、字の右の外へはみ出させる量。
			constexpr float HitMarginRight = 120.0f;
			//! 選んでいる項目の後ろの、吹き付けの帯を字の左右へはみ出させる量。
			constexpr float BandPaddingX = 24.0f;
			//! 吹き付けの帯の、上下の半分の高さ。
			//! @detail 画像の上下には飛沫のための余白があるので、帯そのものは約6割の高さ。
			constexpr float BandHalfHeight = 33.0f;
			//! 選んだ見た目へ近づく速さ。
			//! @detail 1秒にe^-22倍まで近づく。約0.1秒で吹き付け終わる。
			constexpr float HighlightSpeed = 22.0f;
			constexpr float PulseHertz = 1.2f;				//!< 帯のかすかな明滅の速さ（1秒の回数）
			constexpr float PulseDepth = 0.12f;				//!< 帯の明滅で、一番暗い時に下げる不透明度
			//! 吹き付けの帯の色（琥珀色）。
			const ImVec4 BandColor(240.0f / 255.0f, 190.0f / 255.0f, 95.0f / 255.0f, 0.95f);
			//! 帯の無い時の字の色（灰色）。
			const ImVec4 UnselectedColor(170.0f / 255.0f, 178.0f / 255.0f, 184.0f / 255.0f, 0.78f);
			//! 帯の上の字の色（黒っぽいインクの色）。
			const ImVec4 SelectedColor(22.0f / 255.0f, 19.0f / 255.0f, 12.0f / 255.0f, 1.0f);
			//! 明滅の秒数を巻き戻す間隔（明滅の周期の倍数）。
			//! @detail 長く出したままでも、秒数の細かさが落ちないようにする。
			constexpr float PulseWrapSeconds = 3600.0f;
		}

		//----------------------------------------------------------------------------
		//! 項目の画像と並べ方を受け取り、1つ目の項目を選んだ状態にする。
		//! @detail 選び直しの動きは飛ばし、明滅の秒数も0から始める。
		//----------------------------------------------------------------------------
		void MenuList::Setup(std::vector<std::shared_ptr<Engine::Resource::TextureResource>> items,
			std::shared_ptr<Engine::Resource::TextureResource> band, const Layout& layout)
		{
			m_items = std::move(items);
			m_band = std::move(band);
			m_layout = layout;
			m_highlight.assign(m_items.size(), 0.0f);
			m_seconds = 0.0f;
			Select(0, true);
		}

		//----------------------------------------------------------------------------
		//! 項目と帯の画像を手放す。
		//----------------------------------------------------------------------------
		void MenuList::Clear() noexcept
		{
			m_items.clear();
			m_band.reset();
			m_highlight.clear();
		}

		//----------------------------------------------------------------------------
		//! 項目を選ぶ。
		//! @detail 項目が無い時は0にする。instantなら、選び直しの動きを飛ばして、すぐその見た目にする。
		//! 選びが変わっても音は鳴らさない（音はHandleInputで鳴らす）。
		//----------------------------------------------------------------------------
		void MenuList::Select(int index, bool instant)
		{
			if (m_items.empty()) {
				m_selected = 0;
				return;
			}
			m_selected = std::clamp(index, 0, GetCount() - 1);
			if (instant) {
				for (std::size_t i = 0; i < m_highlight.size(); ++i) {
					m_highlight[i] = static_cast<int>(i) == m_selected ? 1.0f : 0.0f;
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 選び直しの動きと明滅を進める（入力を受け付けない間も呼ぶ）。
		//! @detail 項目ごとに、選んでいれば1・選んでいなければ0へ、なめらかに近づける。
		//! deltaTimeが0以下か有限でなければ何もしない。
		//----------------------------------------------------------------------------
		void MenuList::Update(float deltaTime)
		{
			if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}
			m_seconds += deltaTime;
			if (m_seconds > PulseWrapSeconds) {
				m_seconds -= PulseWrapSeconds;
			}
			const float follow = 1.0f - std::exp(-HighlightSpeed * deltaTime);
			for (std::size_t i = 0; i < m_highlight.size(); ++i) {
				const float target = static_cast<int>(i) == m_selected ? 1.0f : 0.0f;
				m_highlight[i] += (target - m_highlight[i]) * follow;
			}
		}

		//----------------------------------------------------------------------------
		//! 入力を読んで選び直す。
		//! @detail 上下キー（W・Sも）は端から反対の端へ回る。Enter・テンキーのEnter・Space・クリックで決める。
		//! 選びが変わった時と決めた時に、メニューの音を鳴らす。
		//----------------------------------------------------------------------------
		int MenuList::HandleInput()
		{
			const int count = GetCount();
			if (count <= 0) {
				return -1;
			}
			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
			const int previous = m_selected;
			if (input.IsKeyTriggered(DIK_UP) || input.IsKeyTriggered(DIK_W)) {
				m_selected = (m_selected + count - 1) % count;
			}
			if (input.IsKeyTriggered(DIK_DOWN) || input.IsKeyTriggered(DIK_S)) {
				m_selected = (m_selected + 1) % count;
			}

			// マウスを実際に動かした時だけ、指している項目を選ぶ。窓の中での位置の変化では判断しない
			// （出した直後に窓が動くと、マウスが止まっていても位置が変わり、たまたま下にあった項目を選んでしまう）。
			const bool mouseMoved = input.GetMouseDeltaX() != 0 || input.GetMouseDeltaY() != 0;
			const int hovered = HitTest(static_cast<float>(input.GetMouseX()), static_cast<float>(input.GetMouseY()));
			if (mouseMoved && hovered >= 0) {
				m_selected = hovered;
			}

			int decided = -1;
			if (input.IsKeyTriggered(DIK_RETURN) || input.IsKeyTriggered(DIK_NUMPADENTER) || input.IsKeyTriggered(DIK_SPACE)) {
				decided = m_selected;
			}
			else if (hovered >= 0 && input.IsMouseTriggered(Engine::Manager::InputManager::LEFT)) {
				m_selected = hovered;
				decided = hovered;
			}
			// 決めた時は決定の音だけを鳴らす（別の項目をクリックして決めた時も、選び直しの音は重ねない）。
			if (decided >= 0) {
				MenuSounds::PlayConfirm();
			}
			else if (m_selected != previous) {
				MenuSounds::PlayMove();
			}
			return decided;
		}

		//----------------------------------------------------------------------------
		//! 項目の字の幅（絵の座標）を返す。
		//! @detail 画像の幅を、字の画像の倍率で割った値。
		//----------------------------------------------------------------------------
		float MenuList::GetItemWidth(int index) const
		{
			if (index < 0 || index >= GetCount() || !m_items[static_cast<std::size_t>(index)]) {
				return 0.0f;
			}
			return static_cast<float>(m_items[static_cast<std::size_t>(index)]->GetWidth()) / ImageScale;
		}

		//----------------------------------------------------------------------------
		//! 項目の中心の高さ（絵の座標）を返す。
		//! @detail 番号が範囲の外でも、並べ方のとおりに求める。
		//----------------------------------------------------------------------------
		float MenuList::GetItemCenterY(int index) const
		{
			return m_layout.FirstY + m_layout.Spacing * static_cast<float>(index);
		}

		//----------------------------------------------------------------------------
		//! 項目の字の左端（絵の座標）を返す。
		//! @detail 中央寄せなら、字の幅の半分だけ左へずらす。
		//----------------------------------------------------------------------------
		float MenuList::GetItemLeft(int index) const
		{
			if (m_layout.Alignment == Align::Center) {
				return m_layout.AnchorX - GetItemWidth(index) * 0.5f;
			}
			return m_layout.AnchorX;
		}

		//----------------------------------------------------------------------------
		//! 窓の中の画素の位置にある項目を探す。
		//! @detail 字の範囲より左右に広く、項目の中心から上下へ決まった量の範囲で見る。窓の大きさが0の時は-1を返す。
		//----------------------------------------------------------------------------
		int MenuList::HitTest(float windowX, float windowY) const
		{
			const float width = static_cast<float>(Engine::Application::GetScreenWidth());
			const float height = static_cast<float>(Engine::Application::GetScreenHeight());
			if (width <= 0.0f || height <= 0.0f) {
				return -1;
			}
			const ImVec2 point = ComputeWindowLayout().ToCanvas(windowX, windowY);
			for (int i = 0; i < GetCount(); ++i) {
				const float left = GetItemLeft(i);
				const float right = left + GetItemWidth(i);
				if (point.x >= left - HitMarginLeft && point.x <= right + HitMarginRight &&
					std::abs(point.y - GetItemCenterY(i)) <= HitHalfHeight) {
					return i;
				}
			}
			return -1;
		}

		//----------------------------------------------------------------------------
		//! メニューを描く。
		//! @detail 項目ごとに、吹き付けの帯（選んでいる項目は明滅させる）と字を描く。画像の無い項目は飛ばす。
		//----------------------------------------------------------------------------
		void MenuList::Draw(ImDrawList& drawList, const CanvasLayout& layout, float opacity, float rise) const
		{
			const float pulse = 1.0f - PulseDepth * (0.5f - 0.5f * std::cos(m_seconds * PulseHertz * 6.2831853f));
			const ImTextureID band = ToTextureId(m_band);
			for (int i = 0; i < GetCount(); ++i) {
				const auto& image = m_items[static_cast<std::size_t>(i)];
				const ImTextureID id = ToTextureId(image);
				if (!id) {
					continue;
				}
				const float y = GetItemCenterY(i) + rise;
				const float amount = m_highlight[static_cast<std::size_t>(i)];
				const float left = GetItemLeft(i);
				const float width = GetItemWidth(i);
				const float height = static_cast<float>(image->GetHeight()) / ImageScale;

				// 吹き付けの帯。選んだ見た目への近さに合わせて、左から右へ伸びる（外れる時は右から縮む）。
				// 伸びた分だけ画像を切り出すので、帯のかすれは伸び縮みしない。
				if (band && amount > 0.01f) {
					const float sweep = amount * amount * (3.0f - 2.0f * amount);
					const float bandLeft = left - BandPaddingX;
					const float bandRight = bandLeft + (width + BandPaddingX * 2.0f) * sweep;
					drawList.AddImage(band, layout.ToScreen(bandLeft, y - BandHalfHeight), layout.ToScreen(bandRight, y + BandHalfHeight),
						ImVec2(0.0f, 0.0f), ImVec2(sweep, 1.0f), ToColor(BandColor, (i == m_selected ? pulse : 1.0f) * opacity));
				}

				// 字の色は、帯の伸び具合に合わせて灰色から黒っぽいインクの色へ移す。
				const ImVec4 color(
					UnselectedColor.x + (SelectedColor.x - UnselectedColor.x) * amount,
					UnselectedColor.y + (SelectedColor.y - UnselectedColor.y) * amount,
					UnselectedColor.z + (SelectedColor.z - UnselectedColor.z) * amount,
					(UnselectedColor.w + (SelectedColor.w - UnselectedColor.w) * amount) * opacity);
				drawList.AddImage(id, layout.ToScreen(left - ImagePadding, y - height * 0.5f),
					layout.ToScreen(left - ImagePadding + width, y + height * 0.5f),
					ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), ToColor(color));
			}
		}
	} // namespace UI
} // namespace Game
