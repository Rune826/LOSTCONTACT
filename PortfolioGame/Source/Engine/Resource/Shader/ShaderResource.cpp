#include "ShaderResource.h"

#include <fstream>
#include <sstream>
#include <utility>

#include <d3dcompiler.h>

#include "../../Renderer/Renderer.h"

#pragma comment(lib, "d3dcompiler.lib")

namespace Engine {
	namespace Resource {
		namespace {
			// 実行フォルダとソリューション直下の両方からリソースを探す。
			std::filesystem::path ResolveShaderPath(const std::filesystem::path& filePath)
			{
				if (filePath.empty()) {
					return {};
				}

				std::error_code error;
				if (std::filesystem::exists(filePath, error)) {
					return filePath;
				}

				if (filePath.is_relative()) {
					const std::filesystem::path projectRelativePath =
						std::filesystem::current_path() / "PortfolioGame" / filePath;
					if (std::filesystem::exists(projectRelativePath, error)) {
						return projectRelativePath;
					}
				}

				return {};
			}

			std::string CreateHResultMessage(const char* operation, HRESULT result)
			{
				std::ostringstream stream;
				stream << operation << "に失敗しました。HRESULT=0x"
					<< std::hex << std::uppercase << static_cast<unsigned long>(result);
				return stream.str();
			}

			bool CompileShader(
				const std::filesystem::path& shaderPath,
				const char* entryPoint,
				const char* target,
				Microsoft::WRL::ComPtr<ID3DBlob>& shaderBlob,
				std::string& errorMessage)
			{
				// ファイル内容を明示的に読み込み、Debug用フラグとコンパイルエラーを一元管理する。
				std::ifstream shaderFile(shaderPath, std::ios::binary | std::ios::ate);
				if (!shaderFile) {
					errorMessage = "シェーダーファイルを開けませんでした: " + shaderPath.string();
					return false;
				}

				const std::streamsize shaderFileSize = shaderFile.tellg();
				if (shaderFileSize <= 0) {
					errorMessage = "シェーダーファイルが空です: " + shaderPath.string();
					return false;
				}

				shaderFile.seekg(0, std::ios::beg);
				std::vector<char> shaderSource(static_cast<std::size_t>(shaderFileSize));
				if (!shaderFile.read(shaderSource.data(), shaderFileSize)) {
					errorMessage = "シェーダーファイルの読み込みに失敗しました: " + shaderPath.string();
					return false;
				}

				// UTF-8 BOMが付いていても、HLSLコンパイラへ渡す前に読み飛ばす。
				std::size_t sourceOffset = 0;
				if (shaderSource.size() >= 3 &&
					static_cast<unsigned char>(shaderSource[0]) == 0xEF &&
					static_cast<unsigned char>(shaderSource[1]) == 0xBB &&
					static_cast<unsigned char>(shaderSource[2]) == 0xBF) {
					sourceOffset = 3;
				}

				UINT compileFlags = D3DCOMPILE_ENABLE_STRICTNESS;
#if defined(_DEBUG)
				compileFlags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

				const std::string shaderName = shaderPath.string();
				Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
				const HRESULT result = D3DCompile(
					shaderSource.data() + sourceOffset,
					shaderSource.size() - sourceOffset,
					shaderName.c_str(),
					nullptr,
					D3D_COMPILE_STANDARD_FILE_INCLUDE,
					entryPoint,
					target,
					compileFlags,
					0,
					shaderBlob.GetAddressOf(),
					errorBlob.GetAddressOf());

				if (SUCCEEDED(result)) {
					return true;
				}

				errorMessage = "シェーダーのコンパイルに失敗しました。";
				if (errorBlob && errorBlob->GetBufferPointer()) {
					errorMessage += "\n";
					errorMessage.append(
						static_cast<const char*>(errorBlob->GetBufferPointer()),
						errorBlob->GetBufferSize());
				}
				return false;
			}
		}

