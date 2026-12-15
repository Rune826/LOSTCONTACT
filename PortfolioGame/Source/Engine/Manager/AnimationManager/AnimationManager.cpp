//! @file AnimationManager.cpp
//! @brief AnimationManagerの実装

#include "AnimationManager.h"

#include "../../Utility/FrameProfiler/FrameProfiler.h"

#include "../../Resource/Animation/AnimationClipResource.h"
#include "../../Resource/Model/SkinnedModelResource/SkinnedModelResource.h"
#include "../../Utility/ResourcePath/ResourcePath.h"

namespace Engine {
	namespace Manager {
		//----------------------------------------------------------------------------
		//! スキンモデルを読み込む。読み込み済みなら、同じ物を返す。
		//! @detail 材質の画像の読み込みも含めて、起動時間の計測に載せる。失敗した物は一覧に残さない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! アニメーションクリップを読み込む。読み込み済みなら、同じ物を返す。
		//! @detail キーはLoadModelと同じ作り方。失敗した物は一覧に残さない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 読み込み済みのクリップを全て返す。
		//! @detail 順は決まっていない。読み込みが済んでいない（IsLoadedがfalseの）物は除く。
		//! シーンエディタが、確かめるモーションの一覧に使う。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 共有しているモデルとクリップを手放す。
		//! @detail Rendererを破棄する前に呼ぶ（スキンモデルがGPUバッファを持つ）。TextureManagerより先に呼ぶこと。
		//! 利用側がshared_ptrを持っている物は、強制破棄しない。
		//----------------------------------------------------------------------------
		void AnimationManager::Clear() noexcept
		{
			m_models.clear();
			m_clips.clear();
			m_lastError.clear();
		}
	} // namespace Manager
} // namespace Engine
