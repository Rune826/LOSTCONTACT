#include "AnimationManager.h"

#include "../../Utility/FrameProfiler/FrameProfiler.h"

#include "../../Resource/Animation/AnimationClipResource.h"
#include "../../Resource/Model/SkinnedModelResource/SkinnedModelResource.h"
#include "../../Utility/ResourcePath/ResourcePath.h"

namespace Engine {
	namespace Manager {
		std::shared_ptr<Resource::SkinnedModelResource> AnimationManager::LoadModel(
			const std::filesystem::path& filePath)
		{
			ScopedStartupTimer startupTimer("骨で動かすモデルの読み込み（材質の画像を含む）");
			if (filePath.empty()) {
				m_lastError = "スキンモデルのファイルパスが空です。";
				return nullptr;
			}

			// ほかのManagerと同じ作り方のキー（→ Utility/ResourcePath）。書き方が違っても同じファイルなら同じキーになる。
			const std::wstring key = MakeResourceKey(filePath);
			if (const auto found = m_models.find(key); found != m_models.end()) {
				m_lastError.clear();
				return found->second;
			}

			auto model = std::make_shared<Resource::SkinnedModelResource>();
			if (!model->Load(filePath)) {
				m_lastError = model->GetLastError();
				return nullptr;
			}
			m_models.emplace(key, model);
			m_lastError.clear();
			return model;
		}

		std::shared_ptr<Resource::AnimationClipResource> AnimationManager::LoadClip(
			const std::filesystem::path& filePath)
		{
			ScopedStartupTimer startupTimer("モーションの読み込み");
			if (filePath.empty()) {
				m_lastError = "アニメーションのファイルパスが空です。";
				return nullptr;
			}

			const std::wstring key = MakeResourceKey(filePath);
			if (const auto found = m_clips.find(key); found != m_clips.end()) {
				m_lastError.clear();
				return found->second;
			}

			auto clip = std::make_shared<Resource::AnimationClipResource>();
			if (!clip->Load(filePath)) {
				m_lastError = clip->GetLastError();
				return nullptr;
			}
			m_clips.emplace(key, clip);
			m_lastError.clear();
			return clip;
		}

		std::vector<std::shared_ptr<Resource::AnimationClipResource>> AnimationManager::GetLoadedClips() const
		{
			std::vector<std::shared_ptr<Resource::AnimationClipResource>> clips;
			clips.reserve(m_clips.size());
			for (const auto& [key, clip] : m_clips) {
				if (clip && clip->IsLoaded()) {
					clips.push_back(clip);
				}
			}
			return clips;
		}

		void AnimationManager::Clear() noexcept
		{
			m_models.clear();
			m_clips.clear();
			m_lastError.clear();
		}
	} // namespace Manager
} // namespace Engine
