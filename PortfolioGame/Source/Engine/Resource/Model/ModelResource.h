//! @file ModelResource.h
//! @brief 静的モデル（頂点・材質・GPUバッファ）を持つModelResourceと、材質の画像を扱う共通の関数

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

		//! 材質の色の画像に添える画像（無ければnullptr）。物理ベースの光の計算に使う。
		struct MaterialCompanionTextures {
			std::shared_ptr<TextureResource> Normal;	//!< t3 法線（接線の空間。OpenGL式＝緑が上向き）
			std::shared_ptr<TextureResource> Orm;		//!< t4 R 遮蔽・G 粗さ・B 金属
			std::shared_ptr<TextureResource> Emissive;	//!< t5 発光の色
		};

		//  色の画像の名前から、隣の法線・ORM・発光の画像を探して読む（→ FindCompanionTexture）。
		//! @param [in]  colorTextureFile 色の画像のパス
		//! @param [out] textures         読んだ画像。見つからない・読めない物はnullptr
		void LoadCompanionTextures(
			const std::filesystem::path& colorTextureFile,
			MaterialCompanionTextures& textures);

		//  法線・ORM・発光の画像を t3〜t5 へ貼り、無い物は外す。
		//! @param [in]     textures     貼る画像。nullptrなら全部外す
		//! @param [in]     useNormalMap falseなら、法線の画像は貼らない（描画設定）
		//! @param [in,out] material     この描画へ送る材質の写し。貼った画像に合わせて金属・粗さ・発光の色を書き換える
		//! @return 貼った画像のビット（`MaterialData::Texture*Bit`）
		std::int32_t BindCompanionTextures(const MaterialCompanionTextures* textures, bool useNormalMap, MaterialData& material);

		//! GPUへ送る静的モデル用の頂点データ。
		//! @detail std::stringなどはGPUで扱えないため、数値データだけを持たせる。
		struct ModelVertex {
			Vector3 Position = Vector3::Zero;	//!< 位置
			Vector3 Normal = Vector3::UnitY;	//!< 法線
			Vector2 TexCoord = Vector2::Zero;	//!< 画像の座標（U・V）
			//! 接線。法線の画像を使うのに要る。
			//! @detail xyz: 画像の横（U）が増える向き。w: 縦（V）が増える向きが法線×接線と同じなら1、逆なら-1。
			Vector4 Tangent = Vector4(1.0f, 0.0f, 0.0f, 1.0f);
		};

		//! モデルファイルのメッシュ1つから作成したGPU描画データ。MaterialIndexで材質一覧と対応付ける。
		struct ModelMesh {
			Microsoft::WRL::ComPtr<ID3D11Buffer> VertexBuffer;	//!< 頂点バッファ
			Microsoft::WRL::ComPtr<ID3D11Buffer> IndexBuffer;	//!< インデックスバッファ（uint32_t。三角形リスト）
			uint32_t IndexCount = 0;							//!< インデックスの数
			uint32_t MaterialIndex = 0;							//!< 使う材質の番号
		};

		//! Transform適用前のモデル全体を包む、ローカル座標の境界箱。
		struct ModelBounds {
			Vector3 Min = Vector3::Zero;		//!< 最小の角
			Vector3 Max = Vector3::Zero;		//!< 最大の角
			Vector3 Center = Vector3::Zero;		//!< 中心
			Vector3 Size = Vector3::Zero;		//!< 大きさ（Max - Min）
		};

		//! 静的モデルを読み込み、描画用GPUバッファを保持する。
		//! @detail 読むのは、変換ツール（Tools/AssetConverter）がFBX・OBJから作った自前形式のファイル（→ AssetBinaryFormat.h）。
		//! GameObjectの位置・透明度・Textureなど、描画個体ごとの状態は保持しない。
		class ModelResource {
		public:
			ModelResource() = default;
			~ModelResource() = default;

			ModelResource(const ModelResource&) = delete;
			ModelResource& operator=(const ModelResource&) = delete;

			//  モデルを読み込み、頂点・インデックスバッファと全体境界を作成する。
			//! @param [in] filePath 元のファイル（FBX・OBJ）のパス。実際に開くのは、それに .pgmdl を足した変換後のファイル
			//! @retval true  読み込めた
			//! @retval false 読み込めなかった。理由はGetLastErrorで分かる
			bool Load(const std::filesystem::path& filePath);
			//  プログラムで作った頂点・インデックス（三角形リスト）から、既定マテリアル1つのモデルを作る。
			//! @param [in] name     ファイルの代わりに管理と表示へ使う名前（ディスク上には無くてよい）
			//! @param [in] vertices 頂点。空ではいけない
			//! @param [in] indices  インデックス（三角形リスト）。数は3の倍数で、どれも頂点の数より小さい事
			//! @retval true  作れた
			//! @retval false 作れなかった。理由はGetLastErrorで分かる
			bool CreateFromMeshData(
				const std::filesystem::path& name,
				const std::vector<ModelVertex>& vertices,
				const std::vector<uint32_t>& indices);
			//  メッシュ・材質・画像・境界を捨てる。
			void Unload() noexcept;

			//! 読み込み済みかを返す。
			//! @retval true  メッシュを1つ以上持っている
			//! @retval false 読み込んでいない
			bool IsLoaded() const noexcept { return !m_meshes.empty(); }
			//! 元のファイル（FBX・OBJ）のパスを返す。
			//! @return 元のファイルのパス。CreateFromMeshDataで作った物は、渡した名前
			const std::filesystem::path& GetFilePath() const noexcept { return m_filePath; }
			//! 最後に失敗した理由を返す。
			//! @return 失敗の理由。成功した後は空
			const std::string& GetLastError() const noexcept { return m_lastError; }
			//! メッシュの一覧を返す。
			//! @return メッシュの一覧
			const std::vector<ModelMesh>& GetMeshes() const noexcept { return m_meshes; }
			//! 境界を持っているかを返す。
			//! @retval true  GetBoundsが使える
			//! @retval false 読み込んでいない
			bool HasBounds() const noexcept { return m_hasBounds; }
			//! 全メッシュを包むローカル境界を返す。
			//! @detail Colliderの自動フィットで使う。
			//! @return ローカル境界
			const ModelBounds& GetBounds() const noexcept { return m_bounds; }

			//  ModelVertexのメモリ配置をGPUへ伝える入力レイアウトを返す。
			//! @return 入力レイアウト
			static const std::vector<D3D11_INPUT_ELEMENT_DESC>& GetInputLayout() noexcept;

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

		private:
			//  頂点・インデックスから変更しないGPU Bufferを作り、メッシュとして追加する。
			//! @param [in] device        バッファを作るデバイス
			//! @param [in] vertices      ModelVertexがvertexCount個並んだ領域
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

			std::filesystem::path m_filePath;	//!< 読み込んだモデルのファイルパス
			std::string m_lastError;			//!< 最後に発生したエラーの内容
			std::vector<ModelMesh> m_meshes;	//!< モデルのメッシュ情報
			std::vector<MaterialResource> m_materials;	//!< モデルのマテリアル情報
			//! 材質ごとの色の画像（無ければnullptr）。m_materialsと同じ並び
			std::vector<std::shared_ptr<TextureResource>> m_diffuseTextures;
			std::vector<MaterialCompanionTextures> m_companionTextures;		//!< 材質ごとの法線・ORM・発光の画像。m_materialsと同じ並び
			ModelBounds m_bounds;				//!< 全メッシュを包むローカル境界
			bool m_hasBounds = false;			//!< m_boundsが使えるか
		};
	} // namespace Resource
} // namespace Engine
