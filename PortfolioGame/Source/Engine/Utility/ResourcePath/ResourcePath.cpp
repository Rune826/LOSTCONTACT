#include "ResourcePath.h"

#include <algorithm>
#include <cwctype>
#include <system_error>

#include "../../Resource/Model/AssetBinaryFormat.h"

namespace Engine {
	namespace {
		std::filesystem::path ResolvePathForKey(const std::filesystem::path& filePath)
		{
			if (filePath.empty()) {
				return {};
			}

			std::error_code error;
			if (std::filesystem::exists(filePath, error)) {
				return std::filesystem::weakly_canonical(filePath, error);
			}

			if (filePath.is_relative()) {
				const std::filesystem::path projectRelativePath =
					std::filesystem::current_path(error) / "PortfolioGame" / filePath;
				if (std::filesystem::exists(projectRelativePath, error)) {
					return std::filesystem::weakly_canonical(projectRelativePath, error);
				}
			}

			// 存在しないパスも、取得・解放で同じキーになるよう絶対パスへそろえる。
			const std::filesystem::path absolute = std::filesystem::absolute(filePath, error);
			return error ? filePath.lexically_normal() : absolute.lexically_normal();
		}
	}

	std::wstring MakeResourceKey(const std::filesystem::path& filePath)
	{
		std::wstring key = ResolvePathForKey(filePath).wstring();
		std::transform(key.begin(), key.end(), key.begin(), [](wchar_t character) {
			return static_cast<wchar_t>(std::towlower(character));
		});
		return key;
	}

	bool ExistsAsTexture(const std::filesystem::path& filePath)
	{
		if (filePath.empty()) {
			return false;
		}
		std::error_code error;
		if (std::filesystem::exists(filePath, error)) {
			return true;
		}
		std::filesystem::path compressedPath = filePath;
		compressedPath += Resource::AssetBinary::CompressedTextureExtension;
		return std::filesystem::exists(compressedPath, error);
	}

	std::filesystem::path FindTextureFile(
		const std::filesystem::path& modelDirectory,
		std::string texturePath)
	{
		std::replace(texturePath.begin(), texturePath.end(), '\\', '/');
		const std::filesystem::path fileName = std::filesystem::path(texturePath).filename();
		if (fileName.empty()) {
			return {};
		}

		const std::filesystem::path inTextures = modelDirectory / "Textures" / fileName;
		if (ExistsAsTexture(inTextures)) {
			return inTextures;
		}
		const std::filesystem::path beside = modelDirectory / fileName;
		if (ExistsAsTexture(beside)) {
			return beside;
		}
		return {};
	}

	std::filesystem::path FindCompanionTexture(
		const std::filesystem::path& colorTextureFile,
		const wchar_t* kind)
	{
		const std::wstring stem = colorTextureFile.stem().wstring();
		// 後ろから探す（名前の途中に同じ語があっても、規則の位置を使う）。「_BaseColor」の後ろの「_色」は捨てる。
		std::size_t position = stem.rfind(L"_BaseColor");
		if (position == std::wstring::npos) {
			position = stem.rfind(L"_Diffuse");
		}
		if (position == std::wstring::npos || position == 0) {
			return {};
		}
		const std::filesystem::path candidate =
			colorTextureFile.parent_path() / (stem.substr(0, position) + L"_" + kind + colorTextureFile.extension().wstring());
		return ExistsAsTexture(candidate) ? candidate : std::filesystem::path{};
	}
} // namespace Engine
