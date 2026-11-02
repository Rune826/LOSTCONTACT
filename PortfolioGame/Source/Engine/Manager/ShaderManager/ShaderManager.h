#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <d3d11.h>

#include "../../Utility/NonCopyable.h"

namespace Engine {
	namespace Resource {
		// 前方宣言
		class ShaderResource;
	}

	namespace Manager {
		// ShaderResourceを用途別の名前で管理し、同じHLSLの重複コンパイルを防ぐ。
		// 同じファイルでも入力レイアウトが異なり得るため、呼び出し側が一意なkeyを決める。
		class ShaderManager : public NonCopyable {
		public:
			// ShaderManagerのインスタンスを取得するための静的メソッド
			static ShaderManager& Instance()
			{
				static ShaderManager instance;
				return instance;
			}

			// 既存keyがあれば引数を使って再コンパイルせず、登録済みResourceを返す。
			std::shared_ptr<Resource::ShaderResource> Load(
				const std::string& key,
				const std::filesystem::path& filePath,
				const std::vector<D3D11_INPUT_ELEMENT_DESC>& inputElements,
				const std::string& vertexEntryPoint = "VSMain",
				const std::string& pixelEntryPoint = "PSMain");

			std::shared_ptr<Resource::ShaderResource> Get(const std::string& key) const;
			void Unload(const std::string& key);
			void Clear() noexcept;

			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			ShaderManager() = default;

			std::unordered_map<std::string, std::shared_ptr<Resource::ShaderResource>> m_shaders;
			std::string m_lastError;
		};
	} // namespace Manager
} // namespace Engine
