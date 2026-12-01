#include "EffectEmitter.h"

#include <utility>

#include "../Transform/Transform.h"
#include "../../GameObject/GameObject.h"
#include "../../Manager/EffectManager/EffectManager.h"
#include "../../Utility/Debug/Debug.h"

namespace Engine {
	namespace Component {
		EffectEmitter::EffectEmitter(
			std::filesystem::path definitionPath,
			Resource::EffectEmitterOverrides overrides,
			bool playOnInit)
			: m_definitionPath(std::move(definitionPath)),
			  m_overrides(std::move(overrides)),
			  m_playOnInit(playOnInit)
		{
		}

		void EffectEmitter::Init()
		{
			// OwnerとRendererの準備後に定義をロードし、指定があれば登録直後に自動再生する。
			if (!m_owner) {
				LogError("EffectEmitterにOwnerが設定されていません。");
				return;
			}

			Transform* transform = m_owner->GetComponent<Transform>();
			if (!transform) {
				transform = m_owner->AddComponent<Transform>();
			}

			m_resource = Manager::EffectManager::Instance().Load(m_definitionPath);
			if (!m_resource) {
				LogError(std::string("Effect定義の読み込みに失敗しました: ") +
					Manager::EffectManager::Instance().GetLastError());
				return;
			}

			m_handle = Manager::EffectManager::Instance().RegisterEmitter(
				m_resource,
				this,
				transform,
				m_overrides);
			if (m_handle == 0) {
				m_resource.reset();
				LogError("EffectEmitterをEffectManagerへ登録できませんでした。");
				return;
			}

			if (m_playOnInit) {
				Play();
			}
		}

		void EffectEmitter::Draw()
		{
			// 描画はTransparentパスでManagerへ委譲し、GPU状態を一元管理する。
			if (m_handle != 0 && IsActive()) {
				Manager::EffectManager::Instance().DrawEmitter(m_handle);
			}
		}

		void EffectEmitter::Uninit()
		{
			// Component破棄時に登録と粒子を解放し、Transformの参照を残さない。
			if (m_handle != 0) {
				Manager::EffectManager::Instance().ReleaseEmitter(m_handle);
				m_handle = 0;
			}
			m_resource.reset();
		}

		void EffectEmitter::Play()
		{
			if (m_handle != 0) {
				Manager::EffectManager::Instance().Play(m_handle);
			}
		}

		void EffectEmitter::Stop() noexcept
		{
			if (m_handle != 0) {
				Manager::EffectManager::Instance().Stop(m_handle);
			}
		}

		bool EffectEmitter::IsPlaying() const noexcept
		{
			return m_handle != 0 && Manager::EffectManager::Instance().IsPlaying(m_handle);
		}

		void EffectEmitter::SetOverrides(const Resource::EffectEmitterOverrides& overrides)
		{
			m_overrides = overrides;
			ApplyOverrides();
		}

		void EffectEmitter::SetBurstCount(std::size_t count)
		{
			m_overrides.BurstCount = count;
			ApplyOverrides();
		}

		void EffectEmitter::SetEmissionInterval(float seconds)
		{
			m_overrides.EmissionInterval = seconds;
			ApplyOverrides();
		}

		void EffectEmitter::SetLifetimeRange(const Resource::EffectFloatRange& range)
		{
			m_overrides.Lifetime = range;
			ApplyOverrides();
		}

		void EffectEmitter::SetSpawnBox(const Resource::EffectVector3Range& box)
		{
			m_overrides.SpawnBox = box;
			ApplyOverrides();
		}

		void EffectEmitter::SetVelocityRange(const Resource::EffectVector3Range& range)
		{
			m_overrides.Velocity = range;
			ApplyOverrides();
		}

		void EffectEmitter::SetStartSizeRange(const Resource::EffectFloatRange& range)
		{
			m_overrides.StartSize = range;
			ApplyOverrides();
		}

		void EffectEmitter::SetEndSizeRange(const Resource::EffectFloatRange& range)
		{
			m_overrides.EndSize = range;
			ApplyOverrides();
		}

		void EffectEmitter::SetStartColorRange(const Resource::EffectColorRange& range)
		{
			m_overrides.StartColor = range;
			ApplyOverrides();
		}

		void EffectEmitter::SetEndColorRange(const Resource::EffectColorRange& range)
		{
			m_overrides.EndColor = range;
			ApplyOverrides();
		}

		void EffectEmitter::ApplyOverrides()
		{
			if (m_handle != 0) {
				Manager::EffectManager::Instance().SetOverrides(m_handle, m_overrides);
			}
		}
	} // namespace Component
} // namespace Engine
