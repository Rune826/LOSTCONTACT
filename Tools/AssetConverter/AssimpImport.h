#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "Engine/Resource/Model/AssetBinaryFormat.h"

// 元のモデルファイル（FBX・OBJ）をAssimpで読み、ゲームが読む自前形式（→ AssetBinaryFormat.h）へ書き出す。
// Assimpを使うのは、この変換ツールだけ（ゲームはAssimpをリンクしない）。
namespace AssetConverter {
	struct ConvertOutcome {
		bool Succeeded = false;
		// 書き出した種類の拡張子（.pgmdl・.pgskn・.pganm）。
		std::vector<std::string> WrittenExtensions;
		// 失敗した時の理由。
		std::string Error;
		// 変換はできたが、知らせておく事（使わなかったデータなど）。
		std::vector<std::string> Warnings;
	};

	// sourcePath の中身に合わせて、同じフォルダへ「元の名前 + 拡張子」で書き出す。
	//   メッシュがある         → 静的モデル（.pgmdl）
	//   メッシュに骨がある     → 骨で動かすモデル（.pgskn）も
	//   アニメーションがある   → モーション（.pganm）も
	// 今回書き出さなかった種類の古いファイルは消す。
	ConvertOutcome ConvertSource(
		const std::filesystem::path& sourcePath,
		const Engine::Resource::AssetBinary::SourceStamp& stamp);
} // namespace AssetConverter
