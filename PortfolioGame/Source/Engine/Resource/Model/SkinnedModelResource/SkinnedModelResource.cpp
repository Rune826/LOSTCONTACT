//! @file SkinnedModelResource.cpp
//! @brief SkinnedModelResourceの実装

#include "SkinnedModelResource.h"

#include <cstddef>
#include <limits>
#include <sstream>

#include "../AssetBinaryFormat.h"
#include "../AssetBinaryLoader/AssetBinaryLoader.h"
#include "../../Texture/TextureResource.h"
#include "../../../Manager/TextureManager/TextureManager.h"
#include "../../../Renderer/Renderer.h"
#include "../../../Utility/Debug/Debug.h"
#include "../../../Utility/ResourcePath/ResourcePath.h"

namespace Engine {
	namespace Resource {
		namespace {
			static_assert(SkinnedModelResource::MaxBoneCount == Renderer::MaxBoneMatrices,
				"骨の上限は、シェーダーへ送るボーン行列の数と同じにする");

			// 変換後のファイルには、頂点がSkinnedVertexと同じ並びで入っている（読んだ中身を、そのまま頂点バッファにする）。
			// SkinnedVertexを変えた時は、変換ツール側（AssetBinaryFormat.h の SkinnedVertexRecord と FormatVersion）も直す。
			static_assert(sizeof(SkinnedVertex) == sizeof(AssetBinary::SkinnedVertexRecord),
				"SkinnedVertexと、変換後のファイルの頂点の大きさを同じにする");
			static_assert(offsetof(SkinnedVertex, Normal) == offsetof(AssetBinary::SkinnedVertexRecord, Normal),
				"SkinnedVertexと、変換後のファイルの頂点の並びを同じにする");
			static_assert(offsetof(SkinnedVertex, TexCoord) == offsetof(AssetBinary::SkinnedVertexRecord, TexCoord),
				"SkinnedVertexと、変換後のファイルの頂点の並びを同じにする");
			static_assert(offsetof(SkinnedVertex, Tangent) == offsetof(AssetBinary::SkinnedVertexRecord, Tangent),
				"SkinnedVertexと、変換後のファイルの頂点の並びを同じにする");
			static_assert(offsetof(SkinnedVertex, BoneIndices) == offsetof(AssetBinary::SkinnedVertexRecord, BoneIndices),
				"SkinnedVertexと、変換後のファイルの頂点の並びを同じにする");
			static_assert(offsetof(SkinnedVertex, BoneWeights) == offsetof(AssetBinary::SkinnedVertexRecord, BoneWeights),
				"SkinnedVertexと、変換後のファイルの頂点の並びを同じにする");

			//----------------------------------------------------------------------------
			//! HRESULTの結果からエラーメッセージを生成する。
			//! @param [in] operation 失敗した操作の名前
			//! @param [in] result    失敗した時のHRESULT
			//! @return 「操作の名前に失敗しました。HRESULT=0x…」の形の文
			//----------------------------------------------------------------------------
			std::string CreateHResultMessage(const char* operation, HRESULT result)
			{
				std::ostringstream stream;
				stream << operation << "に失敗しました。HRESULT=0x"
					<< std::hex << std::uppercase << static_cast<unsigned long>(result);
				return stream.str();
			}
		}

