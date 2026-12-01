#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "../AssetBinaryFormat.h"

// 変換ツール（Tools/AssetConverter）が作ったファイルを、ゲームが開く時の共通の手順。
// モデル・骨で動かすモデル・モーションの読み込みが使う。
namespace Engine {
	namespace Resource {
		// filePath（FBX・OBJなど、元のファイルのパス）に extension を足した「変換後のファイル」を丸ごと読み、ヘッダーを確かめる。
		// ・実行フォルダに無い相対パスは、リポジトリ直下から起動した時の PortfolioGame/ からも探す。
		// ・成功したら、sourcePathへ元のファイルのパス（見つけた方）を入れる。readerは、ヘッダーの次から読める状態になる。
		// ・失敗したら、errorへ理由（どう直すか）を入れてfalseを返す。
		// ・元のファイルが残っていて、変換した時から変わっていれば警告を出す（読み込みは続ける）。
		//   素材だけを差し替えて、ビルド（変換）をし忘れた時に気づけるようにするため。
		bool OpenConvertedAsset(
			const std::filesystem::path& filePath,
			const char* extension,
			std::uint32_t magic,
			AssetBinary::BinaryReader& reader,
			std::filesystem::path& sourcePath,
			std::string& error);

		// 変換後のファイルの中身が、途中で足りなくなった時のエラー文。
		std::string MakeBrokenAssetError(const std::filesystem::path& sourcePath, const char* extension);
	} // namespace Resource
} // namespace Engine