		bool ShaderResource::Load(
			const std::filesystem::path& filePath,
			const std::vector<D3D11_INPUT_ELEMENT_DESC>& inputElements,
			const std::string& vertexEntryPoint,
			const std::string& pixelEntryPoint)
		{
			// 途中失敗時に前回のShader一式を使い続けないよう、最初に解放する。
			Unload();

			ID3D11Device* device = Renderer::GetDevice();
			if (!device) {
				m_lastError = "Rendererの初期化前にシェーダーを読み込もうとしました。";
				return false;
			}

			m_filePath = ResolveShaderPath(filePath);
			if (m_filePath.empty()) {
				m_lastError = "シェーダーファイルが見つかりません: " + filePath.string();
				return false;
			}

			if (inputElements.empty()) {
				m_lastError = "シェーダーの入力レイアウトが空です。";
				return false;
			}

			m_vertexEntryPoint = vertexEntryPoint;
			m_pixelEntryPoint = pixelEntryPoint;

			// 頂点Shaderのコンパイル結果は、Shader本体と入力レイアウトの両方へ使う。
			Microsoft::WRL::ComPtr<ID3DBlob> vertexShaderBlob;
			if (!CompileShader(
				m_filePath,
				m_vertexEntryPoint.c_str(),
				"vs_5_0",
				vertexShaderBlob,
				m_lastError)) {
				return false;
			}

			Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader;
			HRESULT result = device->CreateVertexShader(
				vertexShaderBlob->GetBufferPointer(),
				vertexShaderBlob->GetBufferSize(),
				nullptr,
				vertexShader.GetAddressOf());
			if (FAILED(result)) {
				m_lastError = CreateHResultMessage("頂点シェーダーの作成", result);
				return false;
			}

			Microsoft::WRL::ComPtr<ID3D11InputLayout> inputLayout;
			result = device->CreateInputLayout(
				inputElements.data(),
				static_cast<UINT>(inputElements.size()),
				vertexShaderBlob->GetBufferPointer(),
				vertexShaderBlob->GetBufferSize(),
				inputLayout.GetAddressOf());
			if (FAILED(result)) {
				m_lastError = CreateHResultMessage("シェーダー入力レイアウトの作成", result);
				return false;
			}

			Microsoft::WRL::ComPtr<ID3DBlob> pixelShaderBlob;
			if (!CompileShader(
				m_filePath,
				m_pixelEntryPoint.c_str(),
				"ps_5_0",
				pixelShaderBlob,
				m_lastError)) {
				return false;
			}

			Microsoft::WRL::ComPtr<ID3D11PixelShader> pixelShader;
			result = device->CreatePixelShader(
				pixelShaderBlob->GetBufferPointer(),
				pixelShaderBlob->GetBufferSize(),
				nullptr,
				pixelShader.GetAddressOf());
			if (FAILED(result)) {
				m_lastError = CreateHResultMessage("ピクセルシェーダーの作成", result);
				return false;
			}

			// 全段階が成功してからメンバーへ移し、半端な読み込み済み状態を作らない。
			m_vertexShader = std::move(vertexShader);
			m_pixelShader = std::move(pixelShader);
			m_inputLayout = std::move(inputLayout);
			m_lastError.clear();
			return true;
		}

		void ShaderResource::Unload() noexcept
		{
			m_vertexShader.Reset();
			m_pixelShader.Reset();
			m_inputLayout.Reset();
			m_filePath.clear();
			m_vertexEntryPoint.clear();
			m_pixelEntryPoint.clear();
			m_lastError.clear();
		}

		bool ShaderResource::Bind() const noexcept
		{
			// Input Assembler、Vertex Shader、Pixel Shaderの3段階を同じResourceへそろえる。
			ID3D11DeviceContext* context = Renderer::GetDeviceContext();
			if (!context || !IsLoaded()) {
				return false;
			}

			// 影の地図へ描いている間は、光からの距離（深度）だけが要るので、ピクセルシェーダーを付けない
			// （色は捨てられるのに、画素ごとの光の計算を走らせないため）。
			const bool depthOnly = Renderer::IsShadowPass();
			// 直前と同じシェーダーなら、設定し直さない。
			if (Renderer::IsShaderBound(this, depthOnly)) {
				return true;
			}
			context->IASetInputLayout(m_inputLayout.Get());
			context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
			context->PSSetShader(depthOnly ? nullptr : m_pixelShader.Get(), nullptr, 0);
			Renderer::SetBoundShader(this, depthOnly);
			return true;
		}

		bool ShaderResource::IsLoaded() const noexcept
		{
			return m_vertexShader && m_pixelShader && m_inputLayout;
		}
	} // namespace Resource
} // namespace Engine
