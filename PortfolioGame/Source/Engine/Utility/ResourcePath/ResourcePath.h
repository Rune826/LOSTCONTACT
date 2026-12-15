//! @file ResourcePath.h
//! @brief リソースのファイルパスから管理キーを作る関数と、材質の画像を探す関数

#pragma once

#include <filesystem>
#include <string>

namespace Engine {
	//  リソースを Manager で共有する時の、ファイルパスから作る管理キーを返す。
	//! @param [in] filePath リソース（モデル・テクスチャ・エフェクト・音）のファイルパス
	//! @return 管理キー。相対パス・絶対パス・大文字小文字の書き方が違っても、同じファイルなら同じキーになる
	std::wstring MakeResourceKey(const std::filesystem::path& filePath);

	//  画像のファイルがあるかを返す。
	//! @param [in] filePath 元の画像のパス
	//! @retval true  元の画像か、変換ツールが隣に作った圧縮画像（元の名前 + .dds）がある
	//! @retval false どちらも無い・パスが空
	bool ExistsAsTexture(const std::filesystem::path& filePath);

	//  材質の画像を、モデルと同じフォルダの Textures/ → モデルと同じフォルダ の順に、同じファイル名で探す。
	//! @param [in] modelDirectory モデルのあるフォルダ
	//! @param [in] texturePath    モデルファイルに書かれていたパス。作った環境でのパスなので、ファイル名だけを使う
	//! @return 見つけた画像のパス。元の画像が無くても、圧縮画像があれば、元の画像のパスを返す（ExistsAsTexture）。見つからなければ空のパス
	std::filesystem::path FindTextureFile(
		const std::filesystem::path& modelDirectory,
		std::string texturePath);

	//  色の画像に添える画像（法線・ORM・発光）を、名前の規則で同じフォルダから探す。
	//! @param [in] colorTextureFile 色の画像のパス
	//! @param [in] kind             添える画像の種類（Normal・ORM・Emissive）
	//! @return 見つけた画像のパス。規則に合わない名前や、ファイルが無い時（元の画像も圧縮画像も無い時）は空のパス
	std::filesystem::path FindCompanionTexture(
		const std::filesystem::path& colorTextureFile,
		const wchar_t* kind);
} // namespace Engine
