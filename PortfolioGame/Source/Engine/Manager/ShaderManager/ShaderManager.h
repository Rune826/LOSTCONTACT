//! @file ShaderManager.h
//! @brief シェーダーを用途別の名前で共有し、同じHLSLの重複コンパイルを防ぐShaderManager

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
		//! ShaderResourceを用途別の名前で管理し、同じHLSLの重複コンパイルを防ぐ。
		//! @detail 同じファイルでも入力レイアウトが異なり得るため、呼び出し側が一意なkeyを決める。
		class ShaderManager : public NonCopyable {
		public:
			//! ShaderManagerのただ1つのインスタンスを返す。
			//! @return ただ1つのShaderManager
			static ShaderManager& Instance()
			{
				static ShaderManager instance;
				return instance;
			}

			//  シェーダーをコンパイルして、keyの名前で登録する。
			//! @param [in] key              用途と入力レイアウトを含む識別名。既存keyがあれば、ほかの引数を使って再コンパイルせず、登録済みResourceを返す
			//! @param [in] filePath         HLSLのファイルパス
			//! @param [in] inputElements    頂点の入力レイアウト
			//! @param [in] vertexEntryPoint 頂点シェーダーの関数名
			//! @param [in] pixelEntryPoint  ピクセルシェーダーの関数名
			//! @return 登録したシェーダー。失敗した時はnullptr（理由はGetLastError）
			std::shared_ptr<Resource::ShaderResource> Load(
				const std::string& key,
				const std::filesystem::path& filePath,
				const std::vector<D3D11_INPUT_ELEMENT_DESC>& inputElements,
				const std::string& vertexEntryPoint = "VSMain",
				const std::string& pixelEntryPoint = "PSMain");

			//  登録済みのシェーダーを返す。
			//! @param [in] key 識別名
			//! @return 登録済みのシェーダー。無ければnullptr
			std::shared_ptr<Resource::ShaderResource> Get(const std::string& key) const;
			//  シェーダーを共有の一覧から外す。
			//! @param [in] key 識別名
			void Unload(const std::string& key);
			//  登録している全てのシェーダーを手放す。
			void Clear() noexcept;

			//! 直前に失敗した理由を返す。
			//! @return 失敗の理由。直前の読み込みが成功していれば空
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			//! Instance()からのみ作れるよう、コンストラクターを非公開にする。
			ShaderManager() = default;

			//! シェーダーの一覧（キーは呼び出し側が決めた識別名）
			std::unordered_map<std::string, std::shared_ptr<Resource::ShaderResource>> m_shaders;
			std::string m_lastError;	//!< 直前に失敗した理由
		};
	} // namespace Manager
} // namespace Engine
