#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include <wrl/client.h>

#include "TitleParticles.h"
#include "../../../Engine/Component/Component.h"

struct ID3D11BlendState;
struct ImDrawList;

namespace Engine {
	namespace Resource {
		class TextureResource;
	}
}

namespace Game {
	namespace Component {
		// タイトル画面（企画書「タイトル画面」）。倉庫の壁の絵の上に、GAME START・OPTIONS・EXITのメニューを出し、
		// 上下キーかマウスで選んで、Enterかクリックで決める。絵はAssets/Texture/Titleの層ごとの画像を、DebugUIの製品表示で重ねて描く。
		// 絵は1280x720の座標で置き、画面いっぱいに覆うよう拡大する（縦横の比が違う画面では、はみ出た端を切る）。
		// 蛍光灯は一定の間隔で切れかけてちかちかする。明かりの当たった絵を、その時の明るさを不透明度にして暗い絵へ重ね、
		// 光のにじみは加算で重ねる（ImGuiの描画の途中で、重ね方を加算へ切り替える）。
		// ちかちかする時は火花が散って床や箱の上で跳ね、配管からは一定の間隔で水滴が垂れて床ではじける（TitleParticles）。
		class TitleScreen final : public Engine::Component::Component {
		public:
			TitleScreen() noexcept;
			~TitleScreen() override;

			void Init() override;
			void Update(float deltaTime) override;
			void Uninit() override;

			const char* GetTypeName() const noexcept override { return "TitleScreen"; }
			void Reflect(Engine::Editor::PropertyVisitor& visitor) override;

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
			// 画面の画素の位置にあるメニューの項目。無ければ-1。
			int HitTestMenu(float screenX, float screenY) const;
			void DrawOverlay();
			// 蛍光灯の明るさ（0〜1）。ふだんはほぼ1で、間隔ごとに切れかけてちかちかする。
			float GetLightLevel() const noexcept;
			// 前のフレームから今のフレームまでに、火花を散らす時・水滴を落とす時を過ぎたら出す。
			void EmitParticles(float previousSeconds);
			// ここから後に足す絵を加算で重ねる・ふだんの重ね方へ戻す。
			void BeginAdditive(ImDrawList& drawList) const;
			static void EndAdditive(ImDrawList& drawList);

			std::array<std::shared_ptr<Engine::Resource::TextureResource>, static_cast<std::size_t>(Layer::Count)> m_layers;
			Microsoft::WRL::ComPtr<ID3D11BlendState> m_additiveBlend;
			// タイトルを出してからの秒数（明滅・まばたき・粒状感の動きに使う）。
			float m_elapsedSeconds = 0.0f;
			// 調整値：蛍光灯がちかちかする間隔（秒）・水滴が垂れる間隔（秒）・火花の数と跳ね方。
			float m_flickerIntervalSeconds = 15.0f;
			float m_dripIntervalSeconds = 3.2f;
			TitleParticles::Settings m_particleSettings;
			TitleParticles m_particles;
			// 粒状感をずらす乱数の種（毎フレーム変える）。
			unsigned int m_grainSeed = 1u;
			int m_selected = 0;
			// 項目ごとの、右へずらしている量（選んだ項目を少し右へ出す。0〜1で、なめらかに動かす）。
			std::array<float, static_cast<std::size_t>(MenuItem::Count)> m_itemShift{};
			// マウスが動いた時だけ、指している項目を選ぶ（止まったマウスが、キーで選んだ項目を上書きしないように）。
			int m_lastMouseX = -1;
			int m_lastMouseY = -1;
			// GAME START・EXITを決めた後は、もう受け付けない（次のフレームで切り替わる・閉じる）。
			bool m_isDecided = false;
			// OPTIONSを決めた時に「準備中」を出しておく残りの秒数。
			float m_optionsNoticeSeconds = 0.0f;
			std::uint64_t m_overlayFunctionId = 0;
		};
	} // namespace Component
} // namespace Game
