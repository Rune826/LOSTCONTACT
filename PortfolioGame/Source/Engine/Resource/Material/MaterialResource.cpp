//! @file MaterialResource.cpp
//! @brief MaterialResourceの実装

#include "MaterialResource.h"

#include "../../Renderer/Renderer.h"

namespace Engine {
	namespace Resource {
		//----------------------------------------------------------------------------
		//! 暗くなり過ぎない既定の材質で作る。
		//! @detail 画像は貼らない。金属と粗さは、MaterialDataの既定値（DefaultMetallic・DefaultRoughness）のまま。
		//----------------------------------------------------------------------------
		MaterialResource::MaterialResource() noexcept
		{
			// モデル側に材質情報がない場合でも、暗くなり過ぎない既定値を用意する。
			m_material.Ambient = Color(0.25f, 0.25f, 0.25f, 1.0f);
			m_material.Diffuse = Color(0.85f, 0.85f, 0.85f, 1.0f);
			m_material.Specular = Color(0.1f, 0.1f, 0.1f, 1.0f);
			m_material.Emission = Color(0.0f, 0.0f, 0.0f, 1.0f);
			m_material.Shininess = 16.0f;
			m_material.TextureEnabled = 0;
		}

		//----------------------------------------------------------------------------
		//! 材質データを指定して作る。
		//----------------------------------------------------------------------------
		MaterialResource::MaterialResource(const MaterialData& material) noexcept
			: m_material(material)
		{
		}

		//----------------------------------------------------------------------------
		//! 現在の材質情報をRenderer経由でHLSLの材質の定数バッファ（ShaderSlot::Material）へ送る。
		//----------------------------------------------------------------------------
		void MaterialResource::Apply() const
		{
			// MaterialDataのメモリ配置を保ったまま、Rendererの材質の定数バッファへ転送する。
			Renderer::SetMaterial(m_material);
		}
	} // namespace Resource
} // namespace Engine
