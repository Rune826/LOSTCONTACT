#include "TextureConvert.h"

#include <algorithm>
#include <cstdio>
#include <cwctype>
#include <fstream>
#include <iterator>
#include <system_error>

#define NOMINMAX
#include <Windows.h>
#include <d3d11.h>
#include <wrl/client.h>

#include "DirectXTex.h"

namespace AssetConverter {
	namespace {
		using namespace Engine::Resource::AssetBinary;
		using Microsoft::WRL::ComPtr;

		enum class TextureRole {
			Color,		// 色（sRGBの値）
			Normal,		// 法線
			Data		// 遮蔽・粗さ・金属など、値の画像
		};

		std::wstring ToLower(std::wstring text)
		{
			std::transform(text.begin(), text.end(), text.begin(), [](wchar_t character) {
				return static_cast<wchar_t>(std::towlower(character));
			});
			return text;
		}

		bool EndsWith(const std::wstring& text, const std::wstring& suffix)
		{
			return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
		}

		TextureRole GetRole(const std::filesystem::path& sourcePath)
		{
			const std::wstring stem = ToLower(sourcePath.stem().wstring());
			if (EndsWith(stem, L"_normal")) {
				return TextureRole::Normal;
			}
			if (EndsWith(stem, L"_orm")) {
				return TextureRole::Data;
			}
			return TextureRole::Color;
		}

		std::filesystem::path GetOutputPath(const std::filesystem::path& sourcePath)
		{
			std::filesystem::path outputPath = sourcePath;
			outputPath += CompressedTextureExtension;
			return outputPath;
		}

		std::string HResultText(const char* what, HRESULT result)
		{
			char buffer[96];
			std::snprintf(buffer, sizeof(buffer), "%s（HRESULT=0x%08X）", what, static_cast<unsigned int>(result));
			return buffer;
		}
	}

	TextureState CheckTexture(const std::filesystem::path& sourcePath, const SourceStamp& stamp)
	{
		CompressedTextureStamp written;
		if (!ReadCompressedTextureStamp(GetOutputPath(sourcePath), written)) {
			return TextureState::NeedsConvert;
		}
		if (written.Version > CompressedTextureVersion) {
			return TextureState::NewerFormat;
		}
		if (written.Version != CompressedTextureVersion || written.SourceSize != stamp.Size ||
			written.SourceWriteTime != stamp.WriteTime) {
			return TextureState::NeedsConvert;
		}
		return TextureState::UpToDate;
	}

	struct TextureCompressor::Impl {
		bool HasTriedDevice = false;
		ComPtr<ID3D11Device> Device;	// BC7をGPUで圧縮するためのデバイス（作れなければnullptr）

