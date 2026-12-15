//! @file ResourcePath.cpp
//! @brief リソースのファイルパスを扱う関数の実装

#include "ResourcePath.h"

#include <algorithm>
#include <cwctype>
#include <system_error>

#include "../../Resource/Model/AssetBinaryFormat.h"

namespace Engine {
	namespace {
		//----------------------------------------------------------------------------
		//! 管理キーを作るため、ファイルパスを絶対パスへそろえる。
		//! @detail あればそのファイルの正規のパス。実行フォルダに無い相対パスは、PortfolioGame/ の下からも探す。
		//! 見つからなければ、絶対パスへ直しただけの物。
		//! @param [in] filePath ファイルパス
		//! @return そろえたパス。filePathが空なら空
		//----------------------------------------------------------------------------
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

	//----------------------------------------------------------------------------
	//! リソースを Manager で共有する時の、ファイルパスから作る管理キーを返す。
	//! @detail 同じファイルなら同じキーになるので、二重に読み込まない。
	//! 実行フォルダに無い相対パスは、リポジトリ直下から起動した時の PortfolioGame/ からも探す（各リソースの読み込みと同じ）。
	//! パスをそろえた後、小文字にする。
	//----------------------------------------------------------------------------
	std::wstring MakeResourceKey(const std::filesystem::path& filePath)
	{
		std::wstring key = ResolvePathForKey(filePath).wstring();
		std::transform(key.begin(), key.end(), key.begin(), [](wchar_t character) {
			return static_cast<wchar_t>(std::towlower(character));
		});
		return key;
	}

	//----------------------------------------------------------------------------
	//! 画像のファイルがあるかを返す。
	//! @detail 元の画像が無くても、圧縮画像があれば「ある」とする
	//! （配る時に、元の画像を入れなくても読めるように。読む時は TextureResource が、圧縮画像の方を読む）。
	//----------------------------------------------------------------------------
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

	//----------------------------------------------------------------------------
	//! 材質の画像を、モデルと同じフォルダの Textures/ → モデルと同じフォルダ の順に、同じファイル名で探す。
	//----------------------------------------------------------------------------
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

	//----------------------------------------------------------------------------
	//! 色の画像に添える画像（法線・ORM・発光）を、名前の規則で同じフォルダから探す。
	//! @detail 色の画像の名前が「X_BaseColor.png」「X_BaseColor_色.png」「X_Diffuse.png」の時、「`X_<kind>.png`」
	//! （kind は Normal・ORM・Emissive。拡張子は色の画像と同じ）。
	//----------------------------------------------------------------------------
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
