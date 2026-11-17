#include "ModelResource.h"

#include <cstddef>
#include <limits>
#include <sstream>

#include "AssetBinaryFormat.h"
#include "AssetBinaryLoader.h"
#include "../Texture/TextureResource.h"
#include "../../Manager/TextureManager/TextureManager.h"
#include "../../Renderer/Renderer.h"
#include "../../Utility/Debug.h"
#include "../../Utility/ResourcePath.h"

namespace Engine {
	namespace Resource {
		namespace {
			// 変換後のファイルには、頂点がModelVertexと同じ並びで入っている（読んだ中身を、そのまま頂点バッファにする）。
			// ModelVertexを変えた時は、変換ツール側（AssetBinaryFormat.h の StaticVertexRecord と FormatVersion）も直す。
			static_assert(sizeof(ModelVertex) == sizeof(AssetBinary::StaticVertexRecord),
				"ModelVertexと、変換後のファイルの頂点の大きさを同じにする");
			static_assert(offsetof(ModelVertex, Normal) == offsetof(AssetBinary::StaticVertexRecord, Normal),
				"ModelVertexと、変換後のファイルの頂点の並びを同じにする");
			static_assert(offsetof(ModelVertex, TexCoord) == offsetof(AssetBinary::StaticVertexRecord, TexCoord),
				"ModelVertexと、変換後のファイルの頂点の並びを同じにする");
			static_assert(offsetof(ModelVertex, Tangent) == offsetof(AssetBinary::StaticVertexRecord, Tangent),
				"ModelVertexと、変換後のファイルの頂点の並びを同じにする");

			Color ToColor(const float values[4]) noexcept
			{
				return Color(values[0], values[1], values[2], values[3]);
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

		// 変換後のモデルファイルを読み込み、頂点・インデックスバッファを作成する。
		// 今まで：ここでAssimpを呼び、FBX・OBJを解析して頂点・材質へ変換していた（起動のたびに行っていた）。
		// 変更後：解析は変換ツール（Tools/AssetConverter）がビルドの時に済ませる。ここでは、変換後のファイルを丸ごと読み、
		//         中に入っている頂点・インデックスを、そのままGPU Bufferにする。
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

			AssetBinary::BinaryReader reader;
			std::filesystem::path sourcePath;
			if (!OpenConvertedAsset(
				filePath,
				AssetBinary::StaticModelExtension,
				AssetBinary::StaticModelMagic,
				reader,
				sourcePath,
				m_lastError)) {
				return false;
			}
			// 管理キーと、材質の画像を探すフォルダには、元のファイル（FBX・OBJ）のパスを使う。
			m_filePath = sourcePath;

			// 中身が途中で足りなくなった時（壊れたファイル）は、読んだ分を捨てて失敗にする。
			const auto failBroken = [this]() {
				m_lastError = MakeBrokenAssetError(m_filePath, AssetBinary::StaticModelExtension);
				Unload();
				return false;
			};

			// 材質。モデルファイルに書かれていた色だけを、既定の材質へ上書きする。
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

				MaterialResource material;
				if (record.Flags & AssetBinary::MaterialHasAmbient) {
					material.SetAmbient(ToColor(record.Ambient));
				}
				if (record.Flags & AssetBinary::MaterialHasDiffuse) {
					material.SetDiffuse(ToColor(record.Diffuse));
				}
				if (record.Flags & AssetBinary::MaterialHasSpecular) {
					material.SetSpecular(ToColor(record.Specular));
				}
				if (record.Flags & AssetBinary::MaterialHasEmission) {
					material.SetEmission(ToColor(record.Emission));
				}
				if (record.Flags & AssetBinary::MaterialHasShininess) {
					material.SetShininess(record.Shininess);
				}
				if (record.Flags & AssetBinary::MaterialHasMetallic) {
					material.SetMetallic(record.Metallic);
				}
				if (record.Flags & AssetBinary::MaterialHasRoughness) {
					material.SetRoughness(record.Roughness);
				}

				// 材質が色の画像を指していて、そのファイルが Textures/ にあれば読み込む。
				// 見つからない時は、材質の色だけで描く（画像を同梱していないモデルもあるので、知らせない）。
				// 材質の拡散色はここでは変えない（TextureRendererの画像を貼る今までのモデルの見た目を変えないため。
				// 材質の画像を貼る時に白にするのは、ModelRenderer::Draw）。
				std::shared_ptr<TextureResource> texture;
				MaterialCompanionTextures companions;
				if (record.Flags & AssetBinary::MaterialHasDiffuseTexture) {
					const std::filesystem::path textureFile = FindTextureFile(modelDirectory, texturePath);
					if (!textureFile.empty()) {
						texture = Manager::TextureManager::Instance().Load(textureFile);
						if (!texture) {
							LogWarning("モデルの材質の画像を読み込めません: " + Manager::TextureManager::Instance().GetLastError());
						}
						else {
							LoadCompanionTextures(textureFile, companions);
						}
					}
				}

				m_materials.push_back(material);
				m_diffuseTextures.push_back(std::move(texture));
				m_companionTextures.push_back(std::move(companions));
			}

