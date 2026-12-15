//! @file TextureResource.cpp
//! @brief TextureResourceの実装

#include "TextureResource.h"

#include <algorithm>
#include <cwctype>
#include <sstream>

#include <DDSTextureLoader.h>
#include <WICTextureLoader.h>

#include "../../Renderer/Renderer.h"
#include "../../Utility/Debug/Debug.h"
#include "../Model/AssetBinaryFormat.h"

namespace Engine {
	namespace Resource {
		namespace {
			//----------------------------------------------------------------------------
			//! 変換ツールが作った圧縮画像の名前（元の画像の名前 + .dds）を作る。
			//! @param [in] filePath 元の画像のパス
			//! @return 圧縮画像のパス
			//----------------------------------------------------------------------------
			std::filesystem::path GetCompressedPath(const std::filesystem::path& filePath)
			{
				std::filesystem::path compressedPath = filePath;
				compressedPath += AssetBinary::CompressedTextureExtension;
				return compressedPath;
			}

			//----------------------------------------------------------------------------
			//! 元の画像か、その圧縮画像があるかを調べる。
			//! @detail 配る時に、元の画像を入れなくても読めるように、圧縮画像だけでもよい。
			//! @param [in] filePath 元の画像のパス
			//! @retval true  元の画像か、圧縮画像がある
			//! @retval false どちらも無い
			//----------------------------------------------------------------------------
			bool ExistsWithCompressed(const std::filesystem::path& filePath)
			{
				std::error_code error;
				return std::filesystem::exists(filePath, error) || std::filesystem::exists(GetCompressedPath(filePath), error);
			}

			//----------------------------------------------------------------------------
			//! 実行フォルダとプロジェクトフォルダの両方から画像を探す。
			//! @param [in] filePath 探す画像のパス
			//! @return 見つけた画像のパス（正規化した物。圧縮画像だけがある時も、元の画像の名前）。見つからなければ空
			//----------------------------------------------------------------------------
			std::filesystem::path ResolveTexturePath(const std::filesystem::path& filePath)
			{
				if (filePath.empty()) {
					return {};
				}

				std::error_code error;
				if (ExistsWithCompressed(filePath)) {
					return std::filesystem::weakly_canonical(filePath, error);
				}

				if (filePath.is_relative()) {
					const std::filesystem::path projectRelativePath =
						std::filesystem::current_path() / "PortfolioGame" / filePath;
					if (ExistsWithCompressed(projectRelativePath)) {
						return std::filesystem::weakly_canonical(projectRelativePath, error);
					}
				}

				return {};
			}

			//----------------------------------------------------------------------------
			//! 隣の圧縮画像を、元の画像の代わりに読んでよいかを調べる。
			//! @detail 今の版で、今の元の画像から作った物だけ（元の画像が無ければ、版だけを見る）。
			//! 元の画像が変換の後で変わっていたら、元の画像を読む（警告を出す）。
			//! @param [in] filePath       元の画像のパス
			//! @param [in] compressedPath 圧縮画像のパス
			//! @retval true  圧縮画像を読んでよい
			//! @retval false 圧縮画像が無い・版が違う・元の画像が変わっている
			//----------------------------------------------------------------------------
			bool CanUseCompressed(const std::filesystem::path& filePath, const std::filesystem::path& compressedPath)
			{
				AssetBinary::CompressedTextureStamp written;
				if (!AssetBinary::ReadCompressedTextureStamp(compressedPath, written) ||
					written.Version != AssetBinary::CompressedTextureVersion) {
					return false;
				}
				AssetBinary::SourceStamp source;
				if (!AssetBinary::GetSourceStamp(filePath, source)) {
					return true;
				}
				if (!AssetBinary::IsSameSourceForLoading(source, written.SourceSize, written.SourceWriteTime)) {
					LogWarning("元の画像が、圧縮した後で変わっています。元の画像を読みます（ソリューションをビルドして、圧縮し直してください）: " +
						filePath.string());
					return false;
				}
				return true;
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

			//----------------------------------------------------------------------------
			//! 文字列を小文字にする（拡張子を比べるのに使う）。
			//! @param [in] value 元の文字列
			//! @return 小文字にした文字列
			//----------------------------------------------------------------------------
			std::wstring ToLower(std::wstring value)
			{
				std::transform(
					value.begin(),
					value.end(),
					value.begin(),
					[](wchar_t character) {
						return static_cast<wchar_t>(std::towlower(character));
					});
				return value;
			}

		}

