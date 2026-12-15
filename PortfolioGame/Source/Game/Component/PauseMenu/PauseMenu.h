//! @file PauseMenu.h
//! @brief ESCで開いてゲームを止める一時停止のPauseMenuコンポーネント

#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "../../UI/MenuCanvas/MenuCanvas.h"
#include "../../UI/MenuList/MenuList.h"
#include "../../UI/OptionsScreen/OptionsScreen.h"
#include "../../../Engine/Component/Component.h"

namespace Engine {
	namespace Resource {
		class TextureResource;
	}
}

namespace Game {
	namespace Component {
		//! ゲーム中の設定画面（企画書「一時停止（ESC）」）。ESCで開いてゲームを止め、もう一度ESCで閉じて動かす。
		//! @detail 項目はRESTART（ステージを最初から）・OPTIONS（設定画面を開く。閉じると一時停止へ戻る）・QUIT（タイトルへ戻る）。
		//! 開いた時はOPTIONSを選ぶ。
		//! 設定画面を開いている間は、ESCも設定画面が受け取り（閉じるだけ）、ゲームは止めたまま。
		//!
		//! 止めている間はGameSceneがほかの物を更新しないので、自分のUpdateではなく、GameSceneが毎フレーム先に呼ぶTickで動く。
		//!
		//! 見た目はタイトル画面と同じ世界観：止めた場面に暗い幕・周辺減光・粒状感を掛け、中央に壁の塗装と同じ「PAUSED」と、
		//! 中央寄せの項目（選んだ項目は琥珀色の吹き付けの帯）。開く時に、少し下からふわっと出る。
		class PauseMenu final : public Engine::Component::Component {
		public:
			//  閉じた状態で作る。画像はInitで読む。
			PauseMenu() noexcept;
			//  破棄する。持っている画像・メニュー・設定画面も一緒に破棄される。
			~PauseMenu() override;

			void Init() override;
			void Uninit() override;

			//  ESCで開閉し、開いている間はメニューを動かす。
			//! @param [in] deltaTime 前のフレームからの秒数
			void Tick(float deltaTime);
			//! 開いているかを返す。
			//! @retval true  開いている（ゲームを止めている）
			//! @retval false 閉じている。閉じた後に薄れている途中も含む
			bool IsOpen() const noexcept { return m_isOpen; }

		private:
			//! メニューの項目（上から並ぶ順）。
			enum class Item {
				Restart,	//!< RESTART（ステージを最初から）
				Options,	//!< OPTIONS（設定画面を開く）
				Quit,		//!< QUIT（タイトルへ戻る）
				Count		//!< 項目の数
			};
			//! 画像。`Assets/Texture/Title/<名前>.png`（名前はPauseMenu.cppのImageFiles）。
			enum class Image {
				Restart,			//!< メニューの「RESTART」の字
				Options,			//!< メニューの「OPTIONS」の字
				Quit,				//!< メニューの「QUIT」の字
				SprayBand,			//!< 選んだ項目の後ろに伸びる、吹き付けの帯
				Heading,			//!< 「PAUSED」（はげた塗料のステンシル）
				Vignette,			//!< 周辺減光（タイトル画面と同じ）
				Noise,				//!< 粒状感（タイトル画面と同じ。並べて敷く）
				Count				//!< 画像の数
			};

			//  開いてゲームを止め、カーソルを出してOPTIONSを選ぶ。
			void Open();
			//  閉じてゲームを動かし、開く前にマウスを取り込んでいれば取り込み直す。
			void Close();
			//  選んだ項目を実行する。
			//! @param [in] item 決めた項目
			void Decide(Item item);
			//  止めた場面の上に、暗い幕・周辺減光・見出し・メニュー・設定画面・粒状感を描く。
			void DrawOverlay();

			//! 読み込んだ画像（Imageの順）。
			std::array<std::shared_ptr<Engine::Resource::TextureResource>, static_cast<std::size_t>(Image::Count)> m_images;
			UI::MenuList m_menu;				//!< RESTART・OPTIONS・QUITのメニュー
			UI::OptionsScreen m_options;		//!< OPTIONSで開く設定画面
			bool m_isOpen = false;				//!< 開いているか
			//! 開いた時に、マウスをゲームへ取り込んでいたか（閉じる時・やり直す時に戻す）。
			bool m_wasMouseLocked = false;
			//! RESTART・QUITを決めた後は、もう受け付けない（暗転してからSceneが切り替わる）。
			bool m_isDecided = false;
			//! 出ている度合い（0〜1）。
			//! @detail 開くと増え、閉じると減る。ふわっと出て、薄れて消える動きに使う。
			float m_visibility = 0.0f;
			unsigned int m_grainSeed = 1u;		//!< 粒状感をずらす乱数の種（毎フレーム変える）
			std::uint64_t m_uiFunctionId = 0;	//!< GameUIへ登録した描画の関数のID
		};
	} // namespace Component
} // namespace Game
