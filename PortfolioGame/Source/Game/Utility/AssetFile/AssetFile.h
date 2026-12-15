//! @file AssetFile.h
//! @brief Assets以下のテキストファイルを探す・読む・書く関数と、JSONを差分で読みやすい形の文字列にする関数
//! @detail Assets以下のテキストファイル（マップ・調整値のJSON）の読み書き。

#pragma once

#include <filesystem>
#include <string>

#include "../../../Engine/Reflection/JsonPropertyVisitor/JsonPropertyVisitor.h"

namespace Game {
	namespace Utility {
		namespace AssetFile {
			//  相対パスのファイルを探し、見つかった所のパスを返す。
			//! @param [in] relativePath 探すファイルの相対パス（`Assets/...`）
			//! @return 見つかったファイルのパス。実行フォルダにあればrelativePathのまま、リポジトリ直下からならPortfolioGame/を付けた物。見つからなければ空
			std::filesystem::path Resolve(const std::filesystem::path& relativePath);
			//  ファイルを読む。先頭のBOMは読み飛ばす。
			//! @param [in]  relativePath 読むファイルの相対パス（`Assets/...`）
			//! @param [out] text         読んだ中身（先頭のBOMを除いた物）
			//! @retval true  読めた
			//! @retval false 見つからない・開けない
			bool ReadText(const std::filesystem::path& relativePath, std::string& text);
			//  ファイルへ書く。
			//! @param [in]  relativePath 書くファイルの相対パス（`Assets/...`）
			//! @param [in]  text         書く中身
			//! @param [out] locations    書けた先のフォルダ。何か所かある時は「 / 」区切り
			//! @param [out] error        失敗の理由。失敗が無ければ空
			//! @retval true  どの書く先にも書けた
			//! @retval false 書けなかった所がある
			bool WriteText(const std::filesystem::path& relativePath, const std::string& text, std::string& locations, std::string& error);

			//  JSONファイルの中身の文字列を作る。
			//! @param [in] header  最上位に1行ずつ書くキーと値（"version" など）
			//! @param [in] bodyKey headerの後に書く本体のキー
			//! @param [in] body    本体。要素は、幅に収まれば1行で書く
			//! @return JSONファイルの中身（最後に改行が付く）
			std::string DumpJson(const Engine::Reflection::Json& header, const char* bodyKey, const Engine::Reflection::Json& body);
		} // namespace AssetFile
	} // namespace Utility
} // namespace Game
