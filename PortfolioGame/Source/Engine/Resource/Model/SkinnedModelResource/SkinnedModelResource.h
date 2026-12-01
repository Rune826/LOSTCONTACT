#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <d3d11.h>

#include "../ModelResource.h"
#include "../../Material/MaterialResource.h"
#include "../../../Utility/CommonTypes.h"

namespace Engine {
	namespace Resource {
		class TextureResource;

		// 骨で動かすモデルの頂点。静的モデルの頂点（ModelVertex）に、動かす骨の番号と重みを最大4つ足した形。
		// 重みの合計は1。影響する骨が4つより少ない時、残りの重みは0。
		struct SkinnedVertex {
			Vector3 Position = Vector3::Zero;
			Vector3 Normal = Vector3::UnitY;
			Vector2 TexCoord = Vector2::Zero;
			Vector4 Tangent = Vector4(1.0f, 0.0f, 0.0f, 1.0f);	// ModelVertex::Tangentと同じ
			uint32_t BoneIndices[4] = { 0, 0, 0, 0 };
			float BoneWeights[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		};

		// 骨1本。モデルファイルのノード階層をそのまま骨として扱う（頂点を動かさないノードも、子を運ぶので含める）。
		struct SkeletonBone {
			std::string Name;
			int Parent = -1;	// 親の番号。親は必ず自分より前にある。根は-1
			// 親から見た、何も動かしていない時（バインド姿勢）の位置・回転・拡大率。クリップにキーが無い骨はこの値のまま。
			Vector3 BindTranslation = Vector3::Zero;
			Quaternion BindRotation = Quaternion::Identity;
			Vector3 BindScale = Vector3::One;
			// メッシュの頂点を、バインド姿勢のこの骨から見た座標へ移す行列。頂点を動かさない骨は単位行列。
			Matrix4x4 Offset = Matrix4x4::Identity;
		};

		// 骨で動かすモデル（スキンメッシュ）。メッシュ・骨の階層・頂点ごとの重み・材質を読み、GPUバッファを持つ。
		// 読むのは、変換ツール（Tools/AssetConverter）がFBXから作った自前形式のファイル（→ AssetBinaryFormat.h）。
		// 姿勢・再生時刻・透明度など、個体ごとの状態は持たない（AnimatorとSkinnedModelRendererが持つ）。
		class SkinnedModelResource {
		public:
			// シェーダーのボーン行列の配列と同じ数（Renderer::MaxBoneMatrices）。これより骨が多いモデルは読み込まない。
			static constexpr std::size_t MaxBoneCount = 128;

			SkinnedModelResource() = default;
			~SkinnedModelResource() = default;

			SkinnedModelResource(const SkinnedModelResource&) = delete;
			SkinnedModelResource& operator=(const SkinnedModelResource&) = delete;

			// 読み込む。filePathは元のファイル（FBX）のパスで、実際に開くのは、それに .pgskn を足した変換後のファイル。
			// 材質の画像は、モデルと同じフォルダの Textures/ から同じファイル名で探す。
			bool Load(const std::filesystem::path& filePath);
			void Unload() noexcept;

			bool IsLoaded() const noexcept { return !m_meshes.empty(); }
			const std::filesystem::path& GetFilePath() const noexcept { return m_filePath; }
			const std::string& GetLastError() const noexcept { return m_lastError; }
			const std::vector<ModelMesh>& GetMeshes() const noexcept { return m_meshes; }
			// バインド姿勢での、全メッシュを包むローカル境界。
			const ModelBounds& GetBounds() const noexcept { return m_bounds; }

			const std::vector<SkeletonBone>& GetBones() const noexcept { return m_bones; }
			// 名前から骨の番号を引く。無ければ-1。
			int FindBone(const std::string& name) const noexcept;

			// 範囲外の場合は、必ず存在する既定マテリアルを返す。
			const MaterialResource& GetMaterial(uint32_t materialIndex) const noexcept;
			uint32_t GetMaterialCount() const noexcept { return static_cast<uint32_t>(m_materials.size()); }
			// 材質の色の画像。無い材質と範囲外はnullptr。
			const std::shared_ptr<TextureResource>& GetDiffuseTexture(uint32_t materialIndex) const noexcept;
			// 色の画像に添える画像（法線・ORM・発光）。範囲外は、全部nullptrの物。
			const MaterialCompanionTextures& GetCompanionTextures(uint32_t materialIndex) const noexcept;

			// SkinnedVertexのメモリ配置をGPUへ伝える入力レイアウトを返す。
			static const std::vector<D3D11_INPUT_ELEMENT_DESC>& GetInputLayout() noexcept;

		private:
			// verticesはSkinnedVertexがvertexCount個、indicesはuint32_tがindexCount個並んだ領域
			// （変換後のファイルから読んだ中身を、写さずにそのまま渡す）。
			bool AddMesh(
				ID3D11Device* device,
				const void* vertices,
				std::size_t vertexCount,
				const void* indices,
				std::size_t indexCount,
				uint32_t materialIndex);

			std::filesystem::path m_filePath;
			std::string m_lastError;
			std::vector<ModelMesh> m_meshes;
			std::vector<MaterialResource> m_materials;
			std::vector<std::shared_ptr<TextureResource>> m_diffuseTextures;	// m_materialsと同じ並び
			std::vector<MaterialCompanionTextures> m_companionTextures;		// m_materialsと同じ並び
			std::vector<SkeletonBone> m_bones;
			std::unordered_map<std::string, int> m_boneIndices;
			ModelBounds m_bounds;
		};
	} // namespace Resource
} // namespace Engine
