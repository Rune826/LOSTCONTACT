#pragma once

#include <memory>
#include <vector>

#include "../MenuCanvas/MenuCanvas.h"

namespace Game {
	namespace UI {
		// 縦に並べたメニュー（タイトル画面・一時停止で使う）。項目は白い字の画像で持ち、色を掛けて描く。
		// 上下キー（W・Sも）とマウスで選び、Enter・Space・クリックで決める。マウスは実際に動かした時だけ、指している項目を選ぶ。
		// 選びが変わった時と決めた時に、メニューの音（MenuSounds）を鳴らす。
		// 選んでいる項目は、後ろに琥珀色の吹き付けの帯を敷き、字を黒くする（帯は選び直すと左から吹き付けるように伸び、かすかに明滅する）。
		// 座標は1280x720の絵の座標（MenuCanvas）。
		class MenuList {
		public:
			// 項目を左寄せで並べるか、中央寄せで並べるか。
			enum class Align {
				Left,
				Center,
			};
			struct Layout {
				Align Alignment = Align::Left;
				float AnchorX = 200.0f;		// 左寄せなら字の左端、中央寄せなら中央
				float FirstY = 596.0f;		// 1つ目の項目の中心の高さ
				float Spacing = 42.0f;		// 項目の中心の間
			};

			// itemsは項目の字の画像（3倍の大きさで作り、左に2の余白がある物）。bandは吹き付けの帯の画像（白。色はここで掛ける）。
			void Setup(std::vector<std::shared_ptr<Engine::Resource::TextureResource>> items,
				std::shared_ptr<Engine::Resource::TextureResource> band, const Layout& layout);
			void Clear() noexcept;

			int GetCount() const noexcept { return static_cast<int>(m_items.size()); }
			int GetSelected() const noexcept { return m_selected; }
			// 選ぶ。instantなら、選び直しの動きを飛ばして、すぐその見た目にする。
			void Select(int index, bool instant);

			// 選び直しの動きと明滅を進める（入力を受け付けない間も呼ぶ）。
			void Update(float deltaTime);
			// 入力を読んで選び直す。決めた項目の番号を返す（決めていなければ-1）。
			int HandleInput();

			// 窓の中の画素の位置にある項目（無ければ-1）。
			int HitTest(float windowX, float windowY) const;
			// 項目の字の幅と中心の高さ（絵の座標）。
			float GetItemWidth(int index) const;
			float GetItemCenterY(int index) const;
			// 項目の字の左端（絵の座標）。
			float GetItemLeft(int index) const;

			// 描く。opacityは全体の不透明度、riseは下へずらす量（出てくる時の動き）。
			void Draw(ImDrawList& drawList, const CanvasLayout& layout, float opacity, float rise) const;

		private:
			std::vector<std::shared_ptr<Engine::Resource::TextureResource>> m_items;
			std::shared_ptr<Engine::Resource::TextureResource> m_band;
			Layout m_layout;
			int m_selected = 0;
			// 項目ごとの、選んだ見た目への近さ（0〜1。なめらかに動かす）。
			std::vector<float> m_highlight;
			// 明滅に使う秒数。
			float m_seconds = 0.0f;
		};
	} // namespace UI
} // namespace Game
