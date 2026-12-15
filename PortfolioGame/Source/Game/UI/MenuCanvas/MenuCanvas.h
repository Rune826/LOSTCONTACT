//! @file MenuCanvas.h
//! @brief 1280x720の絵の座標を画面へ移す置き方・画面に重ねる画像の読み込み・加算の重ね方（メニューの画面で共通に使う物）

#pragma once

#include <memory>
#include <string>

#include <wrl/client.h>

#include "../../../Library/Imgui/imgui.h"

struct ID3D11BlendState;

namespace Engine {
	namespace Resource {
		class TextureResource;
	}
}

namespace Game {
	namespace UI {
		//! 画面いっぱいの絵とメニュー（タイトル画面・一時停止）を置く座標の幅。
		//! @detail 画像の絵はこの座標で作ってある。
		inline constexpr float CanvasWidth = 1280.0f;
		//! 画面いっぱいの絵とメニューを置く座標の高さ。
		inline constexpr float CanvasHeight = 720.0f;

		//! 1280x720の絵の座標を、画面の画素へ移す置き方。
		//! @detail 画面いっぱいに覆うよう拡大し、はみ出た端を切る。
		struct CanvasLayout {
			float Scale = 1.0f;		//!< 絵の座標1あたりの画素数
			float OriginX = 0.0f;	//!< 絵の座標の原点（左上）の、画面での横の位置（画素）
			float OriginY = 0.0f;	//!< 絵の座標の原点（左上）の、画面での縦の位置（画素）

			//! 絵の座標を画面の画素へ移す。
			//! @param [in] x 絵の座標の横
			//! @param [in] y 絵の座標の縦
			//! @return 画面の画素の位置
			ImVec2 ToScreen(float x, float y) const noexcept { return ImVec2(OriginX + x * Scale, OriginY + y * Scale); }
			//! 画面の画素を絵の座標へ戻す。
			//! @param [in] x 画面の画素の横
			//! @param [in] y 画面の画素の縦
			//! @return 絵の座標の位置
			ImVec2 ToCanvas(float x, float y) const noexcept { return ImVec2((x - OriginX) / Scale, (y - OriginY) / Scale); }
		};

		//  左上(x, y)・大きさ(width, height)の範囲を覆う置き方を求める。
		//! @param [in] x      範囲の左上の横（画素）
		//! @param [in] y      範囲の左上の縦（画素）
		//! @param [in] width  範囲の幅（画素）
		//! @param [in] height 範囲の高さ（画素）
		//! @return 範囲を覆う置き方
		CanvasLayout ComputeLayout(float x, float y, float width, float height) noexcept;
		//  窓の中の画素（マウスの位置と同じ座標）を覆う置き方を求める。
		//! @return 窓全体を覆う置き方。メニューの当たり判定に使う
		CanvasLayout ComputeWindowLayout() noexcept;

		//  画像をImGuiの絵として渡す識別子へ変える。
		//! @param [in] texture 画像。nullptrでもよい
		//! @return 画像のシェーダーリソースビュー。画像が無ければnullptr
		ImTextureID ToTextureId(const std::shared_ptr<Engine::Resource::TextureResource>& texture) noexcept;
		//  色に不透明度を掛けて、ImGuiの色の値へ変える。
		//! @param [in] color   色（0〜1）
		//! @param [in] opacity 不透明度へ掛ける値。結果の不透明度は0〜1に収める
		//! @return ImGuiの色の値
		ImU32 ToColor(const ImVec4& color, float opacity = 1.0f) noexcept;

		//  画面に重ねる画像を読む。
		//! @param [in] path 画像のパス
		//! @param [in] what エラーログに添える、何の画像かの名前。nullptrなら「画面」
		//! @return 読んだ画像。読めなければnullptr（エラーログを出す）
		std::shared_ptr<Engine::Resource::TextureResource> LoadOverlayTexture(const std::string& path, const char* what);

		//! ImGuiの描画の途中で、重ね方を加算（色×不透明度を、下の色へ足す）へ切り替える。
		//! @detail Createで作れなければ、Beginは何もしない（加算のつもりの絵も、ふだんの重ね方で描かれる）。
		class AdditiveBlend {
		public:
			//  まだ重ね方を作っていない状態で作る。
			AdditiveBlend() noexcept;
			//  重ね方を手放す。
			~AdditiveBlend();

			//  加算の重ね方を作る。
			//! @retval true  作れた
			//! @retval false デバイスが無い・作れなかった（エラーログを出す）
			bool Create();
			//  作った重ね方を手放す。
			void Reset() noexcept;
			//  ここから後に足す絵を加算で重ねる。
			//! @param [in,out] drawList 重ね方を切り替える指示を足す描画の一覧
			void Begin(ImDrawList& drawList) const;
			//  ふだんの重ね方へ戻す。
			//! @param [in,out] drawList 重ね方を戻す指示を足す描画の一覧
			static void End(ImDrawList& drawList);

		private:
			Microsoft::WRL::ComPtr<ID3D11BlendState> m_state;	//!< 加算の重ね方。作れていなければ空
		};
	} // namespace UI
} // namespace Game