		//----------------------------------------------------------------------------
		//! 変換後のスキンモデルのファイルを読み込み、骨の一覧・材質・頂点バッファを作る。
		//! @detail 今まで：ここでAssimpを呼び、FBXを解析して、骨の階層を並べ、骨ごとの重みを頂点ごとへ並べ替えていた（起動のたびに行っていた）。
		//! 変更後：そこまでを変換ツール（Tools/AssetConverter）がビルドの時に済ませる。ここでは、変換後のファイルを丸ごと読み、
		//! 中に入っている頂点・インデックスを、そのままGPU Bufferにする。
		//! 材質の画像は、モデルと同じフォルダの Textures/（またはモデルと同じフォルダ）から同じファイル名で探す。
		//! 骨が上限（MaxBoneCount）を超える・壊れたファイル・メッシュが1つも無い時は失敗にし、理由をm_lastErrorへ入れる。
		//----------------------------------------------------------------------------
		bool SkinnedModelResource::Load(const std::filesystem::path& filePath)
		{
			Unload();
			m_filePath = filePath;

			ID3D11Device* device = Renderer::GetDevice();
			if (!device) {
				m_lastError = "Rendererの初期化前にスキンモデルを読み込もうとしました。";
				return false;
			}

			AssetBinary::BinaryReader reader;
			std::filesystem::path sourcePath;
			if (!OpenConvertedAsset(
				filePath,
				AssetBinary::SkinnedModelExtension,
				AssetBinary::SkinnedModelMagic,
				reader,
				sourcePath,
				m_lastError)) {
				return false;
			}
			m_filePath = sourcePath;

			// 中身が途中で足りなくなった時（壊れたファイル）は、読んだ分を捨てて失敗にする。
			const auto failBroken = [this]() {
				m_lastError = MakeBrokenAssetError(m_filePath, AssetBinary::SkinnedModelExtension);
				Unload();
				return false;
			};

			// 骨。ファイルのノード階層を、親が先になる順（深さ優先）で並べてある。
			std::uint32_t boneCount = 0;
			if (!reader.Read(boneCount)) {
				return failBroken();
			}
			if (boneCount > MaxBoneCount) {
				m_lastError = "骨の数が上限（" + std::to_string(MaxBoneCount) + "）を超えています: " +
					std::to_string(boneCount);
				Unload();
				return false;
			}
			m_bones.reserve(boneCount);
			for (std::uint32_t boneIndex = 0; boneIndex < boneCount; ++boneIndex) {
				AssetBinary::BoneRecord record;
				SkeletonBone bone;
				if (!reader.Read(record) || !reader.ReadString(bone.Name)) {
					return failBroken();
				}
				// 親は必ず自分より前（姿勢の計算が、前から順に親の結果を使うため）。
				if (record.Parent < -1 || record.Parent >= static_cast<std::int32_t>(boneIndex)) {
					return failBroken();
				}
				bone.Parent = record.Parent;
				bone.BindTranslation = Vector3(
					record.BindTranslation[0], record.BindTranslation[1], record.BindTranslation[2]);
				bone.BindRotation = Quaternion(
					record.BindRotation[0], record.BindRotation[1], record.BindRotation[2], record.BindRotation[3]);
				bone.BindScale = Vector3(record.BindScale[0], record.BindScale[1], record.BindScale[2]);
				const float* offset = record.Offset;
				bone.Offset = Matrix4x4(
					offset[0], offset[1], offset[2], offset[3],
					offset[4], offset[5], offset[6], offset[7],
					offset[8], offset[9], offset[10], offset[11],
					offset[12], offset[13], offset[14], offset[15]);

				// 同じ名前のノードが複数あった時は、先に見つけた方を名前で引けるようにする。
				m_boneIndices.emplace(bone.Name, static_cast<int>(boneIndex));
				m_bones.push_back(std::move(bone));
			}

			// 材質。色の画像がある材質は、画像の色をそのまま出すため拡散色を白にする。
			// 自己発光はファイルの値を使わない（発光用の画像を前提にした値が入っていて、そのまま足すと白く飛ぶ）。
			const std::filesystem::path modelDirectory = m_filePath.parent_path();
			std::uint32_t materialCount = 0;
			if (!reader.Read(materialCount)) {
				return failBroken();
			}
			for (std::uint32_t materialIndex = 0; materialIndex < materialCount; ++materialIndex) {
				AssetBinary::MaterialRecord record;
				std::string texturePath;
				if (!reader.Read(record) || !reader.ReadString(texturePath)) {
					return failBroken();
				}
				m_materials.emplace_back();
				m_diffuseTextures.emplace_back();
				m_companionTextures.emplace_back();

				if (record.Flags & AssetBinary::MaterialHasDiffuse) {
					m_materials[materialIndex].SetDiffuse(
						Color(record.Diffuse[0], record.Diffuse[1], record.Diffuse[2], 1.0f));
				}
				if (record.Flags & AssetBinary::MaterialHasMetallic) {
					m_materials[materialIndex].SetMetallic(record.Metallic);
				}
				if (record.Flags & AssetBinary::MaterialHasRoughness) {
					m_materials[materialIndex].SetRoughness(record.Roughness);
				}
				if (!(record.Flags & AssetBinary::MaterialHasDiffuseTexture)) {
					continue;
				}
				const std::filesystem::path textureFile = FindTextureFile(modelDirectory, texturePath);
				if (textureFile.empty()) {
					LogWarning("スキンモデルの材質の画像が見つかりません（Textures/ に置く）: " + texturePath);
					continue;
				}
				auto texture = Manager::TextureManager::Instance().Load(textureFile);
				if (!texture) {
					LogWarning("スキンモデルの材質の画像を読み込めません: " +
						Manager::TextureManager::Instance().GetLastError());
					continue;
				}
				m_diffuseTextures[materialIndex] = std::move(texture);
				m_materials[materialIndex].SetDiffuse(Color(1.0f, 1.0f, 1.0f, 1.0f));
				m_materials[materialIndex].SetTextureEnabled(true);
				// 法線・ORM・発光の画像（発光は、ファイルの値ではなく画像の色を使う）。
				LoadCompanionTextures(textureFile, m_companionTextures[materialIndex]);
			}
			if (m_materials.empty()) {
				m_materials.emplace_back();
				m_diffuseTextures.emplace_back();
				m_companionTextures.emplace_back();
			}

			// メッシュ。頂点（骨の番号と重みつき）とインデックスは、ファイルから読んだ中身をそのままGPU Bufferへ渡す。
			std::uint32_t meshCount = 0;
			if (!reader.Read(meshCount)) {
				return failBroken();
			}
			for (std::uint32_t meshIndex = 0; meshIndex < meshCount; ++meshIndex) {
				AssetBinary::MeshRecord record;
				const void* vertices = nullptr;
				const void* indices = nullptr;
				if (!reader.Read(record) ||
					!reader.ReadBlock(static_cast<std::size_t>(record.VertexCount) * sizeof(SkinnedVertex), vertices) ||
					!reader.ReadBlock(static_cast<std::size_t>(record.IndexCount) * sizeof(uint32_t), indices)) {
					return failBroken();
				}

				const uint32_t materialIndex = record.MaterialIndex < m_materials.size()
					? record.MaterialIndex
					: 0;
				if (!AddMesh(device, vertices, record.VertexCount, indices, record.IndexCount, materialIndex)) {
					Unload();
					return false;
				}
			}

			AssetBinary::BoundsRecord bounds;
			if (!reader.Read(bounds)) {
				return failBroken();
			}

			if (m_meshes.empty()) {
				m_lastError = "描画できるメッシュがスキンモデル内にありません。";
				Unload();
				return false;
			}

			const Vector3 minimumPosition(bounds.Min[0], bounds.Min[1], bounds.Min[2]);
			const Vector3 maximumPosition(bounds.Max[0], bounds.Max[1], bounds.Max[2]);
			m_bounds.Min = minimumPosition;
			m_bounds.Max = maximumPosition;
			m_bounds.Center = (minimumPosition + maximumPosition) * 0.5f;
			m_bounds.Size = maximumPosition - minimumPosition;
			m_lastError.clear();
			return true;
		}

