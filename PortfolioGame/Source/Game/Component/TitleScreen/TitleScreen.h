#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "TitleParticles/TitleParticles.h"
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
		// タイトル画面（企画書「タイトル画面」）。倉庫の壁の絵の上に、GAME START・OPTIONS・EXITのメニューを出し、
		// 上下キーかマウスで選んで、Enterかクリックで決める。絵はAssets/Texture/Titleの層ごとの画像を、ゲームUI（GameUI）として重ねて描く。
		// 絵は1280x720の座標で置き、画面いっぱいに覆うよう拡大する（縦横の比が違う画面では、はみ出た端を切る）。
		// 蛍光灯は一定の間隔で切れかけてちかちかする。明かりの当たった絵を、その時の明るさを不透明度にして暗い絵へ重ね、
		// 光のにじみは加算で重ねる（ImGuiの描画の途中で、重ね方を加算へ切り替える）。
		// ちかちかする時は火花が散って床や箱の上で跳ね、配管からは一定の間隔で水滴が垂れて床ではじける（TitleParticles）。
		// 出だしは、暗い中で蛍光灯がちかちかと点いてタイトルが浮かび、明かりが落ち着いてからメニューが出る。決める操作で飛ばせる。
		// OPTIONS で設定画面を開く（開いている間は、メニューの代わりに設定画面が入力を受け取る）。
		// 初めての起動（明るさの調整を済ませていない）では、出だしの前に明るさの調整画面を出す。
		class TitleScreen final : public Engine::Component::Component {
		public:
			TitleScreen() noexcept;
			~TitleScreen() override;

			void Init() override;
			void Update(float deltaTime) override;
			void Uninit() override;

			const char* GetTypeName() const noexcept override { return "TitleScreen"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			// 画像の層。Assets/Texture/Title/<名前>.png（名前はTitleScreen.cppのLayerFiles）。
			enum class Layer {
				Dark,				// 明かりの当たっていない場面
				LitFixture,			// 蛍光灯が当たった場面（光の形を透明度に持つ）
				LitExit,			// 非常灯が当たった場面
				GlowFixture,		// 蛍光灯の光のにじみ（加算）
				GlowExit,			// 非常灯の光のにじみ（加算）
				Foreground,			// 手前の影（手すり・配管・ケーブル）
				Vignette,			// 周辺減光
				GlowSoft,			// 丸くぼけた光の粒（目の光り・火花の閃きに使う）
				Noise,				// 粒状感（並べて敷く）
				MenuGameStart,		// メニューの字（白。色は描く時に付ける）
				MenuOptions,
				MenuExit,
				SprayBand,			// 選んだ項目の後ろに敷く吹き付けの帯（白。色はMenuListが掛ける）
				Count
			};
			enum class MenuItem {
				GameStart,
				Options,
				Exit,
				Count
			};

			void LoadLayers();
			void UpdateMenu(float deltaTime);
			void Decide(MenuItem item);
			void DrawOverlay();
			// 蛍光灯の明るさ（0〜1）。ふだんはほぼ1で、間隔ごとに切れかけてちかちかする。
			float GetLightLevel() const noexcept;
			// 前のフレームから今のフレームまでに、火花を散らす時・水滴を落とす時を過ぎたら出す（引数は前のフレームの各秒数）。
			void EmitParticles(float previousIntroSeconds, float previousCycleSeconds, float previousElapsedSeconds);
			// 出だしが済んでメニューを受け付けるか。
			bool IsMenuReady() const noexcept;

			std::array<std::shared_ptr<Engine::Resource::TextureResource>, static_cast<std::size_t>(Layer::Count)> m_layers;
			UI::AdditiveBlend m_additive;
			UI::MenuList m_menu;
			UI::OptionsScreen m_options;
			// 初めての起動の、明るさの調整画面を出している間（出だしを始めない）。
			bool m_isCalibratingBrightness = false;
			// タイトルを出してからの秒数（まばたき・ほこり・水滴・明滅の動きに使う）。
			float m_elapsedSeconds = 0.0f;
			// 出だしの秒数（出だしが済んだら止める。飛ばした時は終わりへ進める）。
			float m_introSeconds = 0.0f;
			// 蛍光灯が点き切ってからの秒数（間隔ごとのちかちかと火花に使う）。
			float m_cycleSeconds = 0.0f;
			// 調整値：蛍光灯がちかちかする間隔（秒）・水滴が垂れる間隔（秒）・火花の数と跳ね方。
			float m_flickerIntervalSeconds = 15.0f;
			float m_dripIntervalSeconds = 3.2f;
			TitleParticles::Settings m_particleSettings;
			TitleParticles m_particles;
			// 粒状感をずらす乱数の種（毎フレーム変える）。
			unsigned int m_grainSeed = 1u;
			// GAME START・EXITを決めた後は、もう受け付けない（次のフレームで切り替わる・閉じる）。
			bool m_isDecided = false;
			// EXIT を決めて、閉じるのを待っているか（閉じるのをやめた時に、メニューを受け付け直すため）。
			bool m_isQuitting = false;
			std::uint64_t m_uiFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
