#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include <d3d11.h>
#include <wrl/client.h>

namespace Engine {
	namespace Resource {
		// 画像の値の意味。色の画像は画面で見た通りのsRGBの値なので、sRGBの形式で作り、GPUが読む時にリニアへ直させる。
		// 法線・ORM（遮蔽・粗さ・金属）のような、色ではない値の画像は、直さずにそのまま読む。
		enum class TextureColorSpace {
			Srgb,	// 色の画像（色・発光）
			Linear,	// 値の画像（法線・ORM）
		};

		// 画像ファイルから作成したDirect3D 11のテクスチャと参照Viewを保持する。
		// GameObject固有の状態は持たず、TextureManagerを通して複数箇所で共有する。
		class TextureResource {
		public:
			TextureResource() = default;
			~TextureResource() = default;

			TextureResource(const TextureResource&) = delete;
			TextureResource& operator=(const TextureResource&) = delete;

			// PNG・JPG・BMP・TIFF・DDSなどの2D画像をGPUへ読み込む。
			bool Load(const std::filesystem::path& filePath, TextureColorSpace colorSpace = TextureColorSpace::Srgb);
			void Unload() noexcept;

			// 指定したピクセルシェーダーのtスロットへテクスチャ参照Viewを設定する。
			bool Bind(uint32_t slot = 0) const noexcept;
			static void Unbind(uint32_t slot = 0) noexcept;

			bool IsLoaded() const noexcept { return m_shaderResourceView.Get() != nullptr; }
			const std::filesystem::path& GetFilePath() const noexcept { return m_filePath; }
			const std::string& GetLastError() const noexcept { return m_lastError; }
			uint32_t GetWidth() const noexcept { return m_width; }
			uint32_t GetHeight() const noexcept { return m_height; }
			ID3D11ShaderResourceView* GetShaderResourceView() const noexcept {
				return m_shaderResourceView.Get();
			}

		private:
			std::filesystem::path m_filePath;
			std::string m_lastError;
			uint32_t m_width = 0;
			uint32_t m_height = 0;

			Microsoft::WRL::ComPtr<ID3D11Resource> m_texture;
			Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_shaderResourceView;
		};
	} // namespace Resource
} // namespace Engine
