//! @file ShaderManager.cpp
//! @brief ShaderManagerの実装

#include "ShaderManager.h"

#include "../../Utility/FrameProfiler/FrameProfiler.h"

#include "../../Resource/Shader/ShaderResource.h"

namespace Engine {
	namespace Manager {
		//----------------------------------------------------------------------------
		//! シェーダーをコンパイルして、keyの名前で登録する。
		//! @detail コンパイルを起動時間の計測に載せる。keyが空・コンパイルに失敗した時は登録しない。
		//----------------------------------------------------------------------------
		std::shared_ptr<Resource::ShaderResource> ShaderManager::Load(
			const std::string& key,
			const std::filesystem::path& filePath,
			const std::vector<D3D11_INPUT_ELEMENT_DESC>& inputElements,
			const std::string& vertexEntryPoint,
			const std::string& pixelEntryPoint)
		{
			ScopedStartupTimer startupTimer("シェーダーのコンパイル");
			// keyはHLSL Pathだけでなく、用途と入力レイアウトを含む識別名として扱う。
			if (key.empty()) {
				m_lastError = "シェーダーの管理キーが空です。";
				return nullptr;
			}

			// 同じキーが登録済みなら、GPUリソースを作り直さず共有する。
			if (const auto found = m_shaders.find(key); found != m_shaders.end()) {
				m_lastError.clear();
				return found->second;
			}

			auto shader = std::make_shared<Resource::ShaderResource>();
			if (!shader->Load(
				filePath,
				inputElements,
				vertexEntryPoint,
				pixelEntryPoint)) {
				m_lastError = shader->GetLastError();
				return nullptr;
			}

			m_shaders.emplace(key, shader);
			m_lastError.clear();
			return shader;
		}

		//----------------------------------------------------------------------------
		//! 登録済みのシェーダーを返す。
		//----------------------------------------------------------------------------
		std::shared_ptr<Resource::ShaderResource> ShaderManager::Get(const std::string& key) const
		{
			const auto found = m_shaders.find(key);
			return found != m_shaders.end() ? found->second : nullptr;
		}

		//----------------------------------------------------------------------------
		//! シェーダーを共有の一覧から外す。
		//----------------------------------------------------------------------------
		void ShaderManager::Unload(const std::string& key)
		{
			// Componentがshared_ptrを持つ間は、Managerから消してもGPU Resourceは生存する。
			m_shaders.erase(key);
		}

		//----------------------------------------------------------------------------
		//! 登録している全てのシェーダーを手放す。
		//----------------------------------------------------------------------------
		void ShaderManager::Clear() noexcept
		{
			// Rendererを破棄する前に呼び、シェーダーのGPU参照を先に解放する。
			m_shaders.clear();
			m_lastError.clear();
		}
	} // namespace Manager
} // namespace Engine
