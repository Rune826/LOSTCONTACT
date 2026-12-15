//! @file SkinnedModelResource.h
//! @brief 骨で動かすモデル（スキンメッシュ）を持つSkinnedModelResource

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

		//! 骨で動かすモデルの頂点。静的モデルの頂点（ModelVertex）に、動かす骨の番号と重みを最大4つ足した形。
		//! @detail 重みの合計は1。影響する骨が4つより少ない時、残りの重みは0。
		struct SkinnedVertex {
			Vector3 Position = Vector3::Zero;						//!< 位置
			Vector3 Normal = Vector3::UnitY;						//!< 法線
			Vector2 TexCoord = Vector2::Zero;						//!< 画像の座標（U・V）
			Vector4 Tangent = Vector4(1.0f, 0.0f, 0.0f, 1.0f);	//!< 接線。ModelVertex::Tangentと同じ
			uint32_t BoneIndices[4] = { 0, 0, 0, 0 };				//!< 動かす骨の番号（最大4つ）
			float BoneWeights[4] = { 0.0f, 0.0f, 0.0f, 0.0f };		//!< BoneIndicesの骨ごとの重み
		};

		//! 骨1本。モデルファイルのノード階層をそのまま骨として扱う（頂点を動かさないノードも、子を運ぶので含める）。
		struct SkeletonBone {
			std::string Name;	//!< 骨の名前
			int Parent = -1;	//!< 親の番号。親は必ず自分より前にある。根は-1
			//! 親から見た、何も動かしていない時（バインド姿勢）の位置。クリップにキーが無い骨はこの値のまま。
			Vector3 BindTranslation = Vector3::Zero;
			//! 親から見た、バインド姿勢の回転。クリップにキーが無い骨はこの値のまま。
			Quaternion BindRotation = Quaternion::Identity;
			//! 親から見た、バインド姿勢の拡大率。クリップにキーが無い骨はこの値のまま。
			Vector3 BindScale = Vector3::One;
			//! メッシュの頂点を、バインド姿勢のこの骨から見た座標へ移す行列。頂点を動かさない骨は単位行列。
			Matrix4x4 Offset = Matrix4x4::Identity;
		};

		//! 骨で動かすモデル（スキンメッシュ）。メッシュ・骨の階層・頂点ごとの重み・材質を読み、GPUバッファを持つ。
		//! @detail 読むのは、変換ツール（Tools/AssetConverter）がFBXから作った自前形式のファイル（→ AssetBinaryFormat.h）。
		//! 姿勢・再生時刻・透明度など、個体ごとの状態は持たない（AnimatorとSkinnedModelRendererが持つ）。
		class SkinnedModelResource {
		public:
			//! 骨の数の上限。シェーダーのボーン行列の配列と同じ数（Renderer::MaxBoneMatrices）。
			//! @detail これより骨が多いモデルは読み込まない。
			static constexpr std::size_t MaxBoneCount = 128;

			SkinnedModelResource() = default;
			~SkinnedModelResource() = default;

			SkinnedModelResource(const SkinnedModelResource&) = delete;
			SkinnedModelResource& operator=(const SkinnedModelResource&) = delete;

			//  変換後のスキンモデルのファイルを読み込み、骨の一覧・材質・頂点バッファを作る。
			//! @param [in] filePath 元のファイル（FBX）のパス。実際に開くのは、それに .pgskn を足した変換後のファイル
			//! @retval true  読み込めた
			//! @retval false 読み込めなかった。理由はGetLastErrorで分かる
			bool Load(const std::filesystem::path& filePath);
			//  メッシュ・材質・画像・骨・境界を捨てる。
			void Unload() noexcept;

			//! 読み込み済みかを返す。
			//! @retval true  メッシュを1つ以上持っている
			//! @retval false 読み込んでいない
			bool IsLoaded() const noexcept { return !m_meshes.empty(); }
			//! 元のファイル（FBX）のパスを返す。
			//! @return 元のファイルのパス
			const std::filesystem::path& GetFilePath() const noexcept { return m_filePath; }
			//! 最後に失敗した理由を返す。
			//! @return 失敗の理由。成功した後は空
			const std::string& GetLastError() const noexcept { return m_lastError; }
			//! メッシュの一覧を返す。
			//! @return メッシュの一覧
			const std::vector<ModelMesh>& GetMeshes() const noexcept { return m_meshes; }
			//! バインド姿勢での、全メッシュを包むローカル境界を返す。
			//! @return ローカル境界
			const ModelBounds& GetBounds() const noexcept { return m_bounds; }

			//! 骨の一覧を返す。
			//! @return 骨の一覧（親は必ず自分より前）
			const std::vector<SkeletonBone>& GetBones() const noexcept { return m_bones; }
			//  名前から骨の番号を引く。
			//! @param [in] name 骨の名前
			//! @return 骨の番号。無ければ-1
			int FindBone(const std::string& name) const noexcept;

			//  材質を返す。
			//! @param [in] materialIndex 材質の番号
			//! @return 材質。範囲外の場合は、必ず存在する既定マテリアル
			const MaterialResource& GetMaterial(uint32_t materialIndex) const noexcept;
			//! 材質の数を返す。
			//! @return 材質の数（読み込み済みなら1以上）
			uint32_t GetMaterialCount() const noexcept { return static_cast<uint32_t>(m_materials.size()); }
			//  材質の色の画像を返す。
			//! @param [in] materialIndex 材質の番号
			//! @return 色の画像。無い材質と範囲外はnullptr
			const std::shared_ptr<TextureResource>& GetDiffuseTexture(uint32_t materialIndex) const noexcept;
			//  色の画像に添える画像（法線・ORM・発光）を返す。
			//! @param [in] materialIndex 材質の番号
			//! @return 添える画像。範囲外は、全部nullptrの物
			const MaterialCompanionTextures& GetCompanionTextures(uint32_t materialIndex) const noexcept;

			//  SkinnedVertexのメモリ配置をGPUへ伝える入力レイアウトを返す。
			//! @return 入力レイアウト
			static const std::vector<D3D11_INPUT_ELEMENT_DESC>& GetInputLayout() noexcept;

		private:
			//  頂点・インデックスから変更しないGPU Bufferを作り、メッシュとして追加する。
			//! @param [in] device        バッファを作るデバイス
			//! @param [in] vertices      SkinnedVertexがvertexCount個並んだ領域
			//! @param [in] vertexCount   頂点の数
			//! @param [in] indices       uint32_tがindexCount個並んだ領域
			//! @param [in] indexCount    インデックスの数
			//! @param [in] materialIndex 使う材質の番号
			//! @retval true  追加した
			//! @retval false 作れなかった。m_lastErrorを設定してある
			bool AddMesh(
				ID3D11Device* device,
				const void* vertices,
				std::size_t vertexCount,
				const void* indices,
				std::size_t indexCount,
				uint32_t materialIndex);

			std::filesystem::path m_filePath;		//!< 元のファイル（FBX）のパス
			std::string m_lastError;				//!< 最後に失敗した理由
			std::vector<ModelMesh> m_meshes;		//!< メッシュの一覧
			std::vector<MaterialResource> m_materials;	//!< 材質の一覧
			std::vector<std::shared_ptr<TextureResource>> m_diffuseTextures;	//!< 材質ごとの色の画像。m_materialsと同じ並び
			std::vector<MaterialCompanionTextures> m_companionTextures;		//!< 材質ごとの法線・ORM・発光の画像。m_materialsと同じ並び
			std::vector<SkeletonBone> m_bones;		//!< 骨の一覧（親は必ず自分より前）
			std::unordered_map<std::string, int> m_boneIndices;		//!< 骨の名前から番号への索引
			ModelBounds m_bounds;					//!< バインド姿勢での、全メッシュを包むローカル境界
		};
	} // namespace Resource
} // namespace Engine
