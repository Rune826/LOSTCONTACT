//! @file MaterialResource.h
//! @brief GPUへ送る材質データ（MaterialData）と、それを持つMaterialResource

#pragma once

#include <cstdint>

#include "../../Utility/CommonTypes.h"

namespace Engine {
	namespace Resource {
		//! HLSLのMaterialBufferと同じ並び・サイズでGPUへ送る材質データ。
		//! @detail int32_tとPaddingを使い、定数バッファが16バイト単位になるようそろえる。
		struct MaterialData {
			Color Ambient;						//!< 環境光の色
			Color Diffuse;						//!< 拡散光の色（表面の色）
			Color Specular;						//!< 鏡面反射の色
			Color Emission;						//!< 発光の色
			float Shininess = 0.0f;				//!< 光沢の鋭さ
			std::int32_t TextureEnabled = 0;	//!< 貼った画像のビット（TextureDiffuseBitなど）
			//! 演出シェーダーが掃引を正規化するための基準値。[0]=メッシュローカルの下端Y、[1]=メッシュローカルの高さ。
			//! @detail 旧Padding。16バイト境界のための詰め物で、どのシェーダーも使っていなかったので転用した。
			float EffectHeightBounds[2]{};
			//! 演出の値。x=消滅進行度、y=個体ごとの模様オフセット、z=掃引軸(ローカルX+Z)の下端、w=掃引軸の長さの逆数。
			Vector4 EffectParameters = Vector4::Zero;
			//! 物理ベースの表面の性質。
			//! @detail x=金属（0で非金属、1で金属）、y=粗さ（0で鏡、1でざらざら）、
			//! z=法線の画像の強さ、w=遮蔽（光の届きにくさ）の画像の強さ（z・wは画像を使う時だけ効く）。
			Vector4 Surface = Vector4(DefaultMetallic, DefaultRoughness, 1.0f, 1.0f);

			//--------------------------------------------------------------
			//! @name TextureEnabledのビット
			//! @detail どの画像を貼ったか（シェーダーは、立っているビットの画像だけを読む）。
			//--------------------------------------------------------------
			//!@{

			static constexpr std::int32_t TextureDiffuseBit = 1 << 0;	//!< t0 色
			static constexpr std::int32_t TextureNormalBit = 1 << 1;	//!< t3 法線
			static constexpr std::int32_t TextureOrmBit = 1 << 2;		//!< t4 遮蔽・粗さ・金属
			static constexpr std::int32_t TextureEmissiveBit = 1 << 3;	//!< t5 発光

			//!@}

			//! 材質の情報が無い時の金属。少しつやのある非金属（塗装した金属板やプラスチック）にする。
			static constexpr float DefaultMetallic = 0.0f;
			//! 材質の情報が無い時の粗さ。少しつやのある非金属（塗装した金属板やプラスチック）にする。
			static constexpr float DefaultRoughness = 0.6f;
		};
		static_assert(sizeof(MaterialData) % 16 == 0, "MaterialDataは16バイト単位である必要があります");

		//! モデル表面の色・光沢・テクスチャ使用状態をまとめて管理するCPU側リソース。
		//! @detail シェーダーとは分離し、モデルファイルから取得した材質情報だけを担当する。
		class MaterialResource {
		public:
			//  暗くなり過ぎない既定の材質で作る。
			MaterialResource() noexcept;
			//  材質データを指定して作る。
			//! @param [in] material 材質データ
			explicit MaterialResource(const MaterialData& material) noexcept;

			//! 材質データをまとめて設定する。
			//! @param [in] material 材質データ
			void SetData(const MaterialData& material) noexcept { m_material = material; }
			//! 材質データを返す。
			//! @return 材質データ
			const MaterialData& GetData() const noexcept { return m_material; }

			//! 環境光の色を設定する。
			//! @param [in] color 環境光の色
			void SetAmbient(const Color& color) noexcept { m_material.Ambient = color; }
			//! 拡散光の色（表面の色）を設定する。
			//! @param [in] color 拡散光の色
			void SetDiffuse(const Color& color) noexcept { m_material.Diffuse = color; }
			//! 鏡面反射の色を設定する。
			//! @param [in] color 鏡面反射の色
			void SetSpecular(const Color& color) noexcept { m_material.Specular = color; }
			//! 金属の度合いを設定する。
			//! @param [in] metallic 金属の度合い（0で非金属、1で金属）
			void SetMetallic(float metallic) noexcept { m_material.Surface.x = metallic; }
			//! 粗さを設定する。
			//! @param [in] roughness 粗さ（0で鏡、1でざらざら）
			void SetRoughness(float roughness) noexcept { m_material.Surface.y = roughness; }
			//! 発光の色を設定する。
			//! @param [in] color 発光の色
			void SetEmission(const Color& color) noexcept { m_material.Emission = color; }
			//! 光沢の鋭さを設定する。
			//! @param [in] shininess 光沢の鋭さ
			void SetShininess(float shininess) noexcept { m_material.Shininess = shininess; }
			//! 色の画像を貼ったかを設定する。
			//! @detail TextureEnabledの、色の画像のビット（TextureDiffuseBit）だけを立てる・下ろす。法線などのビットはそのまま。
			//! @param [in] enabled trueで色の画像を使う
			void SetTextureEnabled(bool enabled) noexcept {
				m_material.TextureEnabled = enabled
					? (m_material.TextureEnabled | MaterialData::TextureDiffuseBit)
					: (m_material.TextureEnabled & ~MaterialData::TextureDiffuseBit);
			}

			//  現在の材質情報をRenderer経由でHLSLの材質の定数バッファ（ShaderSlot::Material）へ送る。
			void Apply() const;

		private:
			MaterialData m_material{};	//!< 材質データ
		};
	} // namespace Resource
} // namespace Engine
