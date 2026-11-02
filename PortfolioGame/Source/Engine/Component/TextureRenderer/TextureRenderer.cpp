#include "TextureRenderer.h"

#include <utility>

#include "../../Manager/TextureManager/TextureManager.h"
#include "../../Resource/Texture/TextureResource.h"
#include "../../Utility/Debug.h"

namespace Engine {
	namespace Component {
		TextureRenderer::TextureRenderer(std::filesystem::path filePath)
			: m_requestedFilePath(std::move(filePath))
		{
		}

		void TextureRenderer::Init()
		{
			// コンストラクターで受けたPathは、Component初期化時にManagerの共有Resourceへ変換する。
			if (m_requestedFilePath.empty()) {
				m_lastError = "TextureRendererにテクスチャのファイルパスが設定されていません。";
			}
			else {
				SetTexture(m_requestedFilePath);
			}

			if (!m_lastError.empty()) {
				Debug::LogError(m_lastError);
			}
		}

		void TextureRenderer::Uninit()
		{
			ClearTexture();
		}

		bool TextureRenderer::SetTexture(const std::filesystem::path& filePath)
		{
			m_requestedFilePath = filePath;
			if (m_requestedFilePath.empty()) {
				ClearTexture();
				m_lastError = "テクスチャのファイルパスが空です。";
				return false;
			}

			// 同じPathが読み込み済みなら、Managerから既存shared_ptrが返る。
			auto texture = Manager::TextureManager::Instance().Load(m_requestedFilePath);
			if (!texture) {
				m_texture.reset();
				m_lastError = Manager::TextureManager::Instance().GetLastError();
				return false;
			}

			m_texture = std::move(texture);
			m_requestedFilePath = m_texture->GetFilePath();
			m_lastError.clear();
			return true;
		}

		void TextureRenderer::SetTexture(
			std::shared_ptr<Resource::TextureResource> texture)
		{
			m_texture = std::move(texture);
			if (m_texture && m_texture->IsLoaded()) {
				m_requestedFilePath = m_texture->GetFilePath();
				m_lastError.clear();
			}
			else {
				m_requestedFilePath.clear();
				m_lastError = "TextureRendererに未読み込みのTextureResourceが設定されました。";
			}
		}

		void TextureRenderer::ClearTexture() noexcept
		{
			m_texture.reset();
			m_requestedFilePath.clear();
			m_lastError.clear();
		}

		const std::filesystem::path& TextureRenderer::GetFilePath() const noexcept
		{
			return m_texture ? m_texture->GetFilePath() : m_requestedFilePath;
		}

		uint32_t TextureRenderer::GetWidth() const noexcept
		{
			return m_texture ? m_texture->GetWidth() : 0;
		}

		uint32_t TextureRenderer::GetHeight() const noexcept
		{
			return m_texture ? m_texture->GetHeight() : 0;
		}

		bool TextureRenderer::IsReady() const noexcept
		{
			return m_texture && m_texture->IsLoaded();
		}

		bool TextureRenderer::Bind(uint32_t slot) const noexcept
		{
			// 実際のDirect3D設定はResourceへ任せ、Componentは準備状態だけを判定する。
			return IsReady() && m_texture->Bind(slot);
		}

		void TextureRenderer::Unbind(uint32_t slot) noexcept
		{
			Resource::TextureResource::Unbind(slot);
		}
	} // namespace Component
} // namespace Engine