		//----------------------------------------------------------------------------
		//! 頂点・インデックスから変更しないGPU Bufferを作り、メッシュとして追加する。
		//! @detail 変換後のファイルから読んだ中身を、写さずにそのまま渡す。
		//! 空の時と、GPUバッファの大きさ（UINT）に収まらない時は失敗にする。失敗時はm_lastErrorを設定する。
		//----------------------------------------------------------------------------
		bool SkinnedModelResource::AddMesh(
			ID3D11Device* device,
			const void* vertices,
			std::size_t vertexCount,
			const void* indices,
			std::size_t indexCount,
			uint32_t materialIndex)
		{
			if (vertexCount == 0 || indexCount == 0 ||
				vertexCount > (std::numeric_limits<UINT>::max)() / sizeof(SkinnedVertex) ||
				indexCount > (std::numeric_limits<UINT>::max)() / sizeof(uint32_t)) {
				m_lastError = "スキンモデルのデータが空、またはGPUバッファへ収まらない大きさです。";
				return false;
			}

			// 頂点はGPU側（頂点シェーダー）で動かすので、作成後にCPUから書き替えないIMMUTABLE Bufferでよい。
			ModelMesh mesh;
			D3D11_BUFFER_DESC vertexBufferDesc{};
			vertexBufferDesc.ByteWidth = static_cast<UINT>(vertexCount * sizeof(SkinnedVertex));
			vertexBufferDesc.Usage = D3D11_USAGE_IMMUTABLE;
			vertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;

			D3D11_SUBRESOURCE_DATA vertexData{};
			vertexData.pSysMem = vertices;
			HRESULT result = device->CreateBuffer(&vertexBufferDesc, &vertexData, mesh.VertexBuffer.GetAddressOf());
			if (FAILED(result)) {
				m_lastError = CreateHResultMessage("スキンモデルの頂点バッファの作成", result);
				return false;
			}

			D3D11_BUFFER_DESC indexBufferDesc{};
			indexBufferDesc.ByteWidth = static_cast<UINT>(indexCount * sizeof(uint32_t));
			indexBufferDesc.Usage = D3D11_USAGE_IMMUTABLE;
			indexBufferDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;

			D3D11_SUBRESOURCE_DATA indexData{};
			indexData.pSysMem = indices;
			result = device->CreateBuffer(&indexBufferDesc, &indexData, mesh.IndexBuffer.GetAddressOf());
			if (FAILED(result)) {
				m_lastError = CreateHResultMessage("スキンモデルのインデックスバッファの作成", result);
				return false;
			}

			mesh.IndexCount = static_cast<uint32_t>(indexCount);
			mesh.MaterialIndex = materialIndex;
			m_meshes.push_back(std::move(mesh));
			return true;
		}

