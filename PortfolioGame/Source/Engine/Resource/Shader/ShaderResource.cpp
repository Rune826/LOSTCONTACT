//! @file ShaderResource.cpp
//! @brief ShaderResourceの実装（コンパイル結果の保存を含む）

#include "ShaderResource.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <utility>

#include <d3dcompiler.h>

#include "../../Renderer/Renderer.h"

#pragma comment(lib, "d3dcompiler.lib")

namespace Engine {
	namespace Resource {
		namespace {
			//----------------------------------------------------------------------------
			//! 実行フォルダとソリューション直下の両方からリソースを探す。
			//! @detail 実行フォルダに無い相対パスは、ソリューション直下から起動した時の PortfolioGame/ からも探す。
			//! @param [in] filePath 探すファイルのパス
			//! @return 見つけたファイルのパス。見つからなければ空
			//----------------------------------------------------------------------------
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

			//----------------------------------------------------------------------------
			//! HRESULTの結果からエラーメッセージを生成する。
			//! @param [in] operation 失敗した操作の名前
			//! @param [in] result    失敗した時のHRESULT
			//! @return 「操作の名前に失敗しました。HRESULT=0x…」の形の文
			//----------------------------------------------------------------------------
			std::string CreateHResultMessage(const char* operation, HRESULT result)
			{
				std::ostringstream stream;
				stream << operation << "に失敗しました。HRESULT=0x"
					<< std::hex << std::uppercase << static_cast<unsigned long>(result);
				return stream.str();
			}

			// ---------------------------------------------------------------------------------
			// コンパイル結果の保存
			// ---------------------------------------------------------------------------------

			//! コンパイル結果を保存するフォルダ（実行フォルダから見た場所）。
			//! @detail 今まで：起動のたびに、全部のHLSLをコンパイルしていた（起動時間のうち約0.3秒）。
			//! 変更後：コンパイル結果を実行フォルダの Cache/Shaders へ保存し、次の起動からは、それを読むだけにする。
			//! （1）保存したファイルの名前に、HLSLの中身から作った値（ハッシュ）を入れる。HLSLを1文字でも変えると名前が変わるので、
			//! 古い結果を使ってしまう事は無い。
			//! （2）`#include` した先の変更も拾えるよう、ハッシュは「同じフォルダにある全部の .hlsl / .hlsli」から作る。
			//! （3）保存できない（書き込めないフォルダ）・読めない・壊れている時は、今までどおりコンパイルする。
			constexpr const char* ShaderCacheFolder = "Cache/Shaders";

			//----------------------------------------------------------------------------
			//! バイト列を、ハッシュの値へ混ぜ込む（FNV-1a、64ビット）。
			//! @param [in,out] hash 混ぜ込む先のハッシュの値
			//! @param [in]     data 混ぜ込むバイト列の先頭
			//! @param [in]     size 混ぜ込むバイト数
			//----------------------------------------------------------------------------
			void HashBytes(std::uint64_t& hash, const void* data, std::size_t size) noexcept
			{
				// FNV-1a（64ビット）。
				const auto* bytes = static_cast<const unsigned char*>(data);
				for (std::size_t index = 0; index < size; ++index) {
					hash ^= bytes[index];
					hash *= 1099511628211ull;
				}
			}

