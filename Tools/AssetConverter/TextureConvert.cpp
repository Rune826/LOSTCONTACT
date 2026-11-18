#include "TextureConvert.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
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

		// ORMの画像と組になる法線の画像（名前の終わりの _ORM を _Normal に替えた物）。無ければ空。
		std::filesystem::path FindNormalForOrm(const std::filesystem::path& sourcePath)
		{
			if (GetRole(sourcePath) != TextureRole::Data) {
				return {};
			}
			const std::wstring stem = sourcePath.stem().wstring();
			std::filesystem::path normalPath = sourcePath;
			normalPath.replace_filename(stem.substr(0, stem.size() - 4) + L"_Normal" + sourcePath.extension().wstring());
			std::error_code error;
			return std::filesystem::exists(normalPath, error) ? normalPath : std::filesystem::path();
		}

		// 組になる法線の画像の大きさと更新日時（無ければ0）。
		SourceStamp GetCompanionStamp(const std::filesystem::path& sourcePath)
		{
			SourceStamp companion;
			const std::filesystem::path normalPath = FindNormalForOrm(sourcePath);
			if (!normalPath.empty() && !GetSourceStamp(normalPath, companion)) {
				companion = SourceStamp();
			}
			return companion;
		}

		// 遠くの光のちらつきを抑える（Toksvig の方法）。
		// 法線の画像を縮めると、細かな凹凸の向きが平均されて、平らな面になる。すると遠くでは、本当は凹凸で散っていた光が、
		// 鏡のように鋭い光として残り、画素ごとに点いたり消えたりする。平均した法線は、向きがばらついていたほど短くなるので、
		// その短さから向きのばらつき（分散）を出し、同じ段のORMの粗さへ足す：
		//   L = 平均した法線の長さ、分散 = (1 − L) ÷ L、α = 粗さ²（シェーダーのGGXと同じ）、α'² = α² + 分散、粗さ' = √α'
		// 一番大きい段は変えない（縮めていないので、法線は長さ1）。法線は先に1つずつ長さ1へ直してから縮める
		// （8ビットの丸めで長さが1からずれた分を、ばらつきと見なさないため）。
		HRESULT AdjustRoughnessByNormal(const std::filesystem::path& normalPath, DirectX::ScratchImage& ormMipChain,
			std::string& note)
		{
			using namespace DirectX;
			const TexMetadata& ormMetadata = ormMipChain.GetMetadata();
			TexMetadata normalMetadata;
			ScratchImage loaded;
			HRESULT result = LoadFromWICFile(normalPath.c_str(), WIC_FLAGS_IGNORE_SRGB, &normalMetadata, loaded);
			if (FAILED(result)) {
				return result;
			}
			if (normalMetadata.width != ormMetadata.width || normalMetadata.height != ormMetadata.height) {
				note = "法線の画像と大きさが違うので、粗さは変えていない";
				return S_OK;
			}
			ScratchImage normals;
			result = DirectX::Convert(*loaded.GetImage(0, 0, 0), DXGI_FORMAT_R32G32B32A32_FLOAT, TEX_FILTER_DEFAULT,
				TEX_THRESHOLD_DEFAULT, normals);
			if (FAILED(result)) {
				return result;
			}
			{
				const Image& image = *normals.GetImage(0, 0, 0);
				for (std::size_t y = 0; y < image.height; ++y) {
					float* row = reinterpret_cast<float*>(image.pixels + y * image.rowPitch);
					for (std::size_t x = 0; x < image.width; ++x) {
						float* pixel = row + x * 4;
						const float nx = pixel[0] * 2.0f - 1.0f;
						const float ny = pixel[1] * 2.0f - 1.0f;
						const float nz = pixel[2] * 2.0f - 1.0f;
						const float length = std::sqrt(nx * nx + ny * ny + nz * nz);
						const float scale = length > 1.0e-6f ? 1.0f / length : 0.0f;
						pixel[0] = nx * scale * 0.5f + 0.5f;
						pixel[1] = ny * scale * 0.5f + 0.5f;
						pixel[2] = nz * scale * 0.5f + 0.5f;
					}
				}
			}
			ScratchImage normalMips;
			result = GenerateMipMaps(*normals.GetImage(0, 0, 0), TEX_FILTER_BOX | TEX_FILTER_FORCE_NON_WIC,
				ormMetadata.mipLevels, normalMips);
			if (FAILED(result)) {
				return result;
			}
			for (std::size_t level = 1; level < ormMetadata.mipLevels; ++level) {
				const Image& orm = *ormMipChain.GetImage(level, 0, 0);
				const Image& normal = *normalMips.GetImage(level, 0, 0);
				for (std::size_t y = 0; y < orm.height; ++y) {
					std::uint8_t* ormRow = orm.pixels + y * orm.rowPitch;
					const float* normalRow = reinterpret_cast<const float*>(normal.pixels + y * normal.rowPitch);
					for (std::size_t x = 0; x < orm.width; ++x) {
						const float* n = normalRow + x * 4;
						const float nx = n[0] * 2.0f - 1.0f;
						const float ny = n[1] * 2.0f - 1.0f;
						const float nz = n[2] * 2.0f - 1.0f;
						const float length = (std::clamp)(std::sqrt(nx * nx + ny * ny + nz * nz), 1.0e-4f, 1.0f);
						const float variance = (1.0f - length) / length;
						std::uint8_t& green = ormRow[x * 4 + 1];
						const float roughness = green / 255.0f;
						const float alpha = roughness * roughness;
						const float adjustedAlpha = (std::min)(std::sqrt(alpha * alpha + variance), 1.0f);
						green = static_cast<std::uint8_t>(std::lround(std::sqrt(adjustedAlpha) * 255.0f));
					}
				}
			}
			note = "粗さを法線のばらつきに合わせた";
			return S_OK;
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
		const SourceStamp companion = GetCompanionStamp(sourcePath);
		if (written.Version != CompressedTextureVersion || written.SourceSize != stamp.Size ||
			written.SourceWriteTime != stamp.WriteTime || written.CompanionSize != companion.Size ||
			written.CompanionWriteTime != companion.WriteTime) {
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

		// ORMは、組になる法線の画像があれば、縮小画像の粗さを法線のばらつきに合わせて上げる（遠くの光のちらつきを抑える）。
		std::string note;
		const std::filesystem::path normalPath = FindNormalForOrm(sourcePath);
		if (!normalPath.empty()) {
			if (!isPowerOfTwo) {
				note = "大きさが2のべきでないので、粗さは変えていない";
			}
			else {
				result = AdjustRoughnessByNormal(normalPath, mipChain, note);
				if (FAILED(result)) {
					outcome.Error = HResultText("組になる法線の画像から、粗さを合わせられません", result);
					return outcome;
				}
			}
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
		const SourceStamp companion = GetCompanionStamp(sourcePath);
		written.CompanionSize = companion.Size;
		written.CompanionWriteTime = companion.WriteTime;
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
		if (!note.empty()) {
			outcome.Description += "（" + note + "）";
		}
		outcome.Succeeded = true;
		return outcome;
	}
} // namespace AssetConverter