		//----------------------------------------------------------------------------
		//! SkinnedVertexのメモリ配置をGPUへ伝える入力レイアウトを返す。
		//----------------------------------------------------------------------------
		const std::vector<D3D11_INPUT_ELEMENT_DESC>& SkinnedModelResource::GetInputLayout() noexcept
		{
			// オフセットはSkinnedVertexのPosition(12)・Normal(12)・TexCoord(8)・Tangent(16)・BoneIndices(16)・BoneWeights(16)に合わせる。
			static const std::vector<D3D11_INPUT_ELEMENT_DESC> inputElements = {
				{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "BLENDINDICES", 0, DXGI_FORMAT_R32G32B32A32_UINT, 0, 48,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "BLENDWEIGHT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 64,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 }
			};
			return inputElements;
		}

		//----------------------------------------------------------------------------
		//! メッシュ・材質・画像・骨・境界を捨てる。
		//! @detail ファイルのパスと失敗の理由は残す。
		//----------------------------------------------------------------------------
		void SkinnedModelResource::Unload() noexcept
		{
			m_meshes.clear();
			m_materials.clear();
			m_diffuseTextures.clear();
			m_companionTextures.clear();
			m_bones.clear();
			m_boneIndices.clear();
			m_bounds = {};
		}

		//----------------------------------------------------------------------------
		//! 名前から骨の番号を引く。
		//! @detail 同じ名前の骨が複数ある時は、先に並んでいる方を返す。
		//----------------------------------------------------------------------------
		int SkinnedModelResource::FindBone(const std::string& name) const noexcept
		{
			const auto found = m_boneIndices.find(name);
			return found != m_boneIndices.end() ? found->second : -1;
		}

		//----------------------------------------------------------------------------
		//! 材質を返す。
		//! @detail 範囲外の場合は、必ず存在する既定マテリアル（関数の中のstaticの物）を返す。
		//----------------------------------------------------------------------------
		const MaterialResource& SkinnedModelResource::GetMaterial(uint32_t materialIndex) const noexcept
		{
			if (materialIndex < m_materials.size()) {
				return m_materials[materialIndex];
			}
			static const MaterialResource defaultMaterial;
			return defaultMaterial;
		}

		//----------------------------------------------------------------------------
		//! 色の画像に添える画像（法線・ORM・発光）を返す。
		//----------------------------------------------------------------------------
		const MaterialCompanionTextures& SkinnedModelResource::GetCompanionTextures(uint32_t materialIndex) const noexcept
		{
			if (materialIndex < m_companionTextures.size()) {
				return m_companionTextures[materialIndex];
			}
			static const MaterialCompanionTextures noTextures;
			return noTextures;
		}

		//----------------------------------------------------------------------------
		//! 材質の色の画像を返す。
		//----------------------------------------------------------------------------
		const std::shared_ptr<TextureResource>& SkinnedModelResource::GetDiffuseTexture(
			uint32_t materialIndex) const noexcept
		{
			if (materialIndex < m_diffuseTextures.size()) {
				return m_diffuseTextures[materialIndex];
			}
			static const std::shared_ptr<TextureResource> noTexture;
			return noTexture;
		}
	} // namespace Resource
} // namespace Engine
