#pragma once

#include <filesystem>
#include <string>

namespace Engine {
	// リソース（モデル・テクスチャ・エフェクト・音）を Manager で共有する時の、ファイルパスから作る管理キー。
	// 相対パス・絶対パス・大文字小文字の書き方が違っても、同じファイルなら同じキーになる（二重に読み込まない）。
	// 実行フォルダに無い相対パスは、リポジトリ直下から起動した時の PortfolioGame/ からも探す（各リソースの読み込みと同じ）。
	std::wstring MakeResourceKey(const std::filesystem::path& filePath);

	// 材質の画像を、モデルと同じフォルダの Textures/ → モデルと同じフォルダ の順に、同じファイル名で探す。
	// texturePathは、モデルファイルに書かれていたパス。作った環境でのパスなので、ファイル名だけを使う。
	// 見つからなければ空のパスを返す。
	std::filesystem::path FindTextureFile(
		const std::filesystem::path& modelDirectory,
		std::string texturePath);

	// 色の画像に添える画像（法線・ORM・発光）を、名前の規則で同じフォルダから探す。
	// 色の画像の名前が「X_BaseColor.png」「X_BaseColor_色.png」「X_Diffuse.png」の時、「X_<kind>.png」（kind は Normal・ORM・Emissive）。
	// 規則に合わない名前や、ファイルが無い時は空のパスを返す。
	std::filesystem::path FindCompanionTexture(
		const std::filesystem::path& colorTextureFile,
		const wchar_t* kind);
} // namespace Engine
