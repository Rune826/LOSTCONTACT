#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include <d3d11.h>
#include <wrl/client.h>

namespace Engine {
	namespace Resource {
		// 画像ファイルから作成したDirect3D 11のテクスチャと参照Viewを保持する。
		// GameObject固有の状態は持たず、TextureManagerを通して複数箇所で共有する。
		class TextureResource {
		public:
			TextureResource() = default;
			~TextureResource() = default;

			TextureResource(const TextureResource&) = delete;
			TextureResource& operator=(const TextureResource&) = delete;

			// PNG・JPG・BMP・TIFF・DDSなどの2D画像をGPUへ読み込む。
			bool Load(const std::filesystem::path& filePath);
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
