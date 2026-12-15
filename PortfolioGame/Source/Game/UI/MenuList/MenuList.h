//! @file MenuList.h
//! @brief 縦に並べたメニュー（タイトル画面・一時停止で使う）のMenuList

#pragma once

#include <memory>
#include <vector>

#include "../MenuCanvas/MenuCanvas.h"

namespace Game {
	namespace UI {
		//! 縦に並べたメニュー（タイトル画面・一時停止で使う）。項目は白い字の画像で持ち、色を掛けて描く。
		//! @detail 上下キー（W・Sも）とマウスで選び、Enter・Space・クリックで決める。
		//! マウスは実際に動かした時だけ、指している項目を選ぶ。
		//! 選びが変わった時と決めた時に、メニューの音（MenuSounds）を鳴らす。
		//!
		//! 選んでいる項目は、後ろに琥珀色の吹き付けの帯を敷き、字を黒くする（帯は選び直すと左から吹き付けるように伸び、かすかに明滅する）。
		//! 座標は1280x720の絵の座標（MenuCanvas）。
		class MenuList {
		public:
			//! 項目を左寄せで並べるか、中央寄せで並べるか。
			enum class Align {
				Left,	//!< 左寄せ
				Center,	//!< 中央寄せ
			};
			//! 項目の並べ方（絵の座標）。
			struct Layout {
				Align Alignment = Align::Left;	//!< 左寄せか中央寄せか
				float AnchorX = 200.0f;		//!< 左寄せなら字の左端、中央寄せなら中央
				float FirstY = 596.0f;		//!< 1つ目の項目の中心の高さ
				float Spacing = 42.0f;		//!< 項目の中心の間
			};

			//  項目の画像と並べ方を受け取り、1つ目の項目を選んだ状態にする。
			//! @param [in] items  項目の字の画像（3倍の大きさで作り、左に2の余白がある物）。上から順
			//! @param [in] band   吹き付けの帯の画像（白。色はここで掛ける）
			//! @param [in] layout 項目の並べ方
			void Setup(std::vector<std::shared_ptr<Engine::Resource::TextureResource>> items,
				std::shared_ptr<Engine::Resource::TextureResource> band, const Layout& layout);
			//  項目と帯の画像を手放す。
			void Clear() noexcept;

			//! 項目の数を返す。
			//! @return 項目の数
			int GetCount() const noexcept { return static_cast<int>(m_items.size()); }
			//! 選んでいる項目の番号を返す。
			//! @return 選んでいる項目の番号（上から0）
			int GetSelected() const noexcept { return m_selected; }
			//  項目を選ぶ。
			//! @param [in] index   選ぶ項目の番号。範囲の外は端へ収める
			//! @param [in] instant trueなら、選び直しの動きを飛ばして、すぐその見た目にする
			void Select(int index, bool instant);

			//  選び直しの動きと明滅を進める（入力を受け付けない間も呼ぶ）。
			//! @param [in] deltaTime 前のフレームからの秒数
			void Update(float deltaTime);
			//  入力を読んで選び直す。
			//! @return 決めた項目の番号。決めていなければ-1
			int HandleInput();

			//  窓の中の画素の位置にある項目を探す。
			//! @param [in] windowX 窓の中の画素の横（マウスの位置と同じ座標）
			//! @param [in] windowY 窓の中の画素の縦
			//! @return 項目の番号。無ければ-1
			int HitTest(float windowX, float windowY) const;
			//  項目の字の幅（絵の座標）を返す。
			//! @param [in] index 項目の番号
			//! @return 字の幅。番号が範囲の外・画像が無い時は0
			float GetItemWidth(int index) const;
			//  項目の中心の高さ（絵の座標）を返す。
			//! @param [in] index 項目の番号
			//! @return 中心の高さ
			float GetItemCenterY(int index) const;
			//  項目の字の左端（絵の座標）を返す。
			//! @param [in] index 項目の番号
			//! @return 字の左端
			float GetItemLeft(int index) const;

			//  メニューを描く。
			//! @param [in,out] drawList 絵を足す描画の一覧
			//! @param [in]     layout   絵の座標を画面へ移す置き方
			//! @param [in]     opacity  全体の不透明度
			//! @param [in]     rise     下へずらす量（出てくる時の動き。絵の座標）
			void Draw(ImDrawList& drawList, const CanvasLayout& layout, float opacity, float rise) const;

		private:
			std::vector<std::shared_ptr<Engine::Resource::TextureResource>> m_items;	//!< 項目の字の画像（上から順）
			std::shared_ptr<Engine::Resource::TextureResource> m_band;	//!< 選んでいる項目の後ろに敷く、吹き付けの帯の画像
			Layout m_layout;	//!< 項目の並べ方
			int m_selected = 0;	//!< 選んでいる項目の番号
			//! 項目ごとの、選んだ見た目への近さ（0〜1。なめらかに動かす）。
			std::vector<float> m_highlight;
			//! 明滅に使う秒数。
			float m_seconds = 0.0f;
		};
	} // namespace UI
} // namespace Game
