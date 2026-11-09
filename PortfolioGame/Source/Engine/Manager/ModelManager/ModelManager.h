#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "../../Utility/NonCopyable.h"

namespace Engine {
	namespace Resource {
		class ModelResource;
		struct ModelVertex;
	}

	namespace Manager {
		// モデルの正規化済みファイルパスを管理キーにして、同じGPUモデルの重複読み込みを防ぐ。
		// Managerと利用側がshared_ptrを共有するため、Unloadは利用中Resourceを強制破棄しない。
		class ModelManager : public NonCopyable {
		public:
			static ModelManager& Instance()
			{
				static ModelManager instance;
				return instance;
			}

			std::shared_ptr<Resource::ModelResource> Load(
				const std::filesystem::path& filePath);
			std::shared_ptr<Resource::ModelResource> Get(
				const std::filesystem::path& filePath) const;
			// プログラムで作った頂点・インデックスからモデルを作り、nameを管理キーにして共有する。
			// 同じnameが既にあれば、作り直さずにそれを返す（頂点は使わない）。
			std::shared_ptr<Resource::ModelResource> CreateFromMeshData(
				const std::filesystem::path& name,
				const std::vector<Resource::ModelVertex>& vertices,
				const std::vector<uint32_t>& indices);

			bool Contains(const std::filesystem::path& filePath) const;
			void Unload(const std::filesystem::path& filePath);
			void Clear() noexcept;

			std::size_t GetCount() const noexcept { return m_models.size(); }
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			ModelManager() = default;

			// 絶対パス化と小文字化で、表記の違う同一Windowsパスを同じキーへそろえる。
			static std::wstring CreateKey(const std::filesystem::path& filePath);

			std::unordered_map<std::wstring, std::shared_ptr<Resource::ModelResource>> m_models;
			std::string m_lastError;
		};
	} // namespace Manager
} // namespace Engine
