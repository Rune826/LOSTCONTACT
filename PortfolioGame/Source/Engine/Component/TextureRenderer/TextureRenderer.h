#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

#include "../Component.h"

namespace Engine {
	namespace Resource {
		class TextureResource;
	}

	namespace Component {
		// 同じGameObjectのModelRendererへ、描画に使う共有TextureResourceを提供するComponent。
		// 自身ではDrawせず、ModelRendererがメッシュ描画前にBindする。
		class TextureRenderer : public Component {
		public:
			TextureRenderer() = default;
			explicit TextureRenderer(std::filesystem::path filePath);

			void Init() override;
			void Uninit() override;

			// ファイルパスだけでTextureManagerから共有テクスチャを取得する。
			bool SetTexture(const std::filesystem::path& filePath);
			// shared_ptr指定では、Manager外で用意した読み込み済みResourceも共有できる。
			void SetTexture(std::shared_ptr<Resource::TextureResource> texture);
			void ClearTexture() noexcept;

			const std::shared_ptr<Resource::TextureResource>& GetTexture() const noexcept {
				return m_texture;
			}
			const std::filesystem::path& GetFilePath() const noexcept;
			uint32_t GetWidth() const noexcept;
			uint32_t GetHeight() const noexcept;
			bool IsReady() const noexcept;
			const std::string& GetLastError() const noexcept { return m_lastError; }

			// 通常はModelRendererから呼ばれるが、独自描画処理から直接利用することもできる。
			// Unbindは前の描画で設定したTextureが次の物体へ残るのを防ぐ。
			bool Bind(uint32_t slot = 0) const noexcept;
			static void Unbind(uint32_t slot = 0) noexcept;

		private:
			std::filesystem::path m_requestedFilePath;
			std::shared_ptr<Resource::TextureResource> m_texture;
			std::string m_lastError;
		};
	} // namespace Component
} // namespace Engine