		ID3D11Device* GetDevice()
		{
			if (!HasTriedDevice) {
				HasTriedDevice = true;
				// DirectXTexのGPUの圧縮は、シェーダーモデル5（機能レベル11.0）を使う。
				const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
				if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels,
					static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION, Device.GetAddressOf(), nullptr, nullptr))) {
					Device.Reset();
				}
			}
			return Device.Get();
		}
	};

	TextureCompressor::TextureCompressor()
		: m_impl(std::make_unique<Impl>())
	{
	}

	TextureCompressor::~TextureCompressor() = default;

	bool TextureCompressor::IsUsingGpu() const noexcept
	{
		return m_impl->Device != nullptr;
	}

	TextureOutcome TextureCompressor::Convert(const std::filesystem::path& sourcePath, const SourceStamp& stamp)
	{
		using namespace DirectX;
		TextureOutcome outcome;
		const TextureRole role = GetRole(sourcePath);

		// 読む。sRGBの印は無視して、ファイルの値のまま読む（色の空間は、縮小する時と、ゲームが読む時に決める）。
		TexMetadata metadata;
		ScratchImage loaded;
		HRESULT result = LoadFromWICFile(sourcePath.c_str(), WIC_FLAGS_IGNORE_SRGB, &metadata, loaded);
		if (FAILED(result)) {
			outcome.Error = HResultText("画像を読めません", result);
			return outcome;
		}
		// BCの形式は、一番大きい段の幅と高さが4の倍数である必要がある。
		if (metadata.width % 4 != 0 || metadata.height % 4 != 0) {
			outcome.IsSkipped = true;
			outcome.Error = "幅と高さが4の倍数ではないので、圧縮しません（ゲームはPNGのまま読みます）。";
			return outcome;
		}
		// 縮小と圧縮は、1画素4バイト（R8G8B8A8_UNORM）でそろえて行う。
		ScratchImage rgba;
		const ScratchImage* source = &loaded;
		if (metadata.format != DXGI_FORMAT_R8G8B8A8_UNORM) {
			result = DirectX::Convert(*loaded.GetImage(0, 0, 0), DXGI_FORMAT_R8G8B8A8_UNORM, TEX_FILTER_DEFAULT,
				TEX_THRESHOLD_DEFAULT, rgba);
			if (FAILED(result)) {
				outcome.Error = HResultText("画素の形式をそろえられません", result);
				return outcome;
			}
			source = &rgba;
		}

		// 縮小画像を、1×1まで全部作る（箱フィルター）。色は、sRGBを解いて明るさの比で平均してから戻す
		// （値のまま平均すると、明るい所と暗い所の境が暗くなる）。法線・値の画像は、値のまま平均する。
		// 箱フィルターは、幅と高さが2のべきの時だけ使える。それ以外（2000×2000など）は、なめらかに補う縮め方にする。
		const bool isPowerOfTwo = (metadata.width & (metadata.width - 1)) == 0 && (metadata.height & (metadata.height - 1)) == 0;
		TEX_FILTER_FLAGS filter = (isPowerOfTwo ? TEX_FILTER_BOX : TEX_FILTER_LINEAR) | TEX_FILTER_FORCE_NON_WIC;
		if (role == TextureRole::Color) {
			filter |= TEX_FILTER_SRGB;
		}
		ScratchImage mipChain;
		result = GenerateMipMaps(*source->GetImage(0, 0, 0), filter, 0, mipChain);
		if (FAILED(result)) {
			outcome.Error = HResultText("縮小画像を作れません", result);
			return outcome;
		}

		// 圧縮する。法線はBC5（2つの値を、それぞれ細かく持てる）。それ以外はBC7（GPUを使えればGPU）。
		ScratchImage compressed;
		const char* formatName = nullptr;
		if (role == TextureRole::Normal) {
			formatName = "BC5";
			result = Compress(mipChain.GetImages(), mipChain.GetImageCount(), mipChain.GetMetadata(),
				DXGI_FORMAT_BC5_UNORM, TEX_COMPRESS_DEFAULT, TEX_THRESHOLD_DEFAULT, compressed);
		}
		else {
			formatName = "BC7";
			if (ID3D11Device* device = m_impl->GetDevice()) {
				result = Compress(device, mipChain.GetImages(), mipChain.GetImageCount(), mipChain.GetMetadata(),
					DXGI_FORMAT_BC7_UNORM, TEX_COMPRESS_DEFAULT, 1.0f, compressed);
			}
			else {
				result = Compress(mipChain.GetImages(), mipChain.GetImageCount(), mipChain.GetMetadata(),
					DXGI_FORMAT_BC7_UNORM, TEX_COMPRESS_BC7_QUICK, TEX_THRESHOLD_DEFAULT, compressed);
			}
		}
		if (FAILED(result)) {
			outcome.Error = HResultText("圧縮できません", result);
			return outcome;
		}

		// 書き出して、どの元の画像から作ったかの印を、ヘッダーの使わない欄へ入れる。
		// 途中で失敗した時に、印の無いDDSが残らないよう、印を入れ終えるまでは別の名前で書く。
		const std::filesystem::path outputPath = GetOutputPath(sourcePath);
		std::filesystem::path temporaryPath = outputPath;
		temporaryPath += L".tmp";
		result = SaveToDDSFile(compressed.GetImages(), compressed.GetImageCount(), compressed.GetMetadata(),
			DDS_FLAGS_NONE, temporaryPath.c_str());
		if (FAILED(result)) {
			outcome.Error = HResultText("DDSを書き出せません", result);
			return outcome;
		}
		CompressedTextureStamp written;
		written.Magic = CompressedTextureMagic;
		written.Version = CompressedTextureVersion;
		written.SourceSize = stamp.Size;
		written.SourceWriteTime = stamp.WriteTime;
		{
			std::fstream file(temporaryPath, std::ios::binary | std::ios::in | std::ios::out);
			file.seekp(static_cast<std::streamoff>(CompressedTextureStampOffset));
			if (!file || !file.write(reinterpret_cast<const char*>(&written), sizeof(written))) {
				file.close();
				std::error_code error;
				std::filesystem::remove(temporaryPath, error);
				outcome.Error = "DDSへ元の画像の印を書き込めません。";
				return outcome;
			}
		}
		std::error_code error;
		std::filesystem::rename(temporaryPath, outputPath, error);
		if (error) {
			std::filesystem::remove(temporaryPath, error);
			outcome.Error = "DDSを書き出せません（名前を変えられない）。";
			return outcome;
		}

		const TexMetadata& outputMetadata = compressed.GetMetadata();
		char description[96];
		std::snprintf(description, sizeof(description), "%s %zu×%zu・%zu 段",
			formatName, outputMetadata.width, outputMetadata.height, outputMetadata.mipLevels);
		outcome.Description = description;
		outcome.Succeeded = true;
		return outcome;
	}
} // namespace AssetConverter
