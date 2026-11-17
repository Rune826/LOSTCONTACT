#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <d3d11.h>
#include <wrl/client.h>

#include "../Material/MaterialResource.h"
#include "../../Utility/CommonTypes.h"

namespace Engine {
	namespace Resource {
		class TextureResource;

		// 材質の色の画像に添える画像（無ければnullptr）。物理ベースの光の計算に使う。
		struct MaterialCompanionTextures {
			std::shared_ptr<TextureResource> Normal;	// t3 法線（接線の空間。OpenGL式＝緑が上向き）
			std::shared_ptr<TextureResource> Orm;		// t4 R 遮蔽・G 粗さ・B 金属
			std::shared_ptr<TextureResource> Emissive;	// t5 発光の色
		};

		// 色の画像の名前から、隣の法線・ORM・発光の画像を探して読む（→ FindCompanionTexture）。
		void LoadCompanionTextures(
			const std::filesystem::path& colorTextureFile,
			MaterialCompanionTextures& textures);

		// 法線・ORM・発光の画像を t3〜t5 へ貼り、無い物は外す。texturesがnullptrなら全部外す。
		// useNormalMapがfalseなら、法線の画像は貼らない（描画設定）。貼った画像のビット（MaterialData::Texture*Bit）を返す。
		// materialは、この描画へ送る材質の写し。画像の値をそのまま使うよう、ORMを貼った時は金属・粗さを1に、
		// 発光の画像を貼った時は発光の色を白にする（材質の値は、画像に掛ける倍率）。貼った時にだけ変えるので、
		// 画像を貼らない描き方（TextureRendererの画像で上書きした物）では、材質の元の値のまま描かれる。
		std::int32_t BindCompanionTextures(const MaterialCompanionTextures* textures, bool useNormalMap, MaterialData& material);

		// GPUへ送る静的モデル用の頂点データ。
		// std::stringなどはGPUで扱えないため、数値データだけを持たせる。
		struct ModelVertex {
			Vector3 Position = Vector3::Zero;
			Vector3 Normal = Vector3::UnitY;
			Vector2 TexCoord = Vector2::Zero;
			// xyz: 画像の横（U）が増える向き。w: 縦（V）が増える向きが法線×接線と同じなら1、逆なら-1。法線の画像を使うのに要る。
			Vector4 Tangent = Vector4(1.0f, 0.0f, 0.0f, 1.0f);
		};

		// モデルファイルのメッシュ1つから作成したGPU描画データ。MaterialIndexで材質一覧と対応付ける。
		struct ModelMesh {
			Microsoft::WRL::ComPtr<ID3D11Buffer> VertexBuffer;
			Microsoft::WRL::ComPtr<ID3D11Buffer> IndexBuffer;
			uint32_t IndexCount = 0;
			uint32_t MaterialIndex = 0;
		};

		// Transform適用前のモデル全体を包む、ローカル座標の境界箱。
		struct ModelBounds {
			Vector3 Min = Vector3::Zero;
			Vector3 Max = Vector3::Zero;
			Vector3 Center = Vector3::Zero;
			Vector3 Size = Vector3::Zero;
		};

		// 静的モデルを読み込み、描画用GPUバッファを保持する。
		// 読むのは、変換ツール（Tools/AssetConverter）がFBX・OBJから作った自前形式のファイル（→ AssetBinaryFormat.h）。
		// GameObjectの位置・透明度・Textureなど、描画個体ごとの状態は保持しない。
		class ModelResource {
		public:
			ModelResource() = default;
			~ModelResource() = default;

			ModelResource(const ModelResource&) = delete;
			ModelResource& operator=(const ModelResource&) = delete;

			// モデルを読み込み、頂点・インデックスバッファと全体境界を作成する。
			// filePathは元のファイル（FBX・OBJ）のパス。実際に開くのは、それに .pgmdl を足した変換後のファイル。
			bool Load(const std::filesystem::path& filePath);
			// プログラムで作った頂点・インデックス（三角形リスト）から、既定マテリアル1つのモデルを作る。
			// nameはファイルの代わりに管理と表示へ使う名前（ディスク上には無くてよい）。
			bool CreateFromMeshData(
				const std::filesystem::path& name,
				const std::vector<ModelVertex>& vertices,
				const std::vector<uint32_t>& indices);
			void Unload() noexcept;

			bool IsLoaded() const noexcept { return !m_meshes.empty(); }
			const std::filesystem::path& GetFilePath() const noexcept { return m_filePath; }
			const std::string& GetLastError() const noexcept { return m_lastError; }
			const std::vector<ModelMesh>& GetMeshes() const noexcept { return m_meshes; }
			bool HasBounds() const noexcept { return m_hasBounds; }
			const ModelBounds& GetBounds() const noexcept { return m_bounds; }

			// ModelVertexのメモリ配置をGPUへ伝える入力レイアウトを返す。
			static const std::vector<D3D11_INPUT_ELEMENT_DESC>& GetInputLayout() noexcept;

			// 範囲外の場合は、必ず存在する既定マテリアルを返す。
			const MaterialResource& GetMaterial(uint32_t materialIndex) const noexcept;
			uint32_t GetMaterialCount() const noexcept { return static_cast<uint32_t>(m_materials.size()); }
			// 材質の色の画像。モデルファイルの材質が画像を指していて、モデルと同じフォルダの Textures/（またはモデルと同じフォルダ）に
			// 同じ名前のファイルがあった時だけ入る。無ければnullptr。部品ごとに違う画像を貼ったモデル（モジュール式のキットなど）で使う。
			const std::shared_ptr<TextureResource>& GetDiffuseTexture(uint32_t materialIndex) const noexcept;
			// 色の画像に添える画像（法線・ORM・発光）。範囲外は、全部nullptrの物。
			const MaterialCompanionTextures& GetCompanionTextures(uint32_t materialIndex) const noexcept;

		private:
			// 頂点・インデックスから変更しないGPU Bufferを作り、メッシュとして追加する。失敗時はm_lastErrorを設定する。
			// verticesはModelVertexがvertexCount個、indicesはuint32_tがindexCount個並んだ領域
			// （変換後のファイルから読んだ中身を、写さずにそのまま渡せるよう、ポインターで受け取る）。
			bool AddMesh(
				ID3D11Device* device,
				const void* vertices,
				std::size_t vertexCount,
				const void* indices,
				std::size_t indexCount,
				uint32_t materialIndex);

			std::filesystem::path m_filePath;	// 読み込んだモデルのファイルパス
			std::string m_lastError;			// 最後に発生したエラーの内容
			std::vector<ModelMesh> m_meshes;	// モデルのメッシュ情報
			std::vector<MaterialResource> m_materials;	// モデルのマテリアル情報
			std::vector<std::shared_ptr<TextureResource>> m_diffuseTextures;	// 材質ごとの色の画像（無ければnullptr）。m_materialsと同じ並び
			std::vector<MaterialCompanionTextures> m_companionTextures;		// 材質ごとの法線・ORM・発光の画像。m_materialsと同じ並び
			ModelBounds m_bounds;				// 全メッシュを包むローカル境界
			bool m_hasBounds = false;
		};
	} // namespace Resource
} // namespace Engine
