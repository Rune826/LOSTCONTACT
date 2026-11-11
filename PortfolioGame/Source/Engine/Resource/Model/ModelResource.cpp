#include "ModelResource.h"

#include <algorithm>
#include <limits>
#include <sstream>

#include <assimp/Importer.hpp>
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
			// Assimpのマテリアル色(aiColor4D)をRenderer用の形式(Color)へ変換する。
			Color ConvertColor(const aiColor4D& color) noexcept
			{
				return Color(color.r, color.g, color.b, color.a);
			}

			// HRESULTの結果からエラーメッセージを生成する。
			std::string CreateHResultMessage(const char* operation, HRESULT result)
			{
				std::ostringstream stream;
				stream << operation << "に失敗しました。HRESULT=0x"
					<< std::hex << std::uppercase << static_cast<unsigned long>(result);
				return stream.str();
			}
		}

		// モデルファイルを読み込み、頂点・インデックスバッファを作成する。
		bool ModelResource::Load(const std::filesystem::path& filePath)
		{
			// 再読み込み時に古いGPU Bufferや境界が混ざらないよう、最初に状態を空にする。
			Unload();
			m_filePath = filePath;

			ID3D11Device* device = Renderer::GetDevice();
			if (!device) {
				m_lastError = "Rendererの初期化前にモデルを読み込もうとしました。";
				return false;
			}

			std::error_code fileError;
			if (!std::filesystem::exists(m_filePath, fileError) && m_filePath.is_relative()) {
				// ソリューション直下から起動された場合も、プロジェクト内のAssetsを探す。
				const std::filesystem::path projectRelativePath =
					std::filesystem::current_path() / "PortfolioGame" / m_filePath;
				if (std::filesystem::exists(projectRelativePath, fileError)) {
					m_filePath = projectRelativePath;
				}
			}

			if (!std::filesystem::exists(m_filePath, fileError)) {
				m_lastError = "モデルファイルが見つかりません: " + filePath.string();
				return false;
			}

			// Assimpでファイル形式の差を吸収し、Engine共通の頂点・材質形式へ変換する。
			Assimp::Importer importer;
			const unsigned int importFlags =
				aiProcess_Triangulate |
				aiProcess_GenSmoothNormals |
				aiProcess_JoinIdenticalVertices |
				aiProcess_ImproveCacheLocality |
				aiProcess_PreTransformVertices |
				aiProcess_ConvertToLeftHanded;

			// PreTransformVerticesでノード階層の位置・回転・拡大率を頂点へ焼き込む。
			// 今回はアニメーションなしの静的モデル表示を対象にしている。
			const aiScene* scene = importer.ReadFile(m_filePath.string(), importFlags);
			if (!scene || !scene->mRootNode || scene->mNumMeshes == 0) {
				m_lastError = "Assimpでモデルを読み込めませんでした: ";
				m_lastError += importer.GetErrorString();
				return false;
			}

			// Assimpのマテリアル色をRenderer用の形式へ変換する。
			const std::filesystem::path modelDirectory = m_filePath.parent_path();
			m_materials.reserve(scene->mNumMaterials > 0 ? scene->mNumMaterials : 1);
			for (unsigned int materialIndex = 0; materialIndex < scene->mNumMaterials; ++materialIndex) {
				const aiMaterial* sourceMaterial = scene->mMaterials[materialIndex];
				MaterialResource material;
				aiColor4D color;

				if (aiGetMaterialColor(sourceMaterial, AI_MATKEY_COLOR_AMBIENT, &color) == AI_SUCCESS) {
					material.SetAmbient(ConvertColor(color));
				}
				if (aiGetMaterialColor(sourceMaterial, AI_MATKEY_COLOR_DIFFUSE, &color) == AI_SUCCESS) {
					material.SetDiffuse(ConvertColor(color));
				}
				if (aiGetMaterialColor(sourceMaterial, AI_MATKEY_COLOR_SPECULAR, &color) == AI_SUCCESS) {
					material.SetSpecular(ConvertColor(color));
				}
				if (aiGetMaterialColor(sourceMaterial, AI_MATKEY_COLOR_EMISSIVE, &color) == AI_SUCCESS) {
					material.SetEmission(ConvertColor(color));
				}

				float shininess = material.GetData().Shininess;
				unsigned int valueCount = 1;
				if (aiGetMaterialFloatArray(
					sourceMaterial,
					AI_MATKEY_SHININESS,
					&shininess,
					&valueCount) == AI_SUCCESS) {
					material.SetShininess(shininess);
				}

				// 材質が色の画像を指していて、そのファイルが Textures/ にあれば読み込む。
				// 見つからない時は、材質の色だけで描く（画像を同梱していないモデルもあるので、知らせない）。
				// 材質の拡散色はここでは変えない（TextureRendererの画像を貼る今までのモデルの見た目を変えないため。
				// 材質の画像を貼る時に白にするのは、ModelRenderer::Draw）。
				std::shared_ptr<TextureResource> texture;
				aiString texturePath;
				if (sourceMaterial->GetTexture(aiTextureType_DIFFUSE, 0, &texturePath) == AI_SUCCESS) {
					const std::filesystem::path textureFile = AssimpConvert::FindTextureFile(modelDirectory, texturePath);
					if (!textureFile.empty()) {
						texture = Manager::TextureManager::Instance().Load(textureFile);
						if (!texture) {
							LogWarning("モデルの材質の画像を読み込めません: " + Manager::TextureManager::Instance().GetLastError());
						}
					}
				}

				m_materials.push_back(material);
				m_diffuseTextures.push_back(std::move(texture));
			}

			if (m_materials.empty()) {
				m_materials.emplace_back();
				m_diffuseTextures.emplace_back();
			}

			const float largestValue = (std::numeric_limits<float>::max)();
			Vector3 minimumPosition(largestValue, largestValue, largestValue);
			Vector3 maximumPosition(-largestValue, -largestValue, -largestValue);
			bool foundVertex = false;

			// 各aiMeshを独立した不変GPU Bufferへ変換し、描画時の再転送を不要にする。
			m_meshes.reserve(scene->mNumMeshes);
			for (unsigned int meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex) {
				const aiMesh* sourceMesh = scene->mMeshes[meshIndex];
				if (!sourceMesh || sourceMesh->mNumVertices == 0 || sourceMesh->mNumFaces == 0) {
					continue;
				}

				std::vector<ModelVertex> vertices(sourceMesh->mNumVertices);
				for (unsigned int vertexIndex = 0; vertexIndex < sourceMesh->mNumVertices; ++vertexIndex) {
					const aiVector3D& position = sourceMesh->mVertices[vertexIndex];
					vertices[vertexIndex].Position = Vector3(position.x, position.y, position.z);

					// 全メッシュの頂点を対象に、モデル全体を包む最小・最大座標を求める。
					minimumPosition.x = (std::min)(minimumPosition.x, position.x);
					minimumPosition.y = (std::min)(minimumPosition.y, position.y);
					minimumPosition.z = (std::min)(minimumPosition.z, position.z);
					maximumPosition.x = (std::max)(maximumPosition.x, position.x);
					maximumPosition.y = (std::max)(maximumPosition.y, position.y);
					maximumPosition.z = (std::max)(maximumPosition.z, position.z);
					foundVertex = true;

					if (sourceMesh->HasNormals()) {
						const aiVector3D& normal = sourceMesh->mNormals[vertexIndex];
						vertices[vertexIndex].Normal = Vector3(normal.x, normal.y, normal.z);
					}

					if (sourceMesh->HasTextureCoords(0)) {
						const aiVector3D& texCoord = sourceMesh->mTextureCoords[0][vertexIndex];
						vertices[vertexIndex].TexCoord = Vector2(texCoord.x, texCoord.y);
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
				m_lastError = "描画できるメッシュがモデル内にありません。";
				Unload();
				return false;
			}

			if (!foundVertex) {
				m_lastError = "モデル境界を作成できる頂点がありません。";
				Unload();
				return false;
			}

			// Colliderの自動フィットで使えるよう、全メッシュ共通のローカル境界を保存する。
			m_bounds.Min = minimumPosition;
			m_bounds.Max = maximumPosition;
			m_bounds.Center = (minimumPosition + maximumPosition) * 0.5f;
			m_bounds.Size = maximumPosition - minimumPosition;
			m_hasBounds = true;

			m_lastError.clear();
			return true;
		}

		bool ModelResource::CreateFromMeshData(
			const std::filesystem::path& name,
			const std::vector<ModelVertex>& vertices,
			const std::vector<uint32_t>& indices)
		{
			Unload();
			m_filePath = name;

			ID3D11Device* device = Renderer::GetDevice();
			if (!device) {
				m_lastError = "Rendererの初期化前にモデルを作ろうとしました。";
				return false;
			}
			if (vertices.empty() || indices.size() % 3 != 0) {
				m_lastError = "モデルの頂点が空か、インデックスが三角形の並びになっていません。";
				return false;
			}
			for (const uint32_t index : indices) {
				if (index >= vertices.size()) {
					m_lastError = "モデルのインデックスが頂点の数を超えています。";
					return false;
				}
			}

			// ファイルから読む場合と同じく、材質を1つ持たせて描画側の前提をそろえる。
			m_materials.emplace_back();
			if (!AddMesh(device, vertices, indices, 0)) {
				Unload();
				return false;
			}

			const float largestValue = (std::numeric_limits<float>::max)();
			Vector3 minimumPosition(largestValue, largestValue, largestValue);
			Vector3 maximumPosition(-largestValue, -largestValue, -largestValue);
			for (const ModelVertex& vertex : vertices) {
				minimumPosition = Vector3::Min(minimumPosition, vertex.Position);
				maximumPosition = Vector3::Max(maximumPosition, vertex.Position);
			}
			m_bounds.Min = minimumPosition;
			m_bounds.Max = maximumPosition;
			m_bounds.Center = (minimumPosition + maximumPosition) * 0.5f;
			m_bounds.Size = maximumPosition - minimumPosition;
			m_hasBounds = true;
			m_lastError.clear();
			return true;
		}

		bool ModelResource::AddMesh(
			ID3D11Device* device,
			const std::vector<ModelVertex>& vertices,
			const std::vector<uint32_t>& indices,
			uint32_t materialIndex)
		{
			if (indices.empty() ||
				vertices.size() > (std::numeric_limits<UINT>::max)() / sizeof(ModelVertex) ||
				indices.size() > (std::numeric_limits<UINT>::max)() / sizeof(uint32_t)) {
				m_lastError = "モデルデータが空、またはGPUバッファへ収まらない大きさです。";
				return false;
			}

			// 静的モデルなので、作成後にCPUから書き替えないIMMUTABLE Bufferを使う。
			ModelMesh mesh;
			D3D11_BUFFER_DESC vertexBufferDesc{};
			vertexBufferDesc.ByteWidth = static_cast<UINT>(vertices.size() * sizeof(ModelVertex));
			vertexBufferDesc.Usage = D3D11_USAGE_IMMUTABLE;
			vertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;

			D3D11_SUBRESOURCE_DATA vertexData{};
			vertexData.pSysMem = vertices.data();
			HRESULT result = device->CreateBuffer(
				&vertexBufferDesc,
				&vertexData,
				mesh.VertexBuffer.GetAddressOf());
			if (FAILED(result)) {
				m_lastError = CreateHResultMessage("頂点バッファの作成", result);
				return false;
			}

			D3D11_BUFFER_DESC indexBufferDesc{};
			indexBufferDesc.ByteWidth = static_cast<UINT>(indices.size() * sizeof(uint32_t));
			indexBufferDesc.Usage = D3D11_USAGE_IMMUTABLE;
			indexBufferDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;

			D3D11_SUBRESOURCE_DATA indexData{};
			indexData.pSysMem = indices.data();
			result = device->CreateBuffer(
				&indexBufferDesc,
				&indexData,
				mesh.IndexBuffer.GetAddressOf());
			if (FAILED(result)) {
				m_lastError = CreateHResultMessage("インデックスバッファの作成", result);
				return false;
			}

			mesh.IndexCount = static_cast<uint32_t>(indices.size());
			mesh.MaterialIndex = materialIndex;
			m_meshes.push_back(std::move(mesh));
			return true;
		}

		const std::vector<D3D11_INPUT_ELEMENT_DESC>& ModelResource::GetInputLayout() noexcept
		{
			// オフセットはModelVertexのPosition(12)・Normal(12)・TexCoord(8)に合わせる。
			static const std::vector<D3D11_INPUT_ELEMENT_DESC> inputElements = {
				{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 }
			};
			return inputElements;
		}

		void ModelResource::Unload() noexcept
		{
			// ModelMesh内のComPtrがvector破棄と同時にGPU Buffer参照を解放する。
			m_meshes.clear();
			m_materials.clear();
			m_diffuseTextures.clear();
			m_bounds = {};
			m_hasBounds = false;
		}

		const std::shared_ptr<TextureResource>& ModelResource::GetDiffuseTexture(uint32_t materialIndex) const noexcept
		{
			if (materialIndex < m_diffuseTextures.size()) {
				return m_diffuseTextures[materialIndex];
			}
			static const std::shared_ptr<TextureResource> noTexture;
			return noTexture;
		}

		const MaterialResource& ModelResource::GetMaterial(uint32_t materialIndex) const noexcept
		{
			if (materialIndex < m_materials.size()) {
				return m_materials[materialIndex];
			}

			static const MaterialResource defaultMaterial;
			return defaultMaterial;
		}
	} // namespace Resource
} // namespace Engine
