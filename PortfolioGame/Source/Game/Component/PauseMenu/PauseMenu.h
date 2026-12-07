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
		// ゲーム中の設定画面（企画書「一時停止（ESC）」）。ESCで開いてゲームを止め、もう一度ESCで閉じて動かす。
		// 項目はRESTART（ステージを最初から）・OPTIONS（設定画面を開く。閉じると一時停止へ戻る）・QUIT（タイトルへ戻る）。開いた時はOPTIONSを選ぶ。
		// 設定画面を開いている間は、ESC も設定画面が受け取り（閉じるだけ）、ゲームは止めたまま。
		// 止めている間はGameSceneがほかの物を更新しないので、自分のUpdateではなく、GameSceneが毎フレーム先に呼ぶTickで動く。
		// 見た目はタイトル画面と同じ世界観：止めた場面に暗い幕・周辺減光・粒状感を掛け、中央に壁の塗装と同じ「PAUSED」と、
		// 中央寄せの項目（選んだ項目は琥珀色の吹き付けの帯）。開く時に、少し下からふわっと出る。
		class PauseMenu final : public Engine::Component::Component {
		public:
			PauseMenu() noexcept;
			~PauseMenu() override;

			void Init() override;
			void Uninit() override;

			// GameSceneが毎フレーム、ほかの物の更新より先に呼ぶ（止めている間も）。ESCで開閉し、開いている間はメニューを動かす。
			void Tick(float deltaTime);
			bool IsOpen() const noexcept { return m_isOpen; }

		private:
			enum class Item {
				Restart,
				Options,
				Quit,
				Count
			};
			// 画像。Assets/Texture/Title/<名前>.png（名前はPauseMenu.cppのImageFiles）。
			enum class Image {
				Restart,
				Options,
				Quit,
				SprayBand,
				Heading,			// 「PAUSED」（はげた塗料のステンシル）
				Vignette,			// 周辺減光（タイトル画面と同じ）
				Noise,				// 粒状感（タイトル画面と同じ。並べて敷く）
				Count
			};

			void Open();
			void Close();
			void Decide(Item item);
			void DrawOverlay();

			std::array<std::shared_ptr<Engine::Resource::TextureResource>, static_cast<std::size_t>(Image::Count)> m_images;
			UI::MenuList m_menu;
			UI::OptionsScreen m_options;
			bool m_isOpen = false;
			// 開いた時に、マウスをゲームへ取り込んでいたか（閉じる時・やり直す時に戻す）。
			bool m_wasMouseLocked = false;
			// RESTART・QUITを決めた後は、もう受け付けない（暗転してからSceneが切り替わる）。
			bool m_isDecided = false;
			// 出ている度合い（0〜1。開くと増え、閉じると減る。ふわっと出て、薄れて消える動きに使う）。
			float m_visibility = 0.0f;
			// 粒状感をずらす乱数の種（毎フレーム変える）。
			unsigned int m_grainSeed = 1u;
			std::uint64_t m_uiFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