			//----------------------------------------------------------------------------
			//! シェーダーのフォルダにある全部のHLSLと、コンパイルの条件から、保存するファイルの名前を作る。
			//! @detail 名前は「`シェーダー名_入口_種類_ハッシュ.cso`」。
			//! @param [in] shaderPath   HLSLのファイルのパス
			//! @param [in] entryPoint   入口の関数名
			//! @param [in] target       コンパイルの種類（`vs_5_0` など）
			//! @param [in] compileFlags コンパイルの指定
			//! @return 保存するファイルのパス。フォルダを読めない・HLSLが無い時は空
			//----------------------------------------------------------------------------
			std::filesystem::path MakeShaderCachePath(
				const std::filesystem::path& shaderPath, const char* entryPoint, const char* target, UINT compileFlags)
			{
				std::error_code error;
				std::vector<std::filesystem::path> sources;
				for (const auto& entry : std::filesystem::directory_iterator(shaderPath.parent_path(), error)) {
					const std::filesystem::path extension = entry.path().extension();
					if (entry.is_regular_file(error) && (extension == ".hlsl" || extension == ".hlsli")) {
						sources.push_back(entry.path());
					}
				}
				if (error || sources.empty()) {
					return {};
				}
				// フォルダを読む順は決まっていないので、名前の順にそろえる。
				std::sort(sources.begin(), sources.end());

				std::uint64_t hash = 14695981039346656037ull;
				for (const std::filesystem::path& source : sources) {
					std::ifstream file(source, std::ios::binary);
					if (!file) {
						return {};
					}
					std::ostringstream content;
					content << file.rdbuf();
					const std::string text = content.str();
					const std::string name = source.filename().string();
					HashBytes(hash, name.data(), name.size());
					HashBytes(hash, text.data(), text.size());
				}
				HashBytes(hash, entryPoint, std::strlen(entryPoint));
				HashBytes(hash, target, std::strlen(target));
				HashBytes(hash, &compileFlags, sizeof(compileFlags));
				// コンパイラの版が変わった時も、作り直す。
				const int compilerVersion = D3D_COMPILER_VERSION;
				HashBytes(hash, &compilerVersion, sizeof(compilerVersion));

				char hashText[17]{};
				std::snprintf(hashText, sizeof(hashText), "%016llx", static_cast<unsigned long long>(hash));
				return std::filesystem::path(ShaderCacheFolder) /
					(shaderPath.stem().string() + "_" + entryPoint + "_" + target + "_" + hashText + ".cso");
			}

			//----------------------------------------------------------------------------
			//! 保存してあるコンパイル結果を読む。
			//! @param [in]  cachePath  保存したファイルのパス
			//! @param [out] shaderBlob 読んだコンパイル結果。失敗した時は変えない
			//! @retval true  読めた
			//! @retval false 無い・壊れている
			//----------------------------------------------------------------------------
			bool LoadCachedShader(const std::filesystem::path& cachePath, Microsoft::WRL::ComPtr<ID3DBlob>& shaderBlob)
			{
				std::ifstream file(cachePath, std::ios::binary | std::ios::ate);
				if (!file) {
					return false;
				}
				const std::streamsize size = file.tellg();
				// コンパイル結果（DXBC）は、先頭が "DXBC" で、24バイト目から全体の大きさが入っている。
				constexpr std::streamsize HeaderSize = 28;
				if (size < HeaderSize) {
					return false;
				}
				std::vector<char> bytes(static_cast<std::size_t>(size));
				file.seekg(0, std::ios::beg);
				if (!file.read(bytes.data(), size)) {
					return false;
				}
				std::uint32_t storedSize = 0;
				std::memcpy(&storedSize, bytes.data() + 24, sizeof(storedSize));
				if (std::memcmp(bytes.data(), "DXBC", 4) != 0 || storedSize != static_cast<std::uint32_t>(size)) {
					return false;
				}
				Microsoft::WRL::ComPtr<ID3DBlob> blob;
				if (FAILED(D3DCreateBlob(bytes.size(), blob.GetAddressOf()))) {
					return false;
				}
				std::memcpy(blob->GetBufferPointer(), bytes.data(), bytes.size());
				shaderBlob = std::move(blob);
				return true;
			}

			//----------------------------------------------------------------------------
			//! コンパイル結果を保存する。
			//! @detail 同じシェーダーの古い結果（HLSLを変える前の物）は消す。失敗しても何もしない。
			//! @param [in] cachePath  保存先のパス（MakeShaderCachePathで作った物）
			//! @param [in] shaderBlob 保存するコンパイル結果
			//----------------------------------------------------------------------------
			void SaveCachedShader(const std::filesystem::path& cachePath, ID3DBlob* shaderBlob)
			{
				std::error_code error;
				std::filesystem::create_directories(cachePath.parent_path(), error);
				if (error) {
					return;
				}
				// 名前は「シェーダー名_入口_種類_ハッシュ.cso」。ハッシュより前が同じ物が、古い結果。
				const std::string fileName = cachePath.filename().string();
				const std::string prefix = fileName.substr(0, fileName.size() - (16 + 4));
				for (const auto& entry : std::filesystem::directory_iterator(cachePath.parent_path(), error)) {
					const std::string other = entry.path().filename().string();
					if (other != fileName && other.size() == fileName.size() && other.compare(0, prefix.size(), prefix) == 0) {
						std::error_code removeError;
						std::filesystem::remove(entry.path(), removeError);
					}
				}
				// 書いている途中で止まっても、半端なファイルを読まないよう、別の名前で書いてから名前を変える。
				std::filesystem::path temporaryPath = cachePath;
				temporaryPath += ".tmp";
				{
					std::ofstream file(temporaryPath, std::ios::binary | std::ios::trunc);
					if (!file || !file.write(static_cast<const char*>(shaderBlob->GetBufferPointer()),
						static_cast<std::streamsize>(shaderBlob->GetBufferSize()))) {
						file.close();
						std::filesystem::remove(temporaryPath, error);
						return;
					}
				}
				std::filesystem::rename(temporaryPath, cachePath, error);
				if (error) {
					std::error_code removeError;
					std::filesystem::remove(temporaryPath, removeError);
				}
			}

