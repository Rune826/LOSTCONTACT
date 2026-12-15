//! @file TextureResource.h
//! @brief 画像ファイルから作ったDirect3D 11のテクスチャを持つTextureResource

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include <d3d11.h>
#include <wrl/client.h>

namespace Engine {
	namespace Resource {
		//! 画像の値の意味。
		//! @detail 色の画像は画面で見た通りのsRGBの値なので、sRGBの形式で作り、GPUが読む時にリニアへ直させる。
		//! 法線・ORM（遮蔽・粗さ・金属）のような、色ではない値の画像は、直さずにそのまま読む。
		enum class TextureColorSpace {
			Srgb,	//!< 色の画像（色・発光）
			Linear,	//!< 値の画像（法線・ORM）
		};

		//! 画像ファイルから作成したDirect3D 11のテクスチャと参照Viewを保持する。
		//! @detail GameObject固有の状態は持たず、TextureManagerを通して複数箇所で共有する。
		class TextureResource {
		public:
			TextureResource() = default;
			~TextureResource() = default;

			TextureResource(const TextureResource&) = delete;
			TextureResource& operator=(const TextureResource&) = delete;

			//  PNG・JPG・BMP・TIFF・DDSなどの2D画像をGPUへ読み込む。
			//! @param [in] filePath   画像のパス。元の画像が無くても、変換ツールが作った圧縮画像（元の名前 + .dds）があればよい
			//! @param [in] colorSpace 画像の値の意味
			//! @retval true  読み込めた
			//! @retval false 読み込めなかった。理由はGetLastErrorで分かる
			bool Load(const std::filesystem::path& filePath, TextureColorSpace colorSpace = TextureColorSpace::Srgb);
			//  テクスチャを手放し、パス・失敗の理由・大きさも空にする。
			void Unload() noexcept;

			//  指定したピクセルシェーダーのtスロットへテクスチャ参照Viewを設定する。
			//! @param [in] slot tスロットの番号
			//! @retval true  設定した（直前と同じで、設定し直さなかった時も含む）
			//! @retval false 描画の準備ができていないか、読み込んでいない
			bool Bind(uint32_t slot = 0) const noexcept;
			//  指定したピクセルシェーダーのtスロットを空にする。
			//! @param [in] slot tスロットの番号
			static void Unbind(uint32_t slot = 0) noexcept;

			//! 読み込み済みかを返す。
			//! @retval true  参照Viewを持っている
			//! @retval false 読み込んでいない
			bool IsLoaded() const noexcept { return m_shaderResourceView.Get() != nullptr; }
			//! 画像のパスを返す。
			//! @return 見つけた画像のパス（元の画像の名前。圧縮画像を読んだ時も同じ）
			const std::filesystem::path& GetFilePath() const noexcept { return m_filePath; }
			//! 最後に失敗した理由を返す。
			//! @return 失敗の理由。成功した後は空
			const std::string& GetLastError() const noexcept { return m_lastError; }
			//! 画像の幅を返す。
			//! @return 幅（ピクセル）
			uint32_t GetWidth() const noexcept { return m_width; }
			//! 画像の高さを返す。
			//! @return 高さ（ピクセル）
			uint32_t GetHeight() const noexcept { return m_height; }
			//! シェーダーから参照するViewを返す。
			//! @return 参照View。読み込んでいなければnullptr
			ID3D11ShaderResourceView* GetShaderResourceView() const noexcept {
				return m_shaderResourceView.Get();
			}

		private:
			std::filesystem::path m_filePath;	//!< 画像のパス
			std::string m_lastError;			//!< 最後に失敗した理由
			uint32_t m_width = 0;				//!< 幅（ピクセル）
			uint32_t m_height = 0;				//!< 高さ（ピクセル）

			Microsoft::WRL::ComPtr<ID3D11Resource> m_texture;						//!< テクスチャ本体
			Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_shaderResourceView;	//!< シェーダーから参照するView
		};
	} // namespace Resource
} // namespace Engine
