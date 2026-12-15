//! @file AssetFile.cpp
//! @brief Assets以下のテキストファイルの読み書きとJSONの書き出しの実装

#include "AssetFile.h"

#include <Windows.h>

#include <array>
#include <fstream>
#include <sstream>
#include <system_error>
#include <vector>

namespace Game {
	namespace Utility {
		namespace AssetFile {
			namespace {
				using Engine::Reflection::Json;

				//! この幅に収まる配列・オブジェクトは1行で書く。
				constexpr std::size_t InlineWidth = 200;

				//----------------------------------------------------------------------------
				//! パスを、区切りを「/」にしたUTF-8の文字列にする（ログ・画面に出す用）。
				//! @param [in] path 文字列にするパス
				//! @return UTF-8の文字列
				//----------------------------------------------------------------------------
				std::string ToUtf8(const std::filesystem::path& path)
				{
					const std::u8string text = path.generic_u8string();
					return std::string(text.begin(), text.end());
				}

				//----------------------------------------------------------------------------
				//! relativePathを探し、見つかった所の基準のフォルダを返す。
				//! @detail 実行フォルダと、リポジトリ直下から起動した時のPortfolioGame/の順に探す。
				//! @param [in]  relativePath 探すファイルの相対パス
				//! @param [out] root         基準のフォルダ。実行フォルダなら空、リポジトリ直下からならPortfolioGame/
				//! @retval true  見つかった
				//! @retval false どちらにも無い
				//----------------------------------------------------------------------------
				bool FindRoot(const std::filesystem::path& relativePath, std::filesystem::path& root)
				{
					std::error_code error;
					if (std::filesystem::exists(relativePath, error)) {
						root.clear();
						return true;
					}
					const std::filesystem::path projectRoot = std::filesystem::current_path(error) / "PortfolioGame";
					if (std::filesystem::exists(projectRoot / relativePath, error)) {
						root = projectRoot;
						return true;
					}
					return false;
				}

#ifdef _DEBUG
				//----------------------------------------------------------------------------
				//! 実行ファイルから親フォルダをたどり、PortfolioGame.vcxprojのあるソース側のプロジェクトフォルダを探す（Debugだけ）。
				//! @detail ビルド後のコピーで実行フォルダのAssetsは上書きされるので、保存はソース側にも書く。
				//! @return ソース側のプロジェクトフォルダ。見つからなければ空
				//----------------------------------------------------------------------------
				std::filesystem::path FindSourceProjectDirectory()
				{
					std::array<wchar_t, 1024> buffer{};
					const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
					if (length == 0 || length >= buffer.size()) {
						return {};
					}
					std::error_code error;
					std::filesystem::path directory = std::filesystem::path(buffer.data()).parent_path();
					for (int depth = 0; depth < 6 && !directory.empty(); ++depth) {
						const std::filesystem::path candidate = directory / "PortfolioGame";
						if (std::filesystem::exists(candidate / "PortfolioGame.vcxproj", error)) {
							return candidate;
						}
						if (std::filesystem::exists(directory / "PortfolioGame.vcxproj", error)) {
							return directory;
						}
						const std::filesystem::path parent = directory.parent_path();
						if (parent == directory) {
							break;
						}
						directory = parent;
					}
					return {};
				}
#endif

