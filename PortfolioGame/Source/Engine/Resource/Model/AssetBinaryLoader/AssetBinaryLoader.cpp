#include "AssetBinaryLoader.h"

#include <system_error>

#include "../../../Utility/Debug/Debug.h"

namespace Engine {
	namespace Resource {
		namespace {
			std::filesystem::path AppendExtension(std::filesystem::path path, const char* extension)
			{
				path += extension;
				return path;
			}
		}

		bool OpenConvertedAsset(
			const std::filesystem::path& filePath,
			const char* extension,
			std::uint32_t magic,
			AssetBinary::BinaryReader& reader,
			std::filesystem::path& sourcePath,
			std::string& error)
		{
			// 実行フォルダに無い相対パスは、ソリューション直下から起動された場合の PortfolioGame/ からも探す。
			std::error_code fileError;
			std::filesystem::path candidate = filePath;
			if (!std::filesystem::exists(AppendExtension(candidate, extension), fileError) && filePath.is_relative()) {
				const std::filesystem::path projectRelativePath =
					std::filesystem::current_path(fileError) / "PortfolioGame" / filePath;
				if (std::filesystem::exists(AppendExtension(projectRelativePath, extension), fileError)) {
					candidate = projectRelativePath;
				}
			}

			const std::filesystem::path convertedPath = AppendExtension(candidate, extension);
			switch (reader.Open(convertedPath, magic)) {
			case AssetBinary::OpenResult::Ok:
				break;
			case AssetBinary::OpenResult::CannotOpen:
				if (!std::filesystem::exists(candidate, fileError) &&
					!std::filesystem::exists(convertedPath, fileError)) {
					error = "モデルファイルが見つかりません: " + filePath.string();
				}
				else {
					error = "変換後のファイルがありません（ソリューションをビルドするか、AssetConverter で変換してください）: " +
						convertedPath.string();
				}
				return false;
			case AssetBinary::OpenResult::VersionMismatch:
				error = "変換後のファイルの形式の版が違います（ソリューションをビルドして、変換し直してください）: " +
					convertedPath.string();
				return false;
			case AssetBinary::OpenResult::Broken:
			default:
				error = MakeBrokenAssetError(candidate, extension);
				return false;
			}
			sourcePath = candidate;

			// 元のファイルが残っている時だけ、変換した時の大きさ・日時と比べる（配った先には、元のファイルが無くてもよい）。
			AssetBinary::SourceStamp stamp;
			if (AssetBinary::GetSourceStamp(candidate, stamp)) {
				const AssetBinary::FileHeader& header = reader.GetHeader();
				if (!AssetBinary::IsSameSourceForLoading(stamp, header.SourceSize, header.SourceWriteTime)) {
					LogWarning("元のファイルが、変換した後で変わっています。古い内容を読みます（ソリューションをビルドして、変換し直してください）: " +
						candidate.string());
				}
			}
			return true;
		}

		std::string MakeBrokenAssetError(const std::filesystem::path& sourcePath, const char* extension)
		{
			return "変換後のファイルが壊れています（消してから、ソリューションをビルドして変換し直してください）: " +
				AppendExtension(sourcePath, extension).string();
		}
	} // namespace Resource
} // namespace Engine