			if (m_materials.empty()) {
				m_materials.emplace_back();
				m_diffuseTextures.emplace_back();
				m_companionTextures.emplace_back();
			}

			// メッシュ。頂点とインデックスは、ファイルから読んだ中身をそのままGPU Bufferへ渡す（写しを作らない）。
			std::uint32_t meshCount = 0;
			if (!reader.Read(meshCount)) {
				return failBroken();
			}
			for (std::uint32_t meshIndex = 0; meshIndex < meshCount; ++meshIndex) {
				AssetBinary::MeshRecord record;
				const void* vertices = nullptr;
				const void* indices = nullptr;
				if (!reader.Read(record) ||
					!reader.ReadBlock(static_cast<std::size_t>(record.VertexCount) * sizeof(ModelVertex), vertices) ||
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
				m_lastError = "描画できるメッシュがモデル内にありません。";
				Unload();
				return false;
			}

			// Colliderの自動フィットで使えるよう、全メッシュ共通のローカル境界を保存する（求めるのは変換ツール）。
			const Vector3 minimumPosition(bounds.Min[0], bounds.Min[1], bounds.Min[2]);
			const Vector3 maximumPosition(bounds.Max[0], bounds.Max[1], bounds.Max[2]);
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
			if (!AddMesh(device, vertices.data(), vertices.size(), indices.data(), indices.size(), 0)) {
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
			const void* vertices,
			std::size_t vertexCount,
			const void* indices,
			std::size_t indexCount,
			uint32_t materialIndex)
		{
			if (vertexCount == 0 || indexCount == 0 ||
				vertexCount > (std::numeric_limits<UINT>::max)() / sizeof(ModelVertex) ||
				indexCount > (std::numeric_limits<UINT>::max)() / sizeof(uint32_t)) {
				m_lastError = "モデルデータが空、またはGPUバッファへ収まらない大きさです。";
				return false;
			}

			// 静的モデルなので、作成後にCPUから書き替えないIMMUTABLE Bufferを使う。
			ModelMesh mesh;
			D3D11_BUFFER_DESC vertexBufferDesc{};
			vertexBufferDesc.ByteWidth = static_cast<UINT>(vertexCount * sizeof(ModelVertex));
			vertexBufferDesc.Usage = D3D11_USAGE_IMMUTABLE;
			vertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;

			D3D11_SUBRESOURCE_DATA vertexData{};
			vertexData.pSysMem = vertices;
			HRESULT result = device->CreateBuffer(
				&vertexBufferDesc,
				&vertexData,
				mesh.VertexBuffer.GetAddressOf());
			if (FAILED(result)) {
				m_lastError = CreateHResultMessage("頂点バッファの作成", result);
				return false;
			}

			D3D11_BUFFER_DESC indexBufferDesc{};
			indexBufferDesc.ByteWidth = static_cast<UINT>(indexCount * sizeof(uint32_t));
			indexBufferDesc.Usage = D3D11_USAGE_IMMUTABLE;
			indexBufferDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;

			D3D11_SUBRESOURCE_DATA indexData{};
			indexData.pSysMem = indices;
			result = device->CreateBuffer(
				&indexBufferDesc,
				&indexData,
				mesh.IndexBuffer.GetAddressOf());
			if (FAILED(result)) {
				m_lastError = CreateHResultMessage("インデックスバッファの作成", result);
				return false;
			}

			mesh.IndexCount = static_cast<uint32_t>(indexCount);
			mesh.MaterialIndex = materialIndex;
			m_meshes.push_back(std::move(mesh));
			return true;
		}

		const std::vector<D3D11_INPUT_ELEMENT_DESC>& ModelResource::GetInputLayout() noexcept
		{
			// オフセットはModelVertexのPosition(12)・Normal(12)・TexCoord(8)・Tangent(16)に合わせる。
			static const std::vector<D3D11_INPUT_ELEMENT_DESC> inputElements = {
				{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24,
				  D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32,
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
			m_companionTextures.clear();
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

		const MaterialCompanionTextures& ModelResource::GetCompanionTextures(uint32_t materialIndex) const noexcept
		{
			if (materialIndex < m_companionTextures.size()) {
				return m_companionTextures[materialIndex];
			}
			static const MaterialCompanionTextures noTextures;
			return noTextures;
		}

		void LoadCompanionTextures(
			const std::filesystem::path& colorTextureFile,
			MaterialCompanionTextures& textures)
		{
			// 見つからない画像は、無いまま（法線・ORM・発光を持たない素材の方が多いので、知らせない）。
			const auto load = [&colorTextureFile](const wchar_t* kind, TextureColorSpace colorSpace) {
				const std::filesystem::path file = FindCompanionTexture(colorTextureFile, kind);
				if (file.empty()) {
					return std::shared_ptr<TextureResource>{};
				}
				auto texture = Manager::TextureManager::Instance().Load(file, colorSpace);
				if (!texture) {
					const std::u8string name = file.filename().u8string();
					LogWarning("材質の画像を読み込めません（" + std::string(name.begin(), name.end()) + "）: " +
						Manager::TextureManager::Instance().GetLastError());
				}
				return texture;
			};
			textures.Normal = load(L"Normal", TextureColorSpace::Linear);
			textures.Orm = load(L"ORM", TextureColorSpace::Linear);
			textures.Emissive = load(L"Emissive", TextureColorSpace::Srgb);
		}

		std::int32_t BindCompanionTextures(const MaterialCompanionTextures* textures, bool useNormalMap, MaterialData& material)
		{
			std::int32_t bits = 0;
			const auto bind = [&bits](const std::shared_ptr<TextureResource>& texture, uint32_t slot, std::int32_t bit) {
				if (texture && texture->Bind(slot)) {
					bits |= bit;
				}
				else {
					TextureResource::Unbind(slot);
				}
			};
			static const MaterialCompanionTextures noTextures;
			const MaterialCompanionTextures& set = textures ? *textures : noTextures;
			static const std::shared_ptr<TextureResource> noTexture;
			bind(useNormalMap ? set.Normal : noTexture, 3, MaterialData::TextureNormalBit);
			bind(set.Orm, 4, MaterialData::TextureOrmBit);
			bind(set.Emissive, 5, MaterialData::TextureEmissiveBit);
			if (bits & MaterialData::TextureOrmBit) {
				material.Surface.x = 1.0f;
				material.Surface.y = 1.0f;
			}
			if (bits & MaterialData::TextureEmissiveBit) {
				material.Emission = Color(1.0f, 1.0f, 1.0f, 1.0f);
			}
			return bits;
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
