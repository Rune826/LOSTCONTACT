//! @file ModelManager.h
//! @brief モデルをファイルパスで共有し、重複読み込みを防ぐModelManager

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "../../Utility/NonCopyable.h"

namespace Engine {
	namespace Resource {
		class ModelResource;
		struct ModelVertex;
	}

	namespace Manager {
		//! モデルの正規化済みファイルパスを管理キーにして、同じGPUモデルの重複読み込みを防ぐ。
		//! @detail Managerと利用側がshared_ptrを共有するため、Unloadは利用中Resourceを強制破棄しない。
		class ModelManager : public NonCopyable {
		public:
			//! ModelManagerのただ1つのインスタンスを返す。
			//! @return ただ1つのModelManager
			static ModelManager& Instance()
			{
				static ModelManager instance;
				return instance;
			}

			//  モデルを読み込む。読み込み済みなら、同じ物を返す。
			//! @param [in] filePath モデルのファイルパス
			//! @return 読み込んだモデル。失敗した時はnullptr（理由はGetLastError）
			std::shared_ptr<Resource::ModelResource> Load(
				const std::filesystem::path& filePath);
			//  読み込み済みのモデルを返す。
			//! @param [in] filePath モデルのファイルパス
			//! @return 読み込み済みのモデル。読み込んでいなければnullptr
			std::shared_ptr<Resource::ModelResource> Get(
				const std::filesystem::path& filePath) const;
			//  プログラムで作った頂点・インデックスからモデルを作り、nameを管理キーにして共有する。
			//! @param [in] name     管理キーにする名前。同じnameが既にあれば、作り直さずにそれを返す（頂点は使わない）
			//! @param [in] vertices 頂点
			//! @param [in] indices  インデックス
			//! @return 作ったモデル。失敗した時はnullptr（理由はGetLastError）
			std::shared_ptr<Resource::ModelResource> CreateFromMeshData(
				const std::filesystem::path& name,
				const std::vector<Resource::ModelVertex>& vertices,
				const std::vector<uint32_t>& indices);

			//  モデルを読み込み済みかを返す。
			//! @param [in] filePath モデルのファイルパス（CreateFromMeshDataで作った物は、その名前）
			//! @retval true  読み込み済み
			//! @retval false 読み込んでいない
			bool Contains(const std::filesystem::path& filePath) const;
			//  モデルを共有の一覧から外す。
			//! @param [in] filePath モデルのファイルパス（CreateFromMeshDataで作った物は、その名前）
			void Unload(const std::filesystem::path& filePath);
			//  共有している全てのモデルを手放す。
			void Clear() noexcept;

			//! 共有しているモデルの数を返す。
			//! @return モデルの数
			std::size_t GetCount() const noexcept { return m_models.size(); }
			//! 直前に失敗した理由を返す。
			//! @return 失敗の理由。直前の読み込みが成功していれば空
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			//! Instance()からのみ作れるよう、コンストラクターを非公開にする。
			ModelManager() = default;

			//  ファイルパスから管理キーを作る。
			//! @param [in] filePath モデルのファイルパス
			//! @return 管理キー。表記の違う同一Windowsパスは同じキーになる
			static std::wstring CreateKey(const std::filesystem::path& filePath);

			//! モデルの一覧（キーはCreateKeyで作る）
			std::unordered_map<std::wstring, std::shared_ptr<Resource::ModelResource>> m_models;
			std::string m_lastError;	//!< 直前に失敗した理由
		};
	} // namespace Manager
} // namespace Engine
