//! @file ClearScreen.h
//! @brief クリア画面を出すClearScreenコンポーネント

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
		//! クリア画面（企画書「クリア条件」）。
		//! @detail タイトルと同じ廊下の絵（蛍光灯は消え、非常口の明かりだけ）に暗い幕を掛け、
		//! 壁の塗装と同じ「MISSION COMPLETE」と、RETRY・TITLEのメニューを中央に出す（選び方と見た目は一時停止と同じ）。
		//! Sceneの暗転が明けた後に、見出しとメニューが少し下からふわっと出る。出し切ってから選べる。
		class ClearScreen final : public Engine::Component::Component {
		public:
			//  何も読み込んでいない状態で作る。画像はInitで読む。
			ClearScreen() noexcept;
			//  破棄する。持っている画像とメニューも一緒に破棄される。
			~ClearScreen() override;

			void Init() override;
			void Update(float deltaTime) override;
			void Uninit() override;

			//! 型名「ClearScreen」を返す。
			//! @return "ClearScreen"
			const char* GetTypeName() const noexcept override { return "ClearScreen"; }

		private:
			//! メニューの項目（上から並ぶ順）。
			enum class Item {
				Retry,	//!< RETRY（ステージを最初から）
				Title,	//!< TITLE（タイトル画面へ）
				Count	//!< 項目の数
			};
			//! 画像。`Assets/Texture/Title/<名前>.png`（名前はClearScreen.cppのImageFiles）。
			enum class Image {
				Dark,				//!< 明かりの当たっていない廊下（タイトル画面と同じ）
				LitExit,			//!< 非常灯が当たった所
				GlowExit,			//!< 非常灯の光のにじみ（加算）
				Vignette,			//!< 周辺減光
				Noise,				//!< 粒状感（並べて敷く）
				Heading,			//!< 「MISSION COMPLETE」（はげた塗料のステンシル）
				Retry,				//!< メニューの「RETRY」の字
				Title,				//!< メニューの「TITLE」の字
				SprayBand,			//!< 選んだ項目の後ろに伸びる、吹き付けの帯
				Count				//!< 画像の数
			};

			//  選んだ項目を実行する（RETRYでステージを作り直す・TITLEでタイトル画面へ）。
			//! @param [in] item 決めた項目
			void Decide(Item item);
			//  廊下の絵・暗い幕・見出し・メニュー・粒状感を、画面いっぱいに描く。
			void DrawOverlay();
			//  見出しとメニューの出ている度合いを返す。
			//! @return 出ている度合い（0〜1）
			float GetReveal() const noexcept;

			//! 読み込んだ画像（Imageの順）。
			std::array<std::shared_ptr<Engine::Resource::TextureResource>, static_cast<std::size_t>(Image::Count)> m_images;
			UI::AdditiveBlend m_additive;		//!< 光のにじみを加算で描く重ね方
			UI::MenuList m_menu;				//!< RETRY・TITLEのメニュー
			//! 出してからの秒数（見出しとメニューが出る動きに使う。出し切ったら止める）。
			float m_seconds = 0.0f;
			//! RETRY・TITLEを決めた後は、もう受け付けない（暗転してからSceneが切り替わる）。
			bool m_isDecided = false;
			unsigned int m_grainSeed = 1u;		//!< 粒状感をずらす乱数の種（毎フレーム変える）
			std::uint64_t m_uiFunctionId = 0;	//!< GameUIへ登録した描画の関数のID
		};
	} // namespace Component
} // namespace Game
