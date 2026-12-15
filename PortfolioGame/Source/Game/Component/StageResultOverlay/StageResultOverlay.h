//! @file StageResultOverlay.h
//! @brief ステージの決着後の表示（倒れた時のGAME OVERとメニュー、クリア時の切り替え）を行うStageResultOverlayコンポーネント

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
		class StageFlow;

		//! ステージの決着後の扱い（企画書「体力とリトライ」「クリア条件」）。
		//! @detail 同じGameObjectのStageFlowを読むだけで、結果は変えない。
		//!
		//! 倒れた時：倒れる動きと赤く暗くなる画面を先に見せてから、画面を暗くし、壁の塗装と同じステンシルの「GAME OVER」を
		//! 赤い塗料で叩きつける（大きい所から縮んで止まり、後ろへ塗料が飛び散る）。
		//! 間を置いてから、RETRY・TITLE のメニューをふわっと出す（一時停止と同じ作り。周辺減光と粒状感も同じ）。
		//! 倒れた瞬間に見回しを止め、メニューが出たらカーソルを出す。
		//!
		//! クリアした時：何も描かず、少し間を置いてから、暗転してクリアのSceneへ切り替える。
		//!
		//! 同じGameObjectへStageFlowを先に追加しておく。
		class StageResultOverlay final : public Engine::Component::Component {
		public:
			//  倒れた時の暗転の秒数を受け取って作る。
			//! @param [in] fadeDuration 倒れた時に画面が暗くなり、見出しが叩きつけられて止まるまでの秒数。0以下か有限でなければ初期値を使う
			explicit StageResultOverlay(float fadeDuration) noexcept;
			~StageResultOverlay() override;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			//! 倒れた時の暗転が終わったかを返す。
			//! @retval true  暗転が終わった
			//! @retval false まだ出していない・暗転の途中
			bool IsFadeComplete() const noexcept { return m_isVisible && m_opacity >= 1.0f; }
			//! 暗転が終わって間を置き、メニューを出し始めたかを返す。
			//! @retval true  メニューを出し始めた
			//! @retval false まだ出していない
			bool IsMenuShown() const noexcept { return IsFadeComplete() && m_afterFadeSeconds >= m_menuDelaySeconds; }
			//! 暗転が終わってから、メニューを出すまでの秒数を返す。
			//! @return 暗転が終わってから、メニューを出すまでの秒数
			float GetMenuDelaySeconds() const noexcept { return m_menuDelaySeconds; }
			//! 倒れた時に、結果を出し始めるまで待つ秒数を返す。
			//! @detail 倒れる動きと、赤く暗くなる画面を先に見せるための待ち。
			//! @return 倒れてから、結果を出し始めるまでの秒数
			float GetDownDelaySeconds() const noexcept { return m_downDelaySeconds; }
			//! クリアしてから、クリアのSceneへ切り替え始めるまでの秒数を返す。
			//! @return クリアしてから、切り替え始めるまでの秒数
			float GetClearDelaySeconds() const noexcept { return m_clearDelaySeconds; }
			//! クリアのSceneへの切り替えを頼んだかを返す。
			//! @detail 切り替えを止めている間も、頼む時が来れば立つ。
			//! @retval true  頼んだ（頼む時が来た）
			//! @retval false まだ
			bool IsClearSceneRequested() const noexcept { return m_isClearSceneRequested; }
			//! Sceneの切り替えを頼まないようにする。
			//! @detail 自己検証の途中で、ゲームのSceneを壊さないため。
			//! @param [in] suppressed trueで切り替えを頼まない
			void SetSceneChangeSuppressed(bool suppressed) noexcept { m_isSceneChangeSuppressed = suppressed; }
			//  画像を全部読めたかを返す。
			//! @retval true  全部読めた
			//! @retval false 読めなかった画像がある
			bool AreImagesLoaded() const noexcept;

			//! 型名「StageResultOverlay」を返す。
			//! @return "StageResultOverlay"
			const char* GetTypeName() const noexcept override { return "StageResultOverlay"; }
			//  結果の表示が出るまでの秒数を、ステージ進行の調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			//! 倒れた時のメニューの項目。
			enum class Item {
				Retry,		//!< 同じステージをやり直す。
				Title,		//!< タイトルへ戻る。
				Count		//!< 項目の数。
			};
			//! 画像。`Assets/Texture/Title/名前.png`（名前はStageResultOverlay.cppのImageFiles）。
			enum class Image {
				Retry,				//!< メニューの「RETRY」
				Title,				//!< メニューの「TITLE」
				SprayBand,			//!< 選んだ項目の後ろに敷く吹き付けの帯
				Heading,			//!< 「GAME OVER」（白いステンシル。色はここで掛ける）
				Vignette,			//!< 周辺減光（タイトル画面と同じ）
				Noise,				//!< 粒状感（タイトル画面と同じ。並べて敷く）
				Count				//!< 画像の数。
			};

			//  結果の表示の進み具合を、決着前の状態へ戻す。
			void ResetProgress() noexcept;
			//  倒れた時の表示を進め、メニューの選択を受け付ける。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateDown(float deltaTime);
			//  クリアした時、間を置いてからクリアのSceneへ切り替える。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateCleared(float deltaTime);
			//  メニューで決めた項目のSceneへ切り替える。
			//! @param [in] item 決めた項目
			void Decide(Item item);
			//  暗い幕・周辺減光・見出し・メニュー・粒状感を、ImGuiの窓へ描く。
			void DrawOverlay();
			//  見出し「GAME OVER」と、後ろへ飛び散った塗料を描く。
			//! @param [in,out] drawList 描き足す先
			//! @param [in]     layout   1280x720の絵の座標を画面へ写す配置
			void DrawHeading(ImDrawList& drawList, const UI::CanvasLayout& layout) const;

			StageFlow* m_stageFlow = nullptr;	//!< 決着を読む相手。同じGameObjectが所有する。
			//! 読み込んだ画像（Imageの順）。
			std::array<std::shared_ptr<Engine::Resource::TextureResource>, static_cast<std::size_t>(Image::Count)> m_images;
			UI::MenuList m_menu;					//!< RETRY・TITLE のメニュー

			//--------------------------------------------------------------
			//! @name 調整値
			//! @detail 企画書には数値を載せない。正本はPrefabs.json、無いキーはここの初期値。
			//--------------------------------------------------------------
			//!@{

			float m_fadeDuration = 0.5f;			//!< 倒れた時に画面が暗くなり、見出しが叩きつけられて止まるまでの秒数
			float m_downDelaySeconds = 2.6f;		//!< 倒れてから、結果を出し始めるまで待つ秒数
			//! 暗転が終わってから、メニューを出すまで待つ秒数（見出しを先に見せる）。
			float m_menuDelaySeconds = 1.5f;
			//! クリアしてから、クリアのSceneへ切り替え始めるまで待つ秒数。
			float m_clearDelaySeconds = 0.8f;

			//!@}

			float m_afterFadeSeconds = 0.0f;		//!< 暗転が終わってからの秒数。
			float m_delayElapsed = 0.0f;			//!< 倒れてから、結果を出し始めるのを待った秒数。
			float m_elapsedTime = 0.0f;				//!< 暗転し始めてからの秒数（暗転の秒数で止める）
			//! 結果を出し始めてからの秒数（塗料が飛び散る動きに使う）。
			float m_shownSeconds = 0.0f;
			float m_opacity = 0.0f;					//!< 暗転の進み具合（0〜1）
			float m_clearElapsed = 0.0f;			//!< クリアしてからの秒数。
			bool m_isVisible = false;				//!< 倒れた時の結果を出し始めたか
			bool m_hasReleasedMouse = false;		//!< メニューを出し始めた時に、カーソルを出したか。
			//! 倒れた瞬間に、カメラの見回しを止めたか（決着前へ戻った時に、見回しを戻すため）。
			bool m_hasStoppedLook = false;
			//! RETRY・TITLEを決めた後は、もう受け付けない（暗転してからSceneが切り替わる）。
			bool m_isDecided = false;
			bool m_isClearSceneRequested = false;	//!< クリアのSceneへの切り替えを頼んだか
			bool m_isSceneChangeSuppressed = false;	//!< trueの間はSceneの切り替えを頼まない（自己検証用）
			unsigned int m_grainSeed = 1u;			//!< 粒状感をずらす乱数の種（毎フレーム変える）。
			std::uint64_t m_uiFunctionId = 0;		//!< ゲームUIへ登録した描く関数の番号（解除に使う）
		};
	} // namespace Component
} // namespace Game
