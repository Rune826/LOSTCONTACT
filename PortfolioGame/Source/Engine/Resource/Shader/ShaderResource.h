//! @file ShaderResource.h
//! @brief HLSLの頂点・ピクセルシェーダーと入力レイアウトを持つShaderResource

#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <d3d11.h>
#include <wrl/client.h>

namespace Engine {
	namespace Resource {
		//! HLSLのコンパイル結果と入力レイアウトをまとめて保持するGPUリソース。
		//! @detail GameObject固有の状態は持たず、複数のModelRendererから共有して使う。
		class ShaderResource {
		public:
			ShaderResource() = default;
			~ShaderResource() = default;

			ShaderResource(const ShaderResource&) = delete;
			ShaderResource& operator=(const ShaderResource&) = delete;

			//  同じHLSLから頂点・ピクセルShaderをコンパイルし、頂点形式もGPUへ登録する。
			//! @param [in] filePath         HLSLのファイルのパス
			//! @param [in] inputElements    頂点形式（ModelResource::GetInputLayoutなど）。空ではいけない
			//! @param [in] vertexEntryPoint 頂点シェーダーの関数名
			//! @param [in] pixelEntryPoint  ピクセルシェーダーの関数名
			//! @retval true  読み込めた
			//! @retval false 読み込めなかった。理由はGetLastErrorで分かる
			bool Load(
				const std::filesystem::path& filePath,
				const std::vector<D3D11_INPUT_ELEMENT_DESC>& inputElements,
				const std::string& vertexEntryPoint = "VSMain",
				const std::string& pixelEntryPoint = "PSMain");
			//  シェーダーを手放し、パス・関数名・失敗の理由も空にする。
			void Unload() noexcept;

			//  頂点入力形式・頂点シェーダー・ピクセルシェーダーを現在の描画処理へ設定する。
			//! @retval true  設定した（直前と同じで、設定し直さなかった時も含む）
			//! @retval false 描画の準備ができていないか、読み込んでいない
			bool Bind() const noexcept;

			//  読み込み済みかを返す。
			//! @retval true  頂点・ピクセルシェーダーと入力レイアウトがそろっている
			//! @retval false 読み込んでいない
			bool IsLoaded() const noexcept;
			//! シェーダーファイルのパスを返す。
			//! @return 見つけたシェーダーファイルのパス
			const std::filesystem::path& GetFilePath() const noexcept { return m_filePath; }
			//! 最後に失敗した理由を返す。
			//! @return 失敗の理由。成功した後は空
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			std::filesystem::path m_filePath;	//!< 読み込んだシェーダーファイルのパス
			std::string m_vertexEntryPoint;		//!< HLSLの頂点シェーダー関数名
			std::string m_pixelEntryPoint;		//!< HLSLのピクセルシェーダー関数名
			std::string m_lastError;			//!< 最後に発生したエラーの内容

			Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader;	//!< 頂点シェーダーのGPUリソース
			Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader;	//!< ピクセルシェーダーのGPUリソース
			Microsoft::WRL::ComPtr<ID3D11InputLayout> m_inputLayout;	//!< 頂点入力形式のGPUリソース
		};
	} // namespace Resource
} // namespace Engine
