//! @file AnimationManager.h
//! @brief スキンモデルとアニメーションクリップをファイルパスで共有するAnimationManager

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "../../Utility/NonCopyable.h"

namespace Engine {
	namespace Resource {
		class AnimationClipResource;
		class SkinnedModelResource;
	}

	namespace Manager {
		//! 骨で動かすモデル（スキンモデル）と、その動き（アニメーションクリップ）を、ファイルパスをキーにして共有する。
		//! @detail 同じキャラクターが何体いても、メッシュ・骨・キーの読み込みは1回で済む。
		//! Managerと利用側がshared_ptrを共有するため、Clearは利用中Resourceを強制破棄しない。
		class AnimationManager : public NonCopyable {
		public:
			//! AnimationManagerのただ1つのインスタンスを返す。
			//! @return ただ1つのAnimationManager
			static AnimationManager& Instance()
			{
				static AnimationManager instance;
				return instance;
			}

			//  スキンモデルを読み込む。読み込み済みなら、同じ物を返す。
			//! @param [in] filePath モデルのファイルパス。書き方が違っても同じファイルなら同じ物を返す
			//! @return 読み込んだモデル。失敗した時はnullptr（理由はGetLastError）
			std::shared_ptr<Resource::SkinnedModelResource> LoadModel(
				const std::filesystem::path& filePath);
			//  アニメーションクリップを読み込む。読み込み済みなら、同じ物を返す。
			//! @param [in] filePath クリップのファイルパス。書き方が違っても同じファイルなら同じ物を返す
			//! @return 読み込んだクリップ。失敗した時はnullptr（理由はGetLastError）
			std::shared_ptr<Resource::AnimationClipResource> LoadClip(
				const std::filesystem::path& filePath);

			//  共有しているモデルとクリップを手放す。
			void Clear() noexcept;

			//  読み込み済みのクリップを全て返す。
			//! @return 読み込みに成功しているクリップの一覧（順は決まっていない）
			std::vector<std::shared_ptr<Resource::AnimationClipResource>> GetLoadedClips() const;

			//! 共有しているスキンモデルの数を返す。
			//! @return スキンモデルの数
			std::size_t GetModelCount() const noexcept { return m_models.size(); }
			//! 共有しているクリップの数を返す。
			//! @return クリップの数
			std::size_t GetClipCount() const noexcept { return m_clips.size(); }
			//! 直前の読み込みで失敗した理由を返す。
			//! @return 失敗の理由。直前の読み込みが成功していれば空
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			//! Instance()からのみ作れるよう、コンストラクターを非公開にする。
			AnimationManager() = default;

			//! スキンモデルの一覧（キーは正規化したファイルパス）
			std::unordered_map<std::wstring, std::shared_ptr<Resource::SkinnedModelResource>> m_models;
			//! クリップの一覧（キーは正規化したファイルパス）
			std::unordered_map<std::wstring, std::shared_ptr<Resource::AnimationClipResource>> m_clips;
			std::string m_lastError;	//!< 直前の読み込みで失敗した理由
		};
	} // namespace Manager
} // namespace Engine
