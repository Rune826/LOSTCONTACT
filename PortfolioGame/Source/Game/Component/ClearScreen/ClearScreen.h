#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "../../UI/MenuCanvas/MenuCanvas.h"
#include "../../UI/MenuList/MenuList.h"
#include "../../../Engine/Component/Component.h"

namespace Engine {
	namespace Resource {
		class TextureResource;
	}
}

namespace Game {
	namespace Component {
		// クリア画面（企画書「クリア条件」）。タイトルと同じ廊下の絵（蛍光灯は消え、非常口の明かりだけ）に暗い幕を掛け、
		// 壁の塗装と同じ「MISSION COMPLETE」と、RETRY・TITLE のメニューを中央に出す（選び方と見た目は一時停止と同じ）。
		// Sceneの暗転が明けた後に、見出しとメニューが少し下からふわっと出る。出し切ってから選べる。
		class ClearScreen final : public Engine::Component::Component {
		public:
			ClearScreen() noexcept;
			~ClearScreen() override;

			void Init() override;
			void Update(float deltaTime) override;
			void Uninit() override;

			const char* GetTypeName() const noexcept override { return "ClearScreen"; }

		private:
			enum class Item {
				Retry,
				Title,
				Count
			};
			// 画像。Assets/Texture/Title/<名前>.png（名前はClearScreen.cppのImageFiles）。
			enum class Image {
				Dark,				// 明かりの当たっていない廊下（タイトル画面と同じ）
				LitExit,			// 非常灯が当たった所
				GlowExit,			// 非常灯の光のにじみ（加算）
				Vignette,			// 周辺減光
				Noise,				// 粒状感（並べて敷く）
				Heading,			// 「MISSION COMPLETE」（はげた塗料のステンシル）
				Retry,
				Title,
				SprayBand,
				Count
			};

			void Decide(Item item);
			void DrawOverlay();
			// 見出しとメニューの出ている度合い（0〜1）。
			float GetReveal() const noexcept;

			std::array<std::shared_ptr<Engine::Resource::TextureResource>, static_cast<std::size_t>(Image::Count)> m_images;
			UI::AdditiveBlend m_additive;
			UI::MenuList m_menu;
			// 出してからの秒数（見出しとメニューが出る動きに使う。出し切ったら止める）。
			float m_seconds = 0.0f;
			// RETRY・TITLEを決めた後は、もう受け付けない（暗転してからSceneが切り替わる）。
			bool m_isDecided = false;
			// 粒状感をずらす乱数の種（毎フレーム変える）。
			unsigned int m_grainSeed = 1u;
			std::uint64_t m_uiFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
