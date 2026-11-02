#include "TextureManager.h"

#include <algorithm>
#include <cwctype>

#include "../../Resource/Texture/TextureResource.h"

namespace Engine {
		namespace Manager {
			namespace {
			// 実在Pathの表記を統一し、同じ画像を別名で二重登録しないための前処理。
			std::filesystem::path ResolvePathForKey(const std::filesystem::path& filePath)
			{
				if (filePath.empty()) {
					return {};
				}

				std::error_code error;
				if (std::filesystem::exists(filePath, error)) {
					return std::filesystem::weakly_canonical(filePath, error);
				}

				if (filePath.is_relative()) {
					const std::filesystem::path projectRelativePath =
						std::filesystem::current_path() / "PortfolioGame" / filePath;
					if (std::filesystem::exists(projectRelativePath, error)) {
						return std::filesystem::weakly_canonical(projectRelativePath, error);
					}
				}

				// 存在しない場合もGet・Unloadで同じキーを作れるよう、絶対パスへそろえる。
				return std::filesystem::absolute(filePath, error).lexically_normal();
			}
		}

		std::shared_ptr<Resource::TextureResource> TextureManager::Load(
			const std::filesystem::path& filePath)
		{
			if (filePath.empty()) {
				m_lastError = "テクスチャのファイルパスが空です。";
				return nullptr;
			}

			// 読み込み前のPathでも既存Resourceを見つけ、画像デコードとGPU転送を省く。
			const std::wstring key = CreateKey(filePath);
			if (const auto found = m_textures.find(key); found != m_textures.end()) {
				m_lastError.clear();
				return found->second;
			}

			auto texture = std::make_shared<Resource::TextureResource>();
			if (!texture->Load(filePath)) {
				m_lastError = texture->GetLastError();
				return nullptr;
			}

			// TextureResourceが解決した実在パスを最終的な管理キーとして使う。
			m_textures.emplace(CreateKey(texture->GetFilePath()), texture);
			m_lastError.clear();
			return texture;
		}

		std::shared_ptr<Resource::TextureResource> TextureManager::Get(
			const std::filesystem::path& filePath) const
		{
			const auto found = m_textures.find(CreateKey(filePath));
			return found != m_textures.end() ? found->second : nullptr;
		}

		bool TextureManager::Contains(const std::filesystem::path& filePath) const
		{
			return m_textures.contains(CreateKey(filePath));
		}

		void TextureManager::Unload(const std::filesystem::path& filePath)
		{
			// Componentがshared_ptrを保持中なら、そのComponentが破棄されるまでGPUリソースは残る。
			m_textures.erase(CreateKey(filePath));
		}

		void TextureManager::Clear() noexcept
		{
			// Renderer破棄前にManagerの所有権を手放す。利用側が残る場合はshared_ptrが寿命を延長する。
			m_textures.clear();
			m_lastError.clear();
		}

		std::wstring TextureManager::CreateKey(const std::filesystem::path& filePath)
		{
			std::wstring key = ResolvePathForKey(filePath).wstring();
			std::transform(
				key.begin(),
				key.end(),
				key.begin(),
				[](wchar_t character) {
					return static_cast<wchar_t>(std::towlower(character));
				});
			return key;
		}
	} // namespace Manager
} // namespace Engine
