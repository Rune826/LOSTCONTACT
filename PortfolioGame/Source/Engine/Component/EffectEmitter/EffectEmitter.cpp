//! @file EffectEmitter.cpp
//! @brief EffectEmitterコンポーネントの実装

#include "EffectEmitter.h"

#include <utility>

#include "../Transform/Transform.h"
#include "../../GameObject/GameObject.h"
#include "../../Manager/EffectManager/EffectManager.h"
#include "../../Utility/Debug/Debug.h"

namespace Engine {
	namespace Component {
		//----------------------------------------------------------------------------
		//! 粒子の定義ファイルと上書き値を指定して作る。
		//! @detail 定義の読み込みとEffectManagerへの登録は、Initで行う。
		//----------------------------------------------------------------------------
		EffectEmitter::EffectEmitter(
			std::filesystem::path definitionPath,
			Resource::EffectEmitterOverrides overrides,
			bool playOnInit)
			: m_definitionPath(std::move(definitionPath)),
			  m_overrides(std::move(overrides)),
			  m_playOnInit(playOnInit)
		{
		}

		//----------------------------------------------------------------------------
		//! 粒子の定義を読み込んでEffectManagerへ登録し、指定があれば再生を始める。
		//! @detail 同じGameObjectにTransformが無ければ足す。読み込みか登録に失敗したら、エラーを出して何も出さない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 登録した粒子を、EffectManagerに描かせる。
		//----------------------------------------------------------------------------
		void EffectEmitter::Draw()
		{
			// 描画はTransparentパスでManagerへ委譲し、GPU状態を一元管理する。
			if (m_handle != 0 && IsActive()) {
				Manager::EffectManager::Instance().DrawEmitter(m_handle);
			}
		}

		//----------------------------------------------------------------------------
		//! EffectManagerへの登録と粒子を解放し、読み込んだ定義を手放す。
		//----------------------------------------------------------------------------
		void EffectEmitter::Uninit()
		{
			// Component破棄時に登録と粒子を解放し、Transformの参照を残さない。
			if (m_handle != 0) {
				Manager::EffectManager::Instance().ReleaseEmitter(m_handle);
				m_handle = 0;
			}
			m_resource.reset();
		}

		//----------------------------------------------------------------------------
		//! 既存の粒子を消し、定義の先頭から再生する。
		//! @detail 一度に出す方式の定義は、ここで粒子を出し切り、それ以上は出さない。未登録なら何もしない。
		//----------------------------------------------------------------------------
		void EffectEmitter::Play()
		{
			if (m_handle != 0) {
				Manager::EffectManager::Instance().Play(m_handle);
			}
		}

		//----------------------------------------------------------------------------
		//! 新しい粒子の発生だけを止める。
		//! @detail 出ている粒子は消さない。未登録なら何もしない。
		//----------------------------------------------------------------------------
		void EffectEmitter::Stop() noexcept
		{
			if (m_handle != 0) {
				Manager::EffectManager::Instance().Stop(m_handle);
			}
		}

		//----------------------------------------------------------------------------
		//! 再生中かを返す。
		//! @detail 粒子を出すのを止めた後も、出た粒子が残っている間は再生中とみなす。
		//----------------------------------------------------------------------------
		bool EffectEmitter::IsPlaying() const noexcept
		{
			return m_handle != 0 && Manager::EffectManager::Instance().IsPlaying(m_handle);
		}

		//----------------------------------------------------------------------------
		//! 指定した項目だけJSON定義を置き換え、以後に発生する粒子へ適用する。
		//! @detail 今までの上書き値は、渡した物にまるごと入れ替わる。出ている粒子は変わらない。
		//----------------------------------------------------------------------------
		void EffectEmitter::SetOverrides(const Resource::EffectEmitterOverrides& overrides)
		{
			m_overrides = overrides;
			ApplyOverrides();
		}

		//----------------------------------------------------------------------------
		//! 一度に出す粒子の数を上書きする。
		//----------------------------------------------------------------------------
		void EffectEmitter::SetBurstCount(std::size_t count)
		{
			m_overrides.BurstCount = count;
			ApplyOverrides();
		}

		//----------------------------------------------------------------------------
		//! 粒子を出す間隔を上書きする。
		//----------------------------------------------------------------------------
		void EffectEmitter::SetEmissionInterval(float seconds)
		{
			m_overrides.EmissionInterval = seconds;
			ApplyOverrides();
		}

		//----------------------------------------------------------------------------
		//! 粒子の寿命の範囲を上書きする。
		//----------------------------------------------------------------------------
		void EffectEmitter::SetLifetimeRange(const Resource::EffectFloatRange& range)
		{
			m_overrides.Lifetime = range;
			ApplyOverrides();
		}

		//----------------------------------------------------------------------------
		//! 粒子を出す箱の範囲を上書きする。
		//----------------------------------------------------------------------------
		void EffectEmitter::SetSpawnBox(const Resource::EffectVector3Range& box)
		{
			m_overrides.SpawnBox = box;
			ApplyOverrides();
		}

		//----------------------------------------------------------------------------
		//! 粒子の初速の範囲を上書きする。
		//----------------------------------------------------------------------------
		void EffectEmitter::SetVelocityRange(const Resource::EffectVector3Range& range)
		{
			m_overrides.Velocity = range;
			ApplyOverrides();
		}

		//----------------------------------------------------------------------------
		//! 出た時の粒子の大きさの範囲を上書きする。
		//----------------------------------------------------------------------------
		void EffectEmitter::SetStartSizeRange(const Resource::EffectFloatRange& range)
		{
			m_overrides.StartSize = range;
			ApplyOverrides();
		}

		//----------------------------------------------------------------------------
		//! 消える時の粒子の大きさの範囲を上書きする。
		//----------------------------------------------------------------------------
		void EffectEmitter::SetEndSizeRange(const Resource::EffectFloatRange& range)
		{
			m_overrides.EndSize = range;
			ApplyOverrides();
		}

		//----------------------------------------------------------------------------
		//! 出た時の粒子の色の範囲を上書きする。
		//----------------------------------------------------------------------------
		void EffectEmitter::SetStartColorRange(const Resource::EffectColorRange& range)
		{
			m_overrides.StartColor = range;
			ApplyOverrides();
		}

		//----------------------------------------------------------------------------
		//! 消える時の粒子の色の範囲を上書きする。
		//----------------------------------------------------------------------------
		void EffectEmitter::SetEndColorRange(const Resource::EffectColorRange& range)
		{
			m_overrides.EndColor = range;
			ApplyOverrides();
		}

		//----------------------------------------------------------------------------
		//! 今の上書き値をEffectManagerへ渡す。
		//! @detail 未登録（Initより前・登録に失敗した時）は渡さない。Initで登録する時に、その時の上書き値を渡す。
		//----------------------------------------------------------------------------
		void EffectEmitter::ApplyOverrides()
		{
			if (m_handle != 0) {
				Manager::EffectManager::Instance().SetOverrides(m_handle, m_overrides);
			}
		}
	} // namespace Component
} // namespace Engine
