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
		// 骨で動かすモデル（スキンモデル）と、その動き（アニメーションクリップ）を、ファイルパスをキーにして共有する。
		// 同じキャラクターが何体いても、メッシュ・骨・キーの読み込みは1回で済む。
		// Managerと利用側がshared_ptrを共有するため、Clearは利用中Resourceを強制破棄しない。
		class AnimationManager : public NonCopyable {
		public:
			static AnimationManager& Instance()
			{
				static AnimationManager instance;
				return instance;
			}

			std::shared_ptr<Resource::SkinnedModelResource> LoadModel(
				const std::filesystem::path& filePath);
			std::shared_ptr<Resource::AnimationClipResource> LoadClip(
				const std::filesystem::path& filePath);

			// Rendererを破棄する前に呼ぶ（スキンモデルがGPUバッファを持つ）。TextureManagerより先に呼ぶこと。
			void Clear() noexcept;

			// 読み込み済みのクリップを全て返す（順は決まっていない）。シーンエディタが、確かめるモーションの一覧に使う。
			std::vector<std::shared_ptr<Resource::AnimationClipResource>> GetLoadedClips() const;

			std::size_t GetModelCount() const noexcept { return m_models.size(); }
			std::size_t GetClipCount() const noexcept { return m_clips.size(); }
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			AnimationManager() = default;

			std::unordered_map<std::wstring, std::shared_ptr<Resource::SkinnedModelResource>> m_models;
			std::unordered_map<std::wstring, std::shared_ptr<Resource::AnimationClipResource>> m_clips;
			std::string m_lastError;
		};
	} // namespace Manager
} // namespace Engine
