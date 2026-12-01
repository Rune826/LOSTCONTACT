#pragma once

#include <filesystem>
#include <string>

#include "../../../Engine/Reflection/JsonPropertyVisitor/JsonPropertyVisitor.h"

namespace Game {
	namespace Utility {
		// Assets以下のテキストファイル（マップ・調整値のJSON）の読み書き。
		namespace AssetFile {
			// 相対パス（"Assets/..."）のファイルを、実行フォルダと、リポジトリ直下から起動した時の PortfolioGame/ の両方から探す
			// （他のリソースと同じ）。見つからなければ空。
			std::filesystem::path Resolve(const std::filesystem::path& relativePath);
			// ファイルを読む。先頭のBOMは読み飛ばす。読めなければfalse。
			bool ReadText(const std::filesystem::path& relativePath, std::string& text);
			// ファイルへ書く。今読んでいる所（無ければ実行フォルダ）と、Debugビルドでは次のビルドのコピーで消えないよう
			// ソース側のプロジェクトフォルダにも書く。書いた先のフォルダは locations へ「 / 」区切りで、失敗の理由は error へ入れる。
			bool WriteText(const std::filesystem::path& relativePath, const std::string& text, std::string& locations, std::string& error);

			// JSONファイルの中身の文字列。最上位は必ず改行し、headerの各キー（"version" など）を1行ずつ、続けてbodyKeyの本体を書く。
			// 本体の要素は、幅200に収まれば1行で書く（置いてある物1体が1行になり、差分で読みやすい）。
			std::string DumpJson(const Engine::Reflection::Json& header, const char* bodyKey, const Engine::Reflection::Json& body);
		} // namespace AssetFile
	} // namespace Utility
} // namespace Game
