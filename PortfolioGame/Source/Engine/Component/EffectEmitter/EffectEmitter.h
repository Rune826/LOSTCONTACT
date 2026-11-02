#pragma once

#include <filesystem>

#include "../Component.h"
#include "../../Resource/Effect/EffectResource.h"
#include "../../Manager/EffectManager/EffectManager.h"

namespace Engine {
	namespace Component {
		// JSON定義の粒子EmitterをGameObjectへ追加する再利用Component。
		class EffectEmitter final : public Component {
		public:
			// playOnInit=falseにすると、登録だけ済ませてPlay()の呼び出しまで粒子を出さない。
			explicit EffectEmitter(
				std::filesystem::path definitionPath,
				Resource::EffectEmitterOverrides overrides = {},
				bool playOnInit = true);

			void Init() override;
			void Draw() override;
			void Uninit() override;
			RenderPass GetRenderPass() const noexcept override { return RenderPass::Transparent; }

			// 再生は既存粒子を消して定義の先頭から始め、停止は新規発生だけを止める。
			void Play();
			void Stop() noexcept;
			bool IsPlaying() const noexcept;

			// 指定した項目だけJSON定義を置き換え、以後に発生する粒子へ適用する。
			void SetOverrides(const Resource::EffectEmitterOverrides& overrides);
			void SetBurstCount(std::size_t count);
			void SetEmissionInterval(float seconds);
			void SetLifetimeRange(const Resource::EffectFloatRange& range);
			void SetSpawnBox(const Resource::EffectVector3Range& box);
			void SetVelocityRange(const Resource::EffectVector3Range& range);
			void SetStartSizeRange(const Resource::EffectFloatRange& range);
			void SetEndSizeRange(const Resource::EffectFloatRange& range);
			void SetStartColorRange(const Resource::EffectColorRange& range);
			void SetEndColorRange(const Resource::EffectColorRange& range);

			const std::filesystem::path& GetDefinitionPath() const noexcept { return m_definitionPath; }

		private:
			void ApplyOverrides();

			std::filesystem::path m_definitionPath;
			Resource::EffectEmitterOverrides m_overrides;
			std::shared_ptr<Resource::EffectResource> m_resource;
			Manager::EffectManager::EmitterHandle m_handle = 0;
			bool m_playOnInit = true;
		};
	} // namespace Component
} // namespace Engine