		//----------------------------------------------------------------------------
		//! PNG・JPG・BMP・TIFF・DDSなどの2D画像をGPUへ読み込む。
		//! @detail 2Dテクスチャでない画像は失敗にする。失敗した時は、理由をm_lastErrorへ入れる。
		//----------------------------------------------------------------------------
		bool TextureResource::Load(const std::filesystem::path& filePath, TextureColorSpace colorSpace)
		{
			// 再読み込み時に前回のGPU Viewやサイズを残さないよう、最初に状態を空にする。
			Unload();

			ID3D11Device* device = Renderer::GetDevice();
			ID3D11DeviceContext* context = Renderer::GetDeviceContext();
			if (!device || !context) {
				m_lastError = "Rendererの初期化前にテクスチャを読み込もうとしました。";
				return false;
			}

			m_filePath = ResolveTexturePath(filePath);
			if (m_filePath.empty()) {
				m_lastError = "テクスチャファイルが見つかりません: " + filePath.string();
				return false;
			}

			Microsoft::WRL::ComPtr<ID3D11Resource> texture;
			Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shaderResourceView;

			// DDSは専用Loader、それ以外の一般画像はWindows Imaging Componentで読み込む。
			// 色の画像（画面で見た通りのsRGBの値）は、sRGBの形式で作る。シェーダーが読む時に、GPUがリニアの値へ直す。
			// 値の画像（法線・ORM）は、ファイルに印があってもsRGBにしない（読んだ値をそのまま使う）。
			const bool isSrgb = colorSpace == TextureColorSpace::Srgb;
			// PNGなどは、変換ツールが隣に作った圧縮画像（縮小画像付き。→ AssetBinaryFormat.h）があれば、そちらを読む。
			// 展開も縮小画像作りも要らず、GPUのメモリと読む量も約1/4になる。色の画像は、sRGBの形式にして作る（forceSRGB）。
			// 圧縮画像が無い・古い・読めない時は、今まで通り元の画像を読み、縮小画像を読み込み時に作る（contextを渡すと作られる）。
			const std::wstring extension = ToLower(m_filePath.extension().wstring());
			HRESULT result = E_FAIL;
			const std::filesystem::path compressedPath = GetCompressedPath(m_filePath);
			const bool useCompressed = extension != L".dds" && CanUseCompressed(m_filePath, compressedPath);
			if (extension == L".dds" || useCompressed) {
				result = DirectX::CreateDDSTextureFromFileEx(
					device,
					context,
					useCompressed ? compressedPath.c_str() : m_filePath.c_str(),
					0,
					D3D11_USAGE_DEFAULT,
					D3D11_BIND_SHADER_RESOURCE,
					0,
					0,
					isSrgb,
					texture.GetAddressOf(),
					shaderResourceView.GetAddressOf());
				if (FAILED(result) && useCompressed) {
					LogWarning(CreateHResultMessage("圧縮した画像の読み込み", result) + "。元の画像を読みます: " +
						compressedPath.string());
					texture.Reset();
					shaderResourceView.Reset();
				}
			}
			if (extension != L".dds" && (!useCompressed || FAILED(result))) {
				result = DirectX::CreateWICTextureFromFileEx(
					device,
					context,
					m_filePath.c_str(),
					0,
					D3D11_USAGE_DEFAULT,
					D3D11_BIND_SHADER_RESOURCE,
					0,
					0,
					isSrgb ? DirectX::WIC_LOADER_FORCE_SRGB : DirectX::WIC_LOADER_IGNORE_SRGB,
					texture.GetAddressOf(),
					shaderResourceView.GetAddressOf());
			}

			if (FAILED(result) || !texture || !shaderResourceView) {
				m_lastError = CreateHResultMessage("テクスチャの読み込み", result);
				return false;
			}

			// 今回の描画機構は2Dテクスチャを対象とするため、幅と高さもここで取得する。
			Microsoft::WRL::ComPtr<ID3D11Texture2D> texture2D;
			result = texture.As(&texture2D);
			if (FAILED(result) || !texture2D) {
				m_lastError = "読み込んだ画像は2Dテクスチャではありません。";
				return false;
			}

			D3D11_TEXTURE2D_DESC description{};
			texture2D->GetDesc(&description);

			m_texture = std::move(texture);
			m_shaderResourceView = std::move(shaderResourceView);
			m_width = description.Width;
			m_height = description.Height;
			m_lastError.clear();
			return true;
		}

		//----------------------------------------------------------------------------
		//! テクスチャを手放し、パス・失敗の理由・大きさも空にする。
		//----------------------------------------------------------------------------
		void TextureResource::Unload() noexcept
		{
			m_shaderResourceView.Reset();
			m_texture.Reset();
			m_filePath.clear();
			m_lastError.clear();
			m_width = 0;
			m_height = 0;
		}

		//----------------------------------------------------------------------------
		//! 指定したピクセルシェーダーのtスロットへテクスチャ参照Viewを設定する。
		//----------------------------------------------------------------------------
		bool TextureResource::Bind(uint32_t slot) const noexcept
		{
			ID3D11DeviceContext* context = Renderer::GetDeviceContext();
			if (!context || !IsLoaded()) {
				return false;
			}

			// Texture本体ではなく、Shaderから参照できるViewを指定したtスロットへ設定する。
			ID3D11ShaderResourceView* shaderResourceView = m_shaderResourceView.Get();
			// 材質の画像のスロット（t0・t3〜t5）は、直前と同じ画像なら設定し直さない（同じ画像の物が続くことが多い）。
			if (Renderer::IsTextureBound(slot, shaderResourceView)) {
				return true;
			}
			Renderer::SetBoundTexture(slot, shaderResourceView);
			context->PSSetShaderResources(slot, 1, &shaderResourceView);
			return true;
		}

		//----------------------------------------------------------------------------
		//! 指定したピクセルシェーダーのtスロットを空にする。
		//! @detail 既に空なら設定し直さない。
		//----------------------------------------------------------------------------
		void TextureResource::Unbind(uint32_t slot) noexcept
		{
			ID3D11DeviceContext* context = Renderer::GetDeviceContext();
			if (!context) {
				return;
			}

			// nullptrで上書きし、次の描画が前のTextureを意図せず参照するのを防ぐ。
			ID3D11ShaderResourceView* emptyResource = nullptr;
			if (Renderer::IsTextureBound(slot, nullptr)) {
				return;
			}
			Renderer::SetBoundTexture(slot, nullptr);
			context->PSSetShaderResources(slot, 1, &emptyResource);
		}
	} // namespace Resource
} // namespace Engine