				//----------------------------------------------------------------------------
				//! pathへtextを書く。無いフォルダは作る。
				//! @detail 名前の後ろに .tmp を付けた別名へ書いてから置き換えるので、途中で失敗しても元のファイルは壊れない。
				//! @param [in] path 書く先のパス
				//! @param [in] text 書く中身
				//! @retval true  書けた
				//! @retval false 開けない・書けない・置き換えられない
				//----------------------------------------------------------------------------
				bool WriteFile(const std::filesystem::path& path, const std::string& text)
				{
					std::error_code error;
					if (path.has_parent_path()) {
						std::filesystem::create_directories(path.parent_path(), error);
					}
					// 途中で失敗しても元のファイルを壊さないよう、別名へ書いてから置き換える。
					std::filesystem::path temporary = path;
					temporary += ".tmp";
					{
						std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
						if (!file) {
							return false;
						}
						file.write(text.data(), static_cast<std::streamsize>(text.size()));
						// 閉じる時の書き出しの失敗（ディスクが満杯など）も見て、欠けたファイルで本体を置き換えない。
						file.close();
						if (file.fail()) {
							std::filesystem::remove(temporary, error);
							return false;
						}
					}
					std::filesystem::rename(temporary, path, error);
					if (error) {
						std::filesystem::remove(temporary, error);
						return false;
					}
					return true;
				}

				//----------------------------------------------------------------------------
				//! valueを1行で書いた形の文字列にする。キーと値、要素の間に空白を入れる。
				//! @param [in] value 書く値
				//! @return 1行の文字列
				//----------------------------------------------------------------------------
				std::string DumpInline(const Json& value)
				{
					if (value.is_object()) {
						if (value.empty()) {
							return "{}";
						}
						std::string text = "{ ";
						bool isFirst = true;
						for (auto item = value.begin(); item != value.end(); ++item) {
							if (!isFirst) {
								text += ", ";
							}
							isFirst = false;
							text += Json(item.key()).dump() + ": " + DumpInline(item.value());
						}
						return text + " }";
					}
					if (value.is_array()) {
						std::string text = "[";
						bool isFirst = true;
						for (const Json& element : value) {
							if (!isFirst) {
								text += ", ";
							}
							isFirst = false;
							text += DumpInline(element);
						}
						return text + "]";
					}
					return value.dump();
				}

				//----------------------------------------------------------------------------
				//! 幅に収まる物は1行、収まらない物は子を1つずつ改行して書く。
				//! @param [in] value 書く値
				//! @param [in] depth 字下げの深さ（タブの数）。幅には字下げの分も数える
				//! @return 書いた文字列
				//----------------------------------------------------------------------------
				std::string DumpPretty(const Json& value, int depth)
				{
					const std::string inlineText = DumpInline(value);
					if (!value.is_structured() || value.empty() ||
						inlineText.size() + static_cast<std::size_t>(depth) <= InlineWidth) {
						return inlineText;
					}
					const std::string indent(static_cast<std::size_t>(depth) + 1, '\t');
					const std::string closingIndent(static_cast<std::size_t>(depth), '\t');
					std::string text = value.is_object() ? "{\n" : "[\n";
					bool isFirst = true;
					if (value.is_object()) {
						for (auto item = value.begin(); item != value.end(); ++item) {
							if (!isFirst) {
								text += ",\n";
							}
							isFirst = false;
							text += indent + Json(item.key()).dump() + ": " + DumpPretty(item.value(), depth + 1);
						}
					}
					else {
						for (const Json& element : value) {
							if (!isFirst) {
								text += ",\n";
							}
							isFirst = false;
							text += indent + DumpPretty(element, depth + 1);
						}
					}
					return text + "\n" + closingIndent + (value.is_object() ? "}" : "]");
				}
			}

			//----------------------------------------------------------------------------
			//! 相対パスのファイルを探し、見つかった所のパスを返す。
			//! @detail 実行フォルダと、リポジトリ直下から起動した時のPortfolioGame/の両方から探す（他のリソースと同じ）。
			//----------------------------------------------------------------------------
			std::filesystem::path Resolve(const std::filesystem::path& relativePath)
			{
				std::filesystem::path root;
				if (!FindRoot(relativePath, root)) {
					return {};
				}
				return root.empty() ? relativePath : root / relativePath;
			}

