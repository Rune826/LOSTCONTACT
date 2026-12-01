#include "ModelManager.h"

#include "../../Utility/FrameProfiler/FrameProfiler.h"
#include "../../Utility/ResourcePath/ResourcePath.h"

#include <algorithm>
#include <cwctype>

#include "../../Resource/Model/ModelResource.h"

namespace Engine {
	namespace Manager {
		std::shared_ptr<Resource::ModelResource> ModelManager::Load(
			const std::filesystem::path& filePath)
		{
			ScopedStartupTimer startupTimer("モデルの読み込み（材質の画像を含む）");
			if (filePath.empty()) {
				m_lastError = "モデルのファイルパスが空です。";
				return nullptr;
			}

			// 読み込み前のPathでも既存Resourceを見つけ、ファイルの読み込みとGPU Buffer作成を省く。
			const std::wstring key = CreateKey(filePath);
			if (const auto found = m_models.find(key); found != m_models.end()) {
				m_lastError.clear();
				return found->second;
			}

			auto model = std::make_shared<Resource::ModelResource>();
			if (!model->Load(filePath)) {
				m_lastError = model->GetLastError();
				return nullptr;
			}

			// ModelResourceが解決した実在パスを最終的な管理キーとして使う。
			const std::wstring resolvedKey = CreateKey(model->GetFilePath());
			if (const auto found = m_models.find(resolvedKey); found != m_models.end()) {
				m_lastError.clear();
				return found->second;
			}

			m_models.emplace(resolvedKey, model);
			m_lastError.clear();
			return model;
		}

		std::shared_ptr<Resource::ModelResource> ModelManager::Get(
			const std::filesystem::path& filePath) const
		{
			const auto found = m_models.find(CreateKey(filePath));
			return found != m_models.end() ? found->second : nullptr;
		}

		std::shared_ptr<Resource::ModelResource> ModelManager::CreateFromMeshData(
			const std::filesystem::path& name,
			const std::vector<Resource::ModelVertex>& vertices,
			const std::vector<uint32_t>& indices)
		{
			if (name.empty()) {
				m_lastError = "モデルの名前が空です。";
				return nullptr;
			}
			const std::wstring key = CreateKey(name);
			if (const auto found = m_models.find(key); found != m_models.end()) {
				m_lastError.clear();
				return found->second;
			}

			auto model = std::make_shared<Resource::ModelResource>();
			if (!model->CreateFromMeshData(name, vertices, indices)) {
				m_lastError = model->GetLastError();
				return nullptr;
			}
			m_models.emplace(key, model);
			m_lastError.clear();
			return model;
		}

		bool ModelManager::Contains(const std::filesystem::path& filePath) const
		{
			return m_models.contains(CreateKey(filePath));
		}

		void ModelManager::Unload(const std::filesystem::path& filePath)
		{
			// Componentがshared_ptrを保持中なら、破棄されるまでGPUリソースは残る。
			m_models.erase(CreateKey(filePath));
		}

		void ModelManager::Clear() noexcept
		{
			// Renderer破棄前にManagerの所有権を手放す。利用側が残る場合はshared_ptrが寿命を延長する。
			m_models.clear();
			m_lastError.clear();
		}

		std::wstring ModelManager::CreateKey(const std::filesystem::path& filePath)
		{
			// 4つのManagerで同じ作り方にする（→ Utility/ResourcePath）。
			return MakeResourceKey(filePath);
		}
	} // namespace Manager
} // namespace Engine
