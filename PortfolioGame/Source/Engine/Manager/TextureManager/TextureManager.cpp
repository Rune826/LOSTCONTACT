#include "TextureManager.h"

#include "../../Utility/FrameProfiler/FrameProfiler.h"
#include "../../Utility/ResourcePath/ResourcePath.h"

#include <algorithm>
#include <cwctype>

#include "../../Resource/Texture/TextureResource.h"

namespace Engine {
		namespace Manager {
			namespace {
		}

		std::shared_ptr<Resource::TextureResource> TextureManager::Load(
			const std::filesystem::path& filePath,
			Resource::TextureColorSpace colorSpace)
		{
			// 値の画像（Linear）は、管理キーの終わりに印を付けて、色として読んだ同じファイルと分ける。
			const auto makeKey = [colorSpace](const std::filesystem::path& path) {
				std::wstring key = CreateKey(path);
				if (colorSpace == Resource::TextureColorSpace::Linear) {
					key += L"|linear";
				}
				return key;
			};
			ScopedStartupTimer startupTimer("画像の読み込み");
			if (filePath.empty()) {
				m_lastError = "テクスチャのファイルパスが空です。";
				return nullptr;
			}

			// 読み込み前のPathでも既存Resourceを見つけ、画像デコードとGPU転送を省く。
			const std::wstring key = makeKey(filePath);
			if (const auto found = m_textures.find(key); found != m_textures.end()) {
				m_lastError.clear();
				return found->second;
			}

			auto texture = std::make_shared<Resource::TextureResource>();
			if (!texture->Load(filePath, colorSpace)) {
				m_lastError = texture->GetLastError();
				return nullptr;
			}

			// TextureResourceが解決した実在パスを最終的な管理キーとして使う。
			m_textures.emplace(makeKey(texture->GetFilePath()), texture);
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
			// 4つのManagerで同じ作り方にする（→ Utility/ResourcePath）。
			return MakeResourceKey(filePath);
		}
	} // namespace Manager
} // namespace Engine
