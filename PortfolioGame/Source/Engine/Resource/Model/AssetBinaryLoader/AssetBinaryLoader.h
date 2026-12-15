//! @file AssetBinaryLoader.h
//! @brief 変換ツール（Tools/AssetConverter）が作ったファイルを、ゲームが開く時の共通の手順
//! @detail モデル・骨で動かすモデル・モーションの読み込みが使う。

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "../AssetBinaryFormat.h"

namespace Engine {
	namespace Resource {
		//  元のファイルのパスにextensionを足した「変換後のファイル」を丸ごと読み、ヘッダーを確かめる。
		//! @param [in]     filePath   元のファイル（FBX・OBJなど）のパス
		//! @param [in]     extension  足す拡張子（AssetBinary::StaticModelExtensionなど）
		//! @param [in]     magic      求めるファイルの種類（AssetBinary::StaticModelMagicなど）
		//! @param [in,out] reader     読む物。成功したら、ヘッダーの次から読める状態になる
		//! @param [out]    sourcePath 成功したら、元のファイルのパス（見つけた方）
		//! @param [out]    error      失敗したら、理由（どう直すか）
		//! @retval true  開けた
		//! @retval false 開けなかった。errorへ理由を入れてある
		bool OpenConvertedAsset(
			const std::filesystem::path& filePath,
			const char* extension,
			std::uint32_t magic,
			AssetBinary::BinaryReader& reader,
			std::filesystem::path& sourcePath,
			std::string& error);

		//  変換後のファイルの中身が、途中で足りなくなった時のエラー文を作る。
		//! @param [in] sourcePath 元のファイルのパス
		//! @param [in] extension  変換後のファイルの拡張子
		//! @return エラー文（変換後のファイルのパスと、直し方を含む）
		std::string MakeBrokenAssetError(const std::filesystem::path& sourcePath, const char* extension);
	} // namespace Resource
} // namespace Engine