			//----------------------------------------------------------------------------
			//! HLSLの1つの入口をコンパイルする。
			//! @detail 保存してあるコンパイル結果があれば、それを使う。無ければコンパイルして、結果を保存する。
			//! Debugのビルドでは、デバッグ情報を付け、最適化をしない。
			//! @param [in]  shaderPath   HLSLのファイルのパス
			//! @param [in]  entryPoint   入口の関数名
			//! @param [in]  target       コンパイルの種類（`vs_5_0` など）
			//! @param [out] shaderBlob   コンパイル結果
			//! @param [out] errorMessage 失敗した時の理由（コンパイラのエラー文を含む）
			//! @retval true  コンパイル結果を得られた
			//! @retval false 読めない・コンパイルできなかった
			//----------------------------------------------------------------------------
			bool CompileShader(
				const std::filesystem::path& shaderPath,
				const char* entryPoint,
				const char* target,
				Microsoft::WRL::ComPtr<ID3DBlob>& shaderBlob,
				std::string& errorMessage)
			{
				UINT compileFlags = D3DCOMPILE_ENABLE_STRICTNESS;
#if defined(_DEBUG)
				compileFlags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif
				// 保存してあるコンパイル結果があれば、それを使う。
				const std::filesystem::path cachePath = MakeShaderCachePath(shaderPath, entryPoint, target, compileFlags);
				if (!cachePath.empty() && LoadCachedShader(cachePath, shaderBlob)) {
					return true;
				}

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
					if (!cachePath.empty()) {
						SaveCachedShader(cachePath, shaderBlob.Get());
					}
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

		//----------------------------------------------------------------------------
		//! 同じHLSLから頂点・ピクセルShaderをコンパイルし、頂点形式もGPUへ登録する。
		//! @detail 失敗した時は、理由をm_lastErrorへ入れる（シェーダーは持たないまま）。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! シェーダーを手放し、パス・関数名・失敗の理由も空にする。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 頂点入力形式・頂点シェーダー・ピクセルシェーダーを現在の描画処理へ設定する。
		//! @detail 直前と同じシェーダー（Renderer::IsShaderBound）なら設定し直さない。
		//! 影の地図・深度の下描きの間は、ピクセルシェーダーを付けない。
		//----------------------------------------------------------------------------
		bool ShaderResource::Bind() const noexcept
		{
			// Input Assembler、Vertex Shader、Pixel Shaderの3段階を同じResourceへそろえる。
			ID3D11DeviceContext* context = Renderer::GetDeviceContext();
			if (!context || !IsLoaded()) {
				return false;
			}

			// 影の地図・深度の下描きへ描いている間は、距離（深度）だけが要るので、ピクセルシェーダーを付けない
			// （色は捨てられるのに、画素ごとの光の計算を走らせないため）。
			const bool depthOnly = Renderer::IsDepthOnlyPass();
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

		//----------------------------------------------------------------------------
		//! 読み込み済み（頂点・ピクセルシェーダーと入力レイアウトがそろっている）かを返す。
		//----------------------------------------------------------------------------
		bool ShaderResource::IsLoaded() const noexcept
		{
			return m_vertexShader && m_pixelShader && m_inputLayout;
		}
	} // namespace Resource
} // namespace Engine