			//----------------------------------------------------------------------------
			//! ファイルを読む。先頭のBOMは読み飛ばす。
			//----------------------------------------------------------------------------
			bool ReadText(const std::filesystem::path& relativePath, std::string& text)
			{
				const std::filesystem::path path = Resolve(relativePath);
				if (path.empty()) {
					return false;
				}
				std::ifstream file(path, std::ios::binary);
				if (!file) {
					return false;
				}
				std::ostringstream stream;
				stream << file.rdbuf();
				text = stream.str();
				// 先頭のBOMは読み飛ばす。
				if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
					static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
					text.erase(0, 3);
				}
				return true;
			}

			//----------------------------------------------------------------------------
			//! ファイルへ書く。
			//! @detail 今読んでいる所（無ければ実行フォルダ）へ書く。
			//! Debugビルドでは、次のビルドのコピーで消えないよう、ソース側のプロジェクトフォルダにも書く（同じフォルダなら1回だけ）。
			//! 1か所で失敗しても、残りの書く先には書く。
			//----------------------------------------------------------------------------
			bool WriteText(const std::filesystem::path& relativePath, const std::string& text, std::string& locations, std::string& error)
			{
				locations.clear();
				error.clear();
				// 書く先の基準のフォルダ。今読んでいる所（無ければ実行フォルダ）と、Debugではソース側。
				std::vector<std::filesystem::path> roots;
				std::filesystem::path root;
				roots.push_back(FindRoot(relativePath, root) ? root : std::filesystem::path());
#ifdef _DEBUG
				const std::filesystem::path sourceProject = FindSourceProjectDirectory();
				if (!sourceProject.empty()) {
					std::error_code errorCode;
					const bool isSame = !roots.front().empty()
						? std::filesystem::equivalent(sourceProject, roots.front(), errorCode)
						: std::filesystem::equivalent(sourceProject, std::filesystem::current_path(errorCode), errorCode);
					if (!isSame) {
						roots.push_back(sourceProject);
					}
				}
#endif
				bool succeeded = true;
				for (const std::filesystem::path& base : roots) {
					const std::filesystem::path path = base / relativePath;
					if (!WriteFile(path, text)) {
						succeeded = false;
						error = "保存できませんでした: " + ToUtf8(path);
						continue;
					}
					if (!locations.empty()) {
						locations += " / ";
					}
					locations += ToUtf8(std::filesystem::absolute(path.parent_path()));
				}
				return succeeded;
			}

			//----------------------------------------------------------------------------
			//! JSONファイルの中身の文字列を作る。
			//! @detail 最上位は必ず改行し、headerの各キー（"version" など）を1行ずつ、続けてbodyKeyの本体を書く。
			//! 本体の要素は、幅200に収まれば1行で書く（置いてある物1体が1行になり、差分で読みやすい）。
			//----------------------------------------------------------------------------
			std::string DumpJson(const Json& header, const char* bodyKey, const Json& body)
			{
				std::string text = "{\n";
				for (auto item = header.begin(); item != header.end(); ++item) {
					text += "\t" + Json(item.key()).dump() + ": " + DumpInline(item.value()) + ",\n";
				}
				text += "\t" + Json(bodyKey).dump() + ": ";
				if (body.is_structured() && !body.empty()) {
					text += body.is_object() ? "{\n" : "[\n";
					bool isFirst = true;
					if (body.is_object()) {
						for (auto item = body.begin(); item != body.end(); ++item) {
							text += isFirst ? "" : ",\n";
							isFirst = false;
							text += "\t\t" + Json(item.key()).dump() + ": " + DumpPretty(item.value(), 2);
						}
					}
					else {
						for (const Json& element : body) {
							text += isFirst ? "" : ",\n";
							isFirst = false;
							text += "\t\t" + DumpPretty(element, 2);
						}
					}
					text += std::string("\n\t") + (body.is_object() ? "}" : "]");
				}
				else {
					text += DumpInline(body);
				}
				return text + "\n}\n";
			}
		} // namespace AssetFile
	} // namespace Utility
} // namespace Game
