//! @file ModelResource.cpp
//! @brief ModelResourceと、材質の画像を扱う共通の関数の実装

#include "ModelResource.h"

#include <cstddef>
#include <limits>
#include <sstream>

#include "AssetBinaryFormat.h"
#include "AssetBinaryLoader/AssetBinaryLoader.h"
#include "../Texture/TextureResource.h"
#include "../../Manager/TextureManager/TextureManager.h"
#include "../../Renderer/Renderer.h"
#include "../../Utility/Debug/Debug.h"
#include "../../Utility/ResourcePath/ResourcePath.h"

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

			//----------------------------------------------------------------------------
			//! float 4つ（RGBA）の配列を色にする。
			//! @param [in] values R・G・B・Aの順の4つの値
			//! @return 色
			//----------------------------------------------------------------------------
			Color ToColor(const float values[4]) noexcept
			{
				return Color(values[0], values[1], values[2], values[3]);
			}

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
		//! モデルを読み込み、頂点・インデックスバッファと全体境界を作成する。
		//! @detail 今まで：ここでAssimpを呼び、FBX・OBJを解析して頂点・材質へ変換していた（起動のたびに行っていた）。
		//! 変更後：解析は変換ツール（Tools/AssetConverter）がビルドの時に済ませる。ここでは、変換後のファイルを丸ごと読み、
		//! 中に入っている頂点・インデックスを、そのままGPU Bufferにする。
		//! Rendererの初期化前・壊れたファイル・メッシュが1つも無い時は失敗にし、理由をm_lastErrorへ入れる。
		//----------------------------------------------------------------------------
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

				// 材質が色の画像を指していて、そのファイルが Textures/（またはモデルと同じフォルダ）にあれば読み込む。
				// 見つからない時は、材質の色だけで描く（画像を同梱していないモデルもあるので、知らせない）。
				// 材質の拡散色はここでは変えない（画像を貼る時に白にするのは、ModelRenderer::Draw）。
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

		//----------------------------------------------------------------------------
		//! プログラムで作った頂点・インデックス（三角形リスト）から、既定マテリアル1つのモデルを作る。
		//! @detail 境界は、渡した頂点から求める。インデックスが3の倍数でない・頂点の数を超える時は失敗にする。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 頂点・インデックスから変更しないGPU Bufferを作り、メッシュとして追加する。
		//! @detail 変換後のファイルから読んだ中身を、写さずにそのまま渡せるよう、ポインターで受け取る。
		//! 空の時と、GPUバッファの大きさ（UINT）に収まらない時は失敗にする。失敗時はm_lastErrorを設定する。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! ModelVertexのメモリ配置をGPUへ伝える入力レイアウトを返す。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! メッシュ・材質・画像・境界を捨てる。
		//! @detail ファイルのパスと失敗の理由は残す。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 材質の色の画像を返す。
		//! @detail モデルファイルの材質が画像を指していて、モデルと同じフォルダの Textures/（またはモデルと同じフォルダ）に
		//! 同じ名前のファイルがあった時だけ入る。部品ごとに違う画像を貼ったモデル（モジュール式のキットなど）で使う。
		//----------------------------------------------------------------------------
		const std::shared_ptr<TextureResource>& ModelResource::GetDiffuseTexture(uint32_t materialIndex) const noexcept
		{
			if (materialIndex < m_diffuseTextures.size()) {
				return m_diffuseTextures[materialIndex];
			}
			static const std::shared_ptr<TextureResource> noTexture;
			return noTexture;
		}

		//----------------------------------------------------------------------------
		//! 色の画像に添える画像（法線・ORM・発光）を返す。
		//----------------------------------------------------------------------------
		const MaterialCompanionTextures& ModelResource::GetCompanionTextures(uint32_t materialIndex) const noexcept
		{
			if (materialIndex < m_companionTextures.size()) {
				return m_companionTextures[materialIndex];
			}
			static const MaterialCompanionTextures noTextures;
			return noTextures;
		}

		//----------------------------------------------------------------------------
		//! 色の画像の名前から、隣の法線・ORM・発光の画像を探して読む（→ FindCompanionTexture）。
		//! @detail 法線・ORMは色の空間を変えずに（Linear）、発光はsRGBとして読む。
		//! 見つかったのに読めなかった画像だけ、警告を出す。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 法線・ORM・発光の画像を t3〜t5 へ貼り、無い物は外す。
		//! @detail materialは、この描画へ送る材質の写し。画像の値をそのまま使うよう、ORMを貼った時は金属・粗さを1に、
		//! 発光の画像を貼った時は発光の色を白にする（材質の値は、画像に掛ける倍率）。貼った時にだけ変えるので、
		//! 画像を貼らない描き方（texturesがnullptr）では、材質の元の値のまま描かれる。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 材質を返す。
		//! @detail 範囲外の場合は、必ず存在する既定マテリアル（関数の中のstaticの物）を返す。
		//----------------------------------------------------------------------------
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
