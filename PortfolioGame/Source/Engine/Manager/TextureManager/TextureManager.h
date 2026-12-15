//! @file TextureManager.h
//! @brief 画像をファイルパスで共有し、同じテクスチャの重複読み込みを防ぐTextureManager

#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>

#include "../../Resource/Texture/TextureResource.h"
#include "../../Utility/NonCopyable.h"

namespace Engine {

	namespace Manager {
		//! 画像の正規化済みファイルパスを管理キーにして、同じテクスチャの重複読み込みを防ぐ。
		//! @detail Managerと利用側がshared_ptrを共有するため、Unloadは利用中Resourceを強制破棄しない。
		class TextureManager : public NonCopyable {
		public:
			//! TextureManagerのただ1つのインスタンスを返す。
			//! @return ただ1つのTextureManager
			static TextureManager& Instance()
			{
				static TextureManager instance;
				return instance;
			}

			//  画像を読み込む。読み込み済みなら、同じ物を返す。
			//! @param [in] filePath   画像のファイルパス
			//! @param [in] colorSpace 読み方。色の画像はsRGB（既定）、法線・ORMはLinearで読む。同じファイルでも、読み方が違えば別に持つ
			//! @return 読み込んだ画像。失敗した時はnullptr（理由はGetLastError）
			std::shared_ptr<Resource::TextureResource> Load(
				const std::filesystem::path& filePath,
				Resource::TextureColorSpace colorSpace = Resource::TextureColorSpace::Srgb);
			//  colorSpaceの読み方で読み込み済みの画像を返す。
			//! @param [in] filePath   画像のファイルパス
			//! @param [in] colorSpace 読み込んだ時の読み方（Loadと同じ既定値）
			//! @return 読み込み済みの画像。無ければnullptr（同じファイルを別の読み方で読んだ物も見つからない）
			std::shared_ptr<Resource::TextureResource> Get(
				const std::filesystem::path& filePath,
				Resource::TextureColorSpace colorSpace = Resource::TextureColorSpace::Srgb) const;

			//  画像をcolorSpaceの読み方で読み込み済みかを返す。
			//! @param [in] filePath   画像のファイルパス
			//! @param [in] colorSpace 読み込んだ時の読み方（Loadと同じ既定値）
			//! @retval true  colorSpaceの読み方で読み込み済み
			//! @retval false 読み込んでいない（別の読み方で読んだ物だけの時も含む）
			bool Contains(
				const std::filesystem::path& filePath,
				Resource::TextureColorSpace colorSpace = Resource::TextureColorSpace::Srgb) const;
			//  colorSpaceの読み方で読んだ画像を共有の一覧から外す。
			//! @param [in] filePath   画像のファイルパス
			//! @param [in] colorSpace 読み込んだ時の読み方（Loadと同じ既定値）。別の読み方で読んだ物は外さない
			void Unload(
				const std::filesystem::path& filePath,
				Resource::TextureColorSpace colorSpace = Resource::TextureColorSpace::Srgb);
			//  共有している全ての画像を手放す。
			void Clear() noexcept;

			//! 共有している画像の数を返す。
			//! @return 画像の数（sRGBとLinearで読んだ物は別に数える）
			std::size_t GetCount() const noexcept { return m_textures.size(); }
			//! 直前に失敗した理由を返す。
			//! @return 失敗の理由。直前の読み込みが成功していれば空
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			//! Instance()からのみ作れるよう、コンストラクターを非公開にする。
			TextureManager() = default;

			//  ファイルパスと読み方から管理キーを作る。
			//! @param [in] filePath   画像のファイルパス
			//! @param [in] colorSpace 読み方。Linearの時は終わりに印を付け、sRGBで読んだ同じファイルと分ける
			//! @return 管理キー。表記の違う同一Windowsパスは同じキーになる
			static std::wstring CreateKey(const std::filesystem::path& filePath, Resource::TextureColorSpace colorSpace);

			//! 画像の一覧（キーはCreateKeyで作る。Linearで読んだ物は、終わりに印を付ける）
			std::unordered_map<std::wstring, std::shared_ptr<Resource::TextureResource>> m_textures;
			std::string m_lastError;	//!< 直前に失敗した理由
		};
	} // namespace Manager
} // namespace Engine
