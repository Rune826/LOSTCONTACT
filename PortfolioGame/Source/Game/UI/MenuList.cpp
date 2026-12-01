#include "MenuList.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../../Engine/Application/Application.h"
#include "../../Engine/Manager/InputManager/InputManager.h"
#include "../../Engine/Resource/Texture/TextureResource.h"

namespace Game {
	namespace UI {
		namespace {
			// 字の画像は3倍の大きさで作ってあり、左に2の余白がある。
			constexpr float ImageScale = 3.0f;
			constexpr float ImagePadding = 2.0f;
			// 指している範囲（項目の中心からの上下と、字の左右の外へはみ出させる量）。
			constexpr float HitHalfHeight = 20.0f;
			constexpr float HitMarginLeft = 40.0f;
			constexpr float HitMarginRight = 120.0f;
			// 選んでいる項目は、琥珀色にして明滅させ、少し右へずらし、左に三角の印と、後ろにぼんやりした光を置く。
			constexpr float SelectedShift = 14.0f;			// 右へずらす量
			constexpr float HighlightSpeed = 14.0f;			// 選んだ見た目へ近づく速さ（1秒にe^-14倍まで近づく）
			constexpr float MarkerOffsetX = -30.0f;			// 三角の印の左端（字の左端から）
			constexpr float MarkerWidth = 14.0f;
			constexpr float MarkerHalfHeight = 10.0f;
			constexpr float PulseHertz = 1.2f;				// 明滅の速さ（1秒の回数）
			constexpr float PulseMinimum = 0.6f;			// 明滅の一番暗い時の不透明度
			constexpr float SelectedGlowPaddingX = 40.0f;	// 後ろの光を、字の左右へはみ出させる量
			constexpr float SelectedGlowHalfHeight = 28.0f;
			constexpr float SelectedGlowOpacity = 0.22f;
			const ImVec4 SelectedColor(246.0f / 255.0f, 196.0f / 255.0f, 104.0f / 255.0f, 1.0f);
			const ImVec4 UnselectedColor(170.0f / 255.0f, 178.0f / 255.0f, 184.0f / 255.0f, 0.72f);
			// 明滅の秒数を、長く出したままでも細かさが落ちないよう巻き戻す間隔（明滅の周期の倍数）。
			constexpr float PulseWrapSeconds = 3600.0f;
		}

		void MenuList::Setup(std::vector<std::shared_ptr<Engine::Resource::TextureResource>> items,
			std::shared_ptr<Engine::Resource::TextureResource> glow, const Layout& layout)
		{
			m_items = std::move(items);
			m_glow = std::move(glow);
			m_layout = layout;
			m_highlight.assign(m_items.size(), 0.0f);
			m_seconds = 0.0f;
			Select(0, true);
		}

		void MenuList::Clear() noexcept
		{
			m_items.clear();
			m_glow.reset();
			m_highlight.clear();
		}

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

		int MenuList::HandleInput()
		{
			const int count = GetCount();
			if (count <= 0) {
				return -1;
			}
			Engine::Manager::InputManager& input = Engine::Manager::InputManager::Instance();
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

			if (input.IsKeyTriggered(DIK_RETURN) || input.IsKeyTriggered(DIK_NUMPADENTER) || input.IsKeyTriggered(DIK_SPACE)) {
				return m_selected;
			}
			if (hovered >= 0 && input.IsMouseTriggered(Engine::Manager::InputManager::LEFT)) {
				m_selected = hovered;
				return hovered;
			}
			return -1;
		}

		float MenuList::GetItemWidth(int index) const
		{
			if (index < 0 || index >= GetCount() || !m_items[static_cast<std::size_t>(index)]) {
				return 0.0f;
			}
			return static_cast<float>(m_items[static_cast<std::size_t>(index)]->GetWidth()) / ImageScale;
		}

		float MenuList::GetItemCenterY(int index) const
		{
			return m_layout.FirstY + m_layout.Spacing * static_cast<float>(index);
		}

		float MenuList::GetItemLeft(int index) const
		{
			if (m_layout.Alignment == Align::Center) {
				return m_layout.AnchorX - GetItemWidth(index) * 0.5f;
			}
			return m_layout.AnchorX;
		}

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

		void MenuList::Draw(ImDrawList& drawList, const CanvasLayout& layout, const AdditiveBlend& additive, float opacity, float rise) const
		{
			const float pulse = PulseMinimum + (1.0f - PulseMinimum) * (0.5f + 0.5f * std::cos(m_seconds * PulseHertz * 6.2831853f));
			const ImTextureID glow = ToTextureId(m_glow);
			for (int i = 0; i < GetCount(); ++i) {
				const auto& image = m_items[static_cast<std::size_t>(i)];
				const ImTextureID id = ToTextureId(image);
				if (!id) {
					continue;
				}
				const float y = GetItemCenterY(i) + rise;
				const float shift = m_highlight[static_cast<std::size_t>(i)];
				const float left = GetItemLeft(i) + SelectedShift * shift;
				const float width = GetItemWidth(i);
				const float height = static_cast<float>(image->GetHeight()) / ImageScale;
				const bool isSelected = i == m_selected;
				if (isSelected && glow) {
					additive.Begin(drawList);
					drawList.AddImage(glow, layout.ToScreen(left - SelectedGlowPaddingX, y - SelectedGlowHalfHeight),
						layout.ToScreen(left + width + SelectedGlowPaddingX, y + SelectedGlowHalfHeight),
						ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), ToColor(SelectedColor, SelectedGlowOpacity * pulse * opacity));
					AdditiveBlend::End(drawList);
				}
				if (shift > 0.01f) {
					const float markerLeft = left + MarkerOffsetX;
					drawList.AddTriangleFilled(layout.ToScreen(markerLeft, y - MarkerHalfHeight), layout.ToScreen(markerLeft, y + MarkerHalfHeight),
						layout.ToScreen(markerLeft + MarkerWidth, y), ToColor(SelectedColor, shift * (isSelected ? pulse : 1.0f) * opacity));
				}
				// 色は、選んだ見た目への近さに合わせて灰色から琥珀色へ移す。
				ImVec4 color(
					UnselectedColor.x + (SelectedColor.x - UnselectedColor.x) * shift,
					UnselectedColor.y + (SelectedColor.y - UnselectedColor.y) * shift,
					UnselectedColor.z + (SelectedColor.z - UnselectedColor.z) * shift,
					UnselectedColor.w + (SelectedColor.w - UnselectedColor.w) * shift);
				if (isSelected) {
					color.w *= pulse;
				}
				color.w *= opacity;
				drawList.AddImage(id, layout.ToScreen(left - ImagePadding, y - height * 0.5f),
					layout.ToScreen(left - ImagePadding + width, y + height * 0.5f),
					ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), ToColor(color));
			}
		}
	} // namespace UI
} // namespace Game
