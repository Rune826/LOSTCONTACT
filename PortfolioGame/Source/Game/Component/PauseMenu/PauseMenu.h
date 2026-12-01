#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "../../UI/MenuCanvas.h"
#include "../../UI/MenuList.h"
#include "../../../Engine/Component/Component.h"

namespace Engine {
	namespace Resource {
		class TextureResource;
	}
}

namespace Game {
	namespace Component {
		// ゲーム中の設定画面（企画書「一時停止（ESC）」）。ESCで開いてゲームを止め、もう一度ESCで閉じて動かす。
		// 項目はRESTART（ステージを最初から）・OPTIONS（設定画面は準備中の知らせ）・QUIT（タイトルへ戻る）。開いた時はOPTIONSを選ぶ。
		// 止めている間はGameSceneがほかの物を更新しないので、自分のUpdateではなく、GameSceneが毎フレーム先に呼ぶTickで動く。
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
				Count
			};

			void Open();
			void Close();
			void Decide(Item item);
			void DrawOverlay();

			std::array<std::shared_ptr<Engine::Resource::TextureResource>, static_cast<std::size_t>(Image::Count)> m_images;
			UI::MenuList m_menu;
			bool m_isOpen = false;
			// 開いた時に、マウスをゲームへ取り込んでいたか（閉じる時・やり直す時に戻す）。
			bool m_wasMouseLocked = false;
			// RESTART・QUITを決めた後は、もう受け付けない（次のフレームでSceneが切り替わる）。
			bool m_isDecided = false;
			// OPTIONSを決めた時に「準備中」を出しておく残りの秒数。
			float m_optionsNoticeSeconds = 0.0f;
			std::uint64_t m_uiFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
