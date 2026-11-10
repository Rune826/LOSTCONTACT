#include "SkinnedModelResource.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

#include <assimp/Importer.hpp>
#include <assimp/config.h>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include "AssimpConvert.h"
#include "../Texture/TextureResource.h"
#include "../../Manager/TextureManager/TextureManager.h"
#include "../../Renderer/Renderer.h"
#include "../../Utility/Debug.h"

namespace Engine {
	namespace Resource {
		namespace {
			static_assert(SkinnedModelResource::MaxBoneCount == Renderer::MaxBoneMatrices,
				"骨の上限は、シェーダーへ送るボーン行列の数と同じにする");

			std::string CreateHResultMessage(const char* operation, HRESULT result)
			{
				std::ostringstream stream;
				stream << operation << "に失敗しました。HRESULT=0x"
					<< std::hex << std::uppercase << static_cast<unsigned long>(result);
				return stream.str();
			}

			// ノード階層を親が先になる順（深さ優先）で骨の一覧へ並べる。
			void CollectBones(
				const aiNode* node,
				int parent,
				std::vector<SkeletonBone>& bones,
				std::unordered_map<std::string, int>& indices)
			{
				aiVector3D scale;
				aiQuaternion rotation;
				aiVector3D translation;
				node->mTransformation.Decompose(scale, rotation, translation);

				SkeletonBone bone;
				bone.Name = node->mName.C_Str();
				bone.Parent = parent;
				bone.BindTranslation = AssimpConvert::ToVector3(translation);
				bone.BindRotation = AssimpConvert::ToQuaternion(rotation);
				bone.BindScale = AssimpConvert::ToVector3(scale);

				const int index = static_cast<int>(bones.size());
				// 同じ名前のノードが複数あった時は、先に見つけた方を名前で引けるようにする。
				indices.emplace(bone.Name, index);
				bones.push_back(std::move(bone));

				for (unsigned int childIndex = 0; childIndex < node->mNumChildren; ++childIndex) {
					CollectBones(node->mChildren[childIndex], index, bones, indices);
				}
			}

			// 材質の画像を、モデルと同じフォルダの Textures/ → モデルと同じフォルダ の順に、同じファイル名で探す。
			// モデルファイルに書かれているのは作った環境でのパスなので、ファイル名だけを使う。
			std::filesystem::path FindTextureFile(
				const std::filesystem::path& modelDirectory,
				const aiString& texturePath)
			{
				std::string name = texturePath.C_Str();
				std::replace(name.begin(), name.end(), '\\', '/');
				const std::filesystem::path fileName = std::filesystem::path(name).filename();
				if (fileName.empty()) {
					return {};
				}

				std::error_code error;
				const std::filesystem::path inTextures = modelDirectory / "Textures" / fileName;
				if (std::filesystem::exists(inTextures, error)) {
					return inTextures;
				}
				const std::filesystem::path beside = modelDirectory / fileName;
				if (std::filesystem::exists(beside, error)) {
					return beside;
				}
				return {};
			}
		}

