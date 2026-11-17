#pragma once

#include <cstdint>

#include "../../Utility/CommonTypes.h"

namespace Engine {
	namespace Resource {
		// HLSLのMaterialBufferと同じ並び・サイズでGPUへ送る材質データ。
		// int32_tとPaddingを使い、定数バッファが16バイト単位になるようそろえる。
		struct MaterialData {
			Color Ambient;
			Color Diffuse;
			Color Specular;
			Color Emission;
			float Shininess = 0.0f;
			std::int32_t TextureEnabled = 0;
			// 旧Padding。16バイト境界のための詰め物で、どのシェーダーも使っていなかった。
			// 演出シェーダーが掃引を正規化するための基準値として転用する。
			// [0]=メッシュローカルの下端Y、[1]=メッシュローカルの高さ。
			float EffectHeightBounds[2]{};
			// x=消滅進行度、y=個体ごとの模様オフセット、
			// z=掃引軸(ローカルX+Z)の下端、w=掃引軸の長さの逆数。
			Vector4 EffectParameters = Vector4::Zero;
			// 物理ベースの表面の性質。x=金属（0で非金属、1で金属）、y=粗さ（0で鏡、1でざらざら）、
			// z=法線の画像の強さ、w=遮蔽（光の届きにくさ）の画像の強さ（z・wは画像を使う時だけ効く）。
			Vector4 Surface = Vector4(DefaultMetallic, DefaultRoughness, 1.0f, 1.0f);

			// TextureEnabledのビット。どの画像を貼ったか（シェーダーは、立っているビットの画像だけを読む）。
			static constexpr std::int32_t TextureDiffuseBit = 1 << 0;	// t0 色
			static constexpr std::int32_t TextureNormalBit = 1 << 1;	// t3 法線
			static constexpr std::int32_t TextureOrmBit = 1 << 2;		// t4 遮蔽・粗さ・金属
			static constexpr std::int32_t TextureEmissiveBit = 1 << 3;	// t5 発光

			// 材質の情報が無い時の金属と粗さ。少しつやのある非金属（塗装した金属板やプラスチック）。
			static constexpr float DefaultMetallic = 0.0f;
			static constexpr float DefaultRoughness = 0.6f;
		};
		static_assert(sizeof(MaterialData) % 16 == 0, "MaterialDataは16バイト単位である必要があります");

		// モデル表面の色・光沢・テクスチャ使用状態をまとめて管理するCPU側リソース。
		// シェーダーとは分離し、モデルファイルから取得した材質情報だけを担当する。
		class MaterialResource {
		public:
			MaterialResource() noexcept;
			explicit MaterialResource(const MaterialData& material) noexcept;

			void SetData(const MaterialData& material) noexcept { m_material = material; }
			const MaterialData& GetData() const noexcept { return m_material; }

			void SetAmbient(const Color& color) noexcept { m_material.Ambient = color; }
			void SetDiffuse(const Color& color) noexcept { m_material.Diffuse = color; }
			void SetSpecular(const Color& color) noexcept { m_material.Specular = color; }
			void SetMetallic(float metallic) noexcept { m_material.Surface.x = metallic; }
			void SetRoughness(float roughness) noexcept { m_material.Surface.y = roughness; }
			void SetEmission(const Color& color) noexcept { m_material.Emission = color; }
			void SetShininess(float shininess) noexcept { m_material.Shininess = shininess; }
			void SetTextureEnabled(bool enabled) noexcept {
				m_material.TextureEnabled = enabled ? 1 : 0;
			}

			// 現在の材質情報をRenderer経由でHLSLのb3へ送る。
			void Apply() const;

		private:
			MaterialData m_material{};
		};
	} // namespace Resource
} // namespace Engine
