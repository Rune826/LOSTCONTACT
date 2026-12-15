//! @file TextureManager.cpp
//! @brief TextureManagerの実装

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

		//----------------------------------------------------------------------------
		//! 画像を読み込む。読み込み済みなら、同じ物を返す。
		//! @detail 読み込みを起動時間の計測に載せる。失敗した物は一覧に残さない。
		//----------------------------------------------------------------------------
		std::shared_ptr<Resource::TextureResource> TextureManager::Load(
			const std::filesystem::path& filePath,
			Resource::TextureColorSpace colorSpace)
		{
			ScopedStartupTimer startupTimer("画像の読み込み");
			if (filePath.empty()) {
				m_lastError = "テクスチャのファイルパスが空です。";
				return nullptr;
			}

			// 読み込み前のPathでも既存Resourceを見つけ、画像デコードとGPU転送を省く。
			const std::wstring key = CreateKey(filePath, colorSpace);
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
			m_textures.emplace(CreateKey(texture->GetFilePath(), colorSpace), texture);
			m_lastError.clear();
			return texture;
		}

		//----------------------------------------------------------------------------
		//! colorSpaceの読み方で読み込み済みの画像を返す。
		//! @detail Loadと同じキーで探すので、同じファイルでも読み方が違う物は見つからない。
		//----------------------------------------------------------------------------
		std::shared_ptr<Resource::TextureResource> TextureManager::Get(
			const std::filesystem::path& filePath,
			Resource::TextureColorSpace colorSpace) const
		{
			const auto found = m_textures.find(CreateKey(filePath, colorSpace));
			return found != m_textures.end() ? found->second : nullptr;
		}

		//----------------------------------------------------------------------------
		//! 画像をcolorSpaceの読み方で読み込み済みかを返す。
		//----------------------------------------------------------------------------
		bool TextureManager::Contains(
			const std::filesystem::path& filePath,
			Resource::TextureColorSpace colorSpace) const
		{
			return m_textures.contains(CreateKey(filePath, colorSpace));
		}

		//----------------------------------------------------------------------------
		//! colorSpaceの読み方で読んだ画像を共有の一覧から外す。
		//----------------------------------------------------------------------------
		void TextureManager::Unload(
			const std::filesystem::path& filePath,
			Resource::TextureColorSpace colorSpace)
		{
			// Componentがshared_ptrを保持中なら、そのComponentが破棄されるまでGPUリソースは残る。
			m_textures.erase(CreateKey(filePath, colorSpace));
		}

		//----------------------------------------------------------------------------
		//! 共有している全ての画像を手放す。
		//----------------------------------------------------------------------------
		void TextureManager::Clear() noexcept
		{
			// Renderer破棄前にManagerの所有権を手放す。利用側が残る場合はshared_ptrが寿命を延長する。
			m_textures.clear();
			m_lastError.clear();
		}

		//----------------------------------------------------------------------------
		//! ファイルパスと読み方から管理キーを作る。
		//! @detail 絶対パス化と小文字化で、表記の違う同一Windowsパスを同じキーへそろえる。
		//----------------------------------------------------------------------------
		std::wstring TextureManager::CreateKey(const std::filesystem::path& filePath, Resource::TextureColorSpace colorSpace)
		{
			// 4つのManagerで同じ作り方にする（→ Utility/ResourcePath）。
			std::wstring key = MakeResourceKey(filePath);
			// 値の画像（Linear）は、管理キーの終わりに印を付けて、色として読んだ同じファイルと分ける。
			if (colorSpace == Resource::TextureColorSpace::Linear) {
				key += L"|linear";
			}
			return key;
		}
	} // namespace Manager
} // namespace Engine