		bool SkinnedModelResource::Load(const std::filesystem::path& filePath)
		{
			Unload();
			m_filePath = filePath;

			ID3D11Device* device = Renderer::GetDevice();
			if (!device) {
				m_lastError = "Rendererの初期化前にスキンモデルを読み込もうとしました。";
				return false;
			}

			const std::filesystem::path resolvedPath = AssimpConvert::ResolveAssetPath(filePath);
			if (resolvedPath.empty()) {
				m_lastError = "スキンモデルのファイルが見つかりません: " + filePath.string();
				return false;
			}
			m_filePath = resolvedPath;

			Assimp::Importer importer;
			// FBXの軸の補正用ノード（名前に $AssimpFbx$ が付く物）を作らせず、ノード1つを骨1本に対応させる。
			importer.SetPropertyBool(AI_CONFIG_IMPORT_FBX_PRESERVE_PIVOTS, false);
			// 静的モデルと違い、階層を頂点へ焼き込まない（PreTransformVerticesを付けない）。骨と重みを残すため。
			// 1つの頂点へ影響する骨は4本までに絞る（頂点形式とシェーダーが4本ぶん）。
			const unsigned int importFlags =
				aiProcess_Triangulate |
				aiProcess_GenSmoothNormals |
				aiProcess_JoinIdenticalVertices |
				aiProcess_ImproveCacheLocality |
				aiProcess_LimitBoneWeights |
				aiProcess_ConvertToLeftHanded;
			const aiScene* scene = importer.ReadFile(m_filePath.string(), importFlags);
			if (!scene || !scene->mRootNode || scene->mNumMeshes == 0) {
				m_lastError = "Assimpでスキンモデルを読み込めませんでした: ";
				m_lastError += importer.GetErrorString();
				return false;
			}

			CollectBones(scene->mRootNode, -1, m_bones, m_boneIndices);
			if (m_bones.size() > MaxBoneCount) {
				m_lastError = "骨の数が上限（" + std::to_string(MaxBoneCount) + "）を超えています: " +
					std::to_string(m_bones.size());
				Unload();
				return false;
			}

			// 材質。色の画像がある材質は、画像の色をそのまま出すため拡散色を白にする。
			// 自己発光はファイルの値を使わない（発光用の画像を前提にした値が入っていて、そのまま足すと白く飛ぶ）。
			const std::filesystem::path modelDirectory = m_filePath.parent_path();
			const unsigned int materialCount = scene->mNumMaterials > 0 ? scene->mNumMaterials : 1;
			m_materials.resize(materialCount);
			m_diffuseTextures.resize(materialCount);
			for (unsigned int materialIndex = 0; materialIndex < scene->mNumMaterials; ++materialIndex) {
				const aiMaterial* sourceMaterial = scene->mMaterials[materialIndex];
				aiColor4D color;
				if (aiGetMaterialColor(sourceMaterial, AI_MATKEY_COLOR_DIFFUSE, &color) == AI_SUCCESS) {
					m_materials[materialIndex].SetDiffuse(Color(color.r, color.g, color.b, 1.0f));
				}

				aiString texturePath;
				if (sourceMaterial->GetTexture(aiTextureType_DIFFUSE, 0, &texturePath) != AI_SUCCESS) {
					continue;
				}
				const std::filesystem::path textureFile = FindTextureFile(modelDirectory, texturePath);
				if (textureFile.empty()) {
					LogWarning(std::string("スキンモデルの材質の画像が見つかりません（Textures/ に置く）: ") + texturePath.C_Str());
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
			}

			const float largestValue = (std::numeric_limits<float>::max)();
			Vector3 minimumPosition(largestValue, largestValue, largestValue);
			Vector3 maximumPosition(-largestValue, -largestValue, -largestValue);
			std::vector<bool> hasOffset(m_bones.size(), false);

			m_meshes.reserve(scene->mNumMeshes);
			for (unsigned int meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex) {
				const aiMesh* sourceMesh = scene->mMeshes[meshIndex];
				if (!sourceMesh || sourceMesh->mNumVertices == 0 || sourceMesh->mNumFaces == 0) {
					continue;
				}

				std::vector<SkinnedVertex> vertices(sourceMesh->mNumVertices);
				for (unsigned int vertexIndex = 0; vertexIndex < sourceMesh->mNumVertices; ++vertexIndex) {
					SkinnedVertex& vertex = vertices[vertexIndex];
					vertex.Position = AssimpConvert::ToVector3(sourceMesh->mVertices[vertexIndex]);
					minimumPosition = Vector3::Min(minimumPosition, vertex.Position);
					maximumPosition = Vector3::Max(maximumPosition, vertex.Position);
					if (sourceMesh->HasNormals()) {
						vertex.Normal = AssimpConvert::ToVector3(sourceMesh->mNormals[vertexIndex]);
					}
					if (sourceMesh->HasTextureCoords(0)) {
						const aiVector3D& texCoord = sourceMesh->mTextureCoords[0][vertexIndex];
						vertex.TexCoord = Vector2(texCoord.x, texCoord.y);
					}
				}

				// 骨ごとの「どの頂点をどれだけ動かすか」を、頂点ごとの「どの骨にどれだけ動かされるか」へ並べ替える。
				std::vector<int> influenceCounts(sourceMesh->mNumVertices, 0);
				for (unsigned int boneIndex = 0; boneIndex < sourceMesh->mNumBones; ++boneIndex) {
					const aiBone* sourceBone = sourceMesh->mBones[boneIndex];
					const auto found = m_boneIndices.find(sourceBone->mName.C_Str());
					if (found == m_boneIndices.end()) {
						LogWarning(std::string("頂点の重みが指す骨が、ノード階層にありません: ") + sourceBone->mName.C_Str());
						continue;
					}
					const int skeletonIndex = found->second;
					const Matrix4x4 offset = AssimpConvert::ToMatrix(sourceBone->mOffsetMatrix);
					if (!hasOffset[skeletonIndex]) {
						m_bones[skeletonIndex].Offset = offset;
						hasOffset[skeletonIndex] = true;
					}

					for (unsigned int weightIndex = 0; weightIndex < sourceBone->mNumWeights; ++weightIndex) {
						const aiVertexWeight& weight = sourceBone->mWeights[weightIndex];
						if (weight.mVertexId >= sourceMesh->mNumVertices || weight.mWeight <= 0.0f) {
							continue;
						}
						int& count = influenceCounts[weight.mVertexId];
						if (count >= 4) {
							continue;
						}
						SkinnedVertex& vertex = vertices[weight.mVertexId];
						vertex.BoneIndices[count] = static_cast<uint32_t>(skeletonIndex);
						vertex.BoneWeights[count] = weight.mWeight;
						++count;
					}
				}
				for (SkinnedVertex& vertex : vertices) {
					const float total =
						vertex.BoneWeights[0] + vertex.BoneWeights[1] + vertex.BoneWeights[2] + vertex.BoneWeights[3];
					if (total > 1.0e-6f) {
						for (float& weight : vertex.BoneWeights) {
							weight /= total;
						}
					}
					else {
						// どの骨にも付いていない頂点は、根（番号0）にだけ付けて、モデル全体と一緒に動かす。
						vertex.BoneIndices[0] = 0;
						vertex.BoneWeights[0] = 1.0f;
					}
				}

				std::vector<uint32_t> indices;
				indices.reserve(static_cast<size_t>(sourceMesh->mNumFaces) * 3);
				for (unsigned int faceIndex = 0; faceIndex < sourceMesh->mNumFaces; ++faceIndex) {
					const aiFace& face = sourceMesh->mFaces[faceIndex];
					if (face.mNumIndices != 3) {
						continue;
					}
					indices.push_back(face.mIndices[0]);
					indices.push_back(face.mIndices[1]);
					indices.push_back(face.mIndices[2]);
				}

				const uint32_t materialIndex = sourceMesh->mMaterialIndex < m_materials.size()
					? sourceMesh->mMaterialIndex
					: 0;
				if (!AddMesh(device, vertices, indices, materialIndex)) {
					Unload();
					return false;
				}
			}

			if (m_meshes.empty()) {
				m_lastError = "描画できるメッシュがスキンモデル内にありません。";
				Unload();
				return false;
			}

			m_bounds.Min = minimumPosition;
			m_bounds.Max = maximumPosition;
			m_bounds.Center = (minimumPosition + maximumPosition) * 0.5f;
			m_bounds.Size = maximumPosition - minimumPosition;
			m_lastError.clear();
			return true;
		}

		bool SkinnedModelResource::AddMesh(
			ID3D11Device* device,
			const std::vector<SkinnedVertex>& vertices,
			const std::vector<uint32_t>& indices,
			uint32_t materialIndex)
		{
			if (indices.empty() ||
				vertices.size() > (std::numeric_limits<UINT>::max)() / sizeof(SkinnedVertex) ||
				indices.size() > (std::numeric_limits<UINT>::max)() / sizeof(uint32_t)) {
				m_lastError = "スキンモデルのデータが空、またはGPUバッファへ収まらない大きさです。";
				return false;
			}

			// 頂点はGPU側（頂点シェーダー）で動かすので、作成後にCPUから書き替えないIMMUTABLE Bufferでよい。
			ModelMesh mesh;
			D3D11_BUFFER_DESC vertexBufferDesc{};
			vertexBufferDesc.ByteWidth = static_cast<UINT>(vertices.size() * sizeof(SkinnedVertex));
			vertexBufferDesc.Usage = D3D11_USAGE_IMMUTABLE;
			vertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;

			D3D11_SUBRESOURCE_DATA vertexData{};
			vertexData.pSysMem = vertices.data();
			HRESULT result = device->CreateBuffer(&vertexBufferDesc, &vertexData, mesh.VertexBuffer.GetAddressOf());
			if (FAILED(result)) {
				m_lastError = CreateHResultMessage("スキンモデルの頂点バッファの作成", result);
				return false;
			}

			D3D11_BUFFER_DESC indexBufferDesc{};
			indexBufferDesc.ByteWidth = static_cast<UINT>(indices.size() * sizeof(uint32_t));
			indexBufferDesc.Usage = D3D11_USAGE_IMMUTABLE;
			indexBufferDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;

			D3D11_SUBRESOURCE_DATA indexData{};
			indexData.pSysMem = indices.data();
			result = device->CreateBuffer(&indexBufferDesc, &indexData, mesh.IndexBuffer.GetAddressOf());
			if (FAILED(result)) {
				m_lastError = CreateHResultMessage("スキンモデルのインデックスバッファの作成", result);
				return false;
			}

			mesh.IndexCount = static_cast<uint32_t>(indices.size());
			mesh.MaterialIndex = materialIndex;
			m_meshes.push_back(std::move(mesh));
			return true;
		}

		const std::vector<D3D11_INPUT_ELEMENT_DESC>& SkinnedModelResource::GetInputLayout() noexcept
		{
			// オフセットはSkinnedVertexのPosition(12)・Normal(12)・TexCoord(8)・BoneIndices(16)・BoneWeights(16)に合わせる。
			static const std::vector<D3D11_INPUT_ELEMENT_DESC> inputElements = {
				{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "BLENDINDICES", 0, DXGI_FORMAT_R32G32B32A32_UINT, 0, 32,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "BLENDWEIGHT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 48,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 }
			};
			return inputElements;
		}

		void SkinnedModelResource::Unload() noexcept
		{
			m_meshes.clear();
			m_materials.clear();
			m_diffuseTextures.clear();
			m_bones.clear();
			m_boneIndices.clear();
			m_bounds = {};
		}

		int SkinnedModelResource::FindBone(const std::string& name) const noexcept
		{
			const auto found = m_boneIndices.find(name);
			return found != m_boneIndices.end() ? found->second : -1;
		}

		const MaterialResource& SkinnedModelResource::GetMaterial(uint32_t materialIndex) const noexcept
		{
			if (materialIndex < m_materials.size()) {
				return m_materials[materialIndex];
			}
			static const MaterialResource defaultMaterial;
			return defaultMaterial;
		}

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
