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
		// 画面いっぱいの絵とメニュー（タイトル画面・一時停止）を置く座標の大きさ。画像の絵はこの座標で作ってある。
		inline constexpr float CanvasWidth = 1280.0f;
		inline constexpr float CanvasHeight = 720.0f;

		// 1280x720の絵の座標を、画面の画素へ移す。画面いっぱいに覆うよう拡大し、はみ出た端を切る。
		struct CanvasLayout {
			float Scale = 1.0f;
			float OriginX = 0.0f;
			float OriginY = 0.0f;

			ImVec2 ToScreen(float x, float y) const noexcept { return ImVec2(OriginX + x * Scale, OriginY + y * Scale); }
			ImVec2 ToCanvas(float x, float y) const noexcept { return ImVec2((x - OriginX) / Scale, (y - OriginY) / Scale); }
		};

		// 左上(x, y)・大きさ(width, height)の範囲を覆う置き方。
		CanvasLayout ComputeLayout(float x, float y, float width, float height) noexcept;
		// 窓の中の画素（マウスの位置と同じ座標）を覆う置き方。メニューの当たり判定に使う。
		CanvasLayout ComputeWindowLayout() noexcept;

		ImTextureID ToTextureId(const std::shared_ptr<Engine::Resource::TextureResource>& texture) noexcept;
		ImU32 ToColor(const ImVec4& color, float opacity = 1.0f) noexcept;

		// 画面に重ねる画像を読む。ImGuiは書き出し先（8ビットのUNORM）へ値をそのまま書くので、色の画像でもsRGBからリニアへ直させない。
		// 読めなければnullptrを返し、whatを添えてエラーログを出す。
		std::shared_ptr<Engine::Resource::TextureResource> LoadOverlayTexture(const std::string& path, const char* what);

		// ImGuiの描画の途中で、重ね方を加算（色×不透明度を、下の色へ足す）へ切り替える。
		// Createで作れなければ、Beginは何もしない（加算のつもりの絵も、ふだんの重ね方で描かれる）。
		class AdditiveBlend {
		public:
			AdditiveBlend() noexcept;
			~AdditiveBlend();

			bool Create();
			void Reset() noexcept;
			// ここから後に足す絵を加算で重ねる。
			void Begin(ImDrawList& drawList) const;
			// ふだんの重ね方へ戻す。
			static void End(ImDrawList& drawList);

		private:
			Microsoft::WRL::ComPtr<ID3D11BlendState> m_state;
		};
	} // namespace UI
} // namespace Game
