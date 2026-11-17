#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>

#include "../../Resource/Texture/TextureResource.h"
#include "../../Utility/NonCopyable.h"

namespace Engine {

	namespace Manager {
		// 画像の正規化済みファイルパスを管理キーにして、同じテクスチャの重複読み込みを防ぐ。
		// Managerと利用側がshared_ptrを共有するため、Unloadは利用中Resourceを強制破棄しない。
		class TextureManager : public NonCopyable {
		public:
			static TextureManager& Instance()
			{
				static TextureManager instance;
				return instance;
			}

			// 色の画像はsRGB（既定）、法線・ORMはLinearで読む。同じファイルでも、読み方が違えば別に持つ。
			std::shared_ptr<Resource::TextureResource> Load(
				const std::filesystem::path& filePath,
				Resource::TextureColorSpace colorSpace = Resource::TextureColorSpace::Srgb);
			std::shared_ptr<Resource::TextureResource> Get(
				const std::filesystem::path& filePath) const;

			bool Contains(const std::filesystem::path& filePath) const;
			void Unload(const std::filesystem::path& filePath);
			void Clear() noexcept;

			std::size_t GetCount() const noexcept { return m_textures.size(); }
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			TextureManager() = default;

			// 絶対パス化と小文字化で、表記の違う同一Windowsパスを同じキーへそろえる。
			static std::wstring CreateKey(const std::filesystem::path& filePath);

			std::unordered_map<std::wstring, std::shared_ptr<Resource::TextureResource>> m_textures;
			std::string m_lastError;
		};
	} // namespace Manager
} // namespace Engine
