//! @file EffectManager.cpp
//! @brief EffectManagerの実装

#include "EffectManager.h"
#include "../../Utility/ResourcePath/ResourcePath.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwctype>
#include <limits>
#include <random>
#include <system_error>
#include <vector>

#include "../../Component/Component.h"
#include "../../Component/Transform/Transform.h"
#include "../../Renderer/Renderer.h"
#include "../../Resource/Shader/ShaderResource.h"
#include "../../Resource/Texture/TextureResource.h"
#include "../ShaderManager/ShaderManager.h"

namespace Engine {
	namespace Manager {
		namespace {
			//! 粒子を描くシェーダーを、ShaderManagerで共有する時のキー。
			constexpr const char* EffectShaderKey = "__engine_builtin_effect_billboard";
			//! 粒子を描くシェーダーのファイルパス。
			constexpr const char* EffectShaderPath = "Shaders/Builtin/EffectBillboard.hlsl";
			//! 1つの発生口（または持ち主の居ない粒子の1つの定義）が持てる粒子の数の上限。
			constexpr std::size_t MaximumParticleCount = 4096;

			//! 粒子の板の1頂点。
			struct EffectVertex {
				DirectX::XMFLOAT3 Center;	//!< 粒子の中心（ワールド）
				DirectX::XMFLOAT2 Corner;	//!< 板の角（-0.5～0.5）
				DirectX::XMFLOAT2 TexCoord;	//!< 画像の座標
				DirectX::XMFLOAT4 Color;	//!< 色
				float Size;					//!< 板の大きさ
				DirectX::XMFLOAT3 Axis;		//!< 板を伸ばす向きと長さの半分（ワールド）。0なら四角い板
				float Intensity;			//!< 明るさの倍率（定義の値）
			};

			//----------------------------------------------------------------------------
			//! upを+Yとする回転を作る（発生箱と速さを、面の向きなどへ回す）。
			//! @param [in] up +Yを向ける向き。長さは問わない
			//! @return 回転の行列。upの長さがほぼ0なら回転なし
			//----------------------------------------------------------------------------
			Matrix4x4 MakeUpBasis(const Vector3& up)
			{
				Vector3 y = up;
				if (y.LengthSquared() < 1.0e-8f) {
					return Matrix4x4::Identity;
				}
				y.Normalize();
				const Vector3 reference = std::abs(y.y) < 0.99f ? Vector3::UnitY : Vector3::UnitX;
				Vector3 x = reference.Cross(y);
				x.Normalize();
				const Vector3 z = x.Cross(y);
				Matrix4x4 basis = Matrix4x4::Identity;
				basis._11 = x.x; basis._12 = x.y; basis._13 = x.z;
				basis._21 = y.x; basis._22 = y.y; basis._23 = y.z;
				basis._31 = z.x; basis._32 = z.y; basis._33 = z.z;
				return basis;
			}

			//----------------------------------------------------------------------------
			//! minimum～maximumの範囲で、乱数の値を1つ抽選する。
			//! @param [in,out] random  使う乱数。抽選で状態が進む
			//! @param [in]     minimum 範囲の下限
			//! @param [in]     maximum 範囲の上限
			//! @return 抽選した値
			//----------------------------------------------------------------------------
			float RandomRange(std::mt19937& random, float minimum, float maximum)
			{
				return std::uniform_real_distribution<float>(minimum, maximum)(random);
			}

			//----------------------------------------------------------------------------
			//! 数の範囲が使える値かを調べる。
			//! @param [in] range     調べる範囲
			//! @param [in] allowZero trueなら下限0を許す。falseなら下限は0より大きくなければならない
			//! @retval true  有限で、下限が上限以下で、下限が条件を満たす
			//! @retval false 使えない値
			//----------------------------------------------------------------------------
			bool IsValid(const Resource::EffectFloatRange& range, bool allowZero)
			{
				return std::isfinite(range.Min) && std::isfinite(range.Max) &&
					range.Min <= range.Max && (allowZero ? range.Min >= 0.0f : range.Min > 0.0f);
			}

			//----------------------------------------------------------------------------
			//! 3成分の範囲が使える値かを調べる。
			//! @param [in] range 調べる範囲
			//! @retval true  全ての成分が有限で、下限が上限以下
			//! @retval false 使えない値
			//----------------------------------------------------------------------------
			bool IsValid(const Resource::EffectVector3Range& range)
			{
				for (std::size_t axis = 0; axis < 3; ++axis) {
					if (!std::isfinite(range.Min[axis]) || !std::isfinite(range.Max[axis]) ||
						range.Min[axis] > range.Max[axis]) {
						return false;
					}
				}
				return true;
			}

			//----------------------------------------------------------------------------
			//! 色の範囲が使える値かを調べる。
			//! @param [in] range 調べる範囲
			//! @retval true  全ての成分が有限で0～1に入り、下限が上限以下
			//! @retval false 使えない値
			//----------------------------------------------------------------------------
			bool IsValid(const Resource::EffectColorRange& range)
			{
				for (std::size_t channel = 0; channel < 4; ++channel) {
					if (!std::isfinite(range.Min[channel]) || !std::isfinite(range.Max[channel]) ||
						range.Min[channel] < 0.0f || range.Max[channel] > 1.0f ||
						range.Min[channel] > range.Max[channel]) {
						return false;
					}
				}
				return true;
			}

			//----------------------------------------------------------------------------
			//! 発生口ごとの上書きの値を、定義の値へ当てる。
			//! @detail 指定があって使える値の物だけを当てる。発生数は粒子の数の上限までに収める。
			//! @param [in,out] settings  定義の値。上書きした結果を入れて返す
			//! @param [in]     overrides 上書きの値
			//----------------------------------------------------------------------------
			void ApplyOverrides(
				Resource::EffectEmitterSettings& settings,
				const Resource::EffectEmitterOverrides& overrides)
			{
				if (overrides.BurstCount && *overrides.BurstCount > 0) {
					settings.BurstCount = std::min(*overrides.BurstCount, MaximumParticleCount);
				}
				if (overrides.EmissionInterval && std::isfinite(*overrides.EmissionInterval) &&
					*overrides.EmissionInterval > 0.0f) {
					settings.EmissionInterval = *overrides.EmissionInterval;
				}
				if (overrides.Lifetime && IsValid(*overrides.Lifetime, false)) {
					settings.Lifetime = *overrides.Lifetime;
				}
				if (overrides.SpawnBox && IsValid(*overrides.SpawnBox)) {
					settings.SpawnBox = *overrides.SpawnBox;
				}
				if (overrides.Velocity && IsValid(*overrides.Velocity)) {
					settings.Velocity = *overrides.Velocity;
				}
				if (overrides.StartSize && IsValid(*overrides.StartSize, true)) {
					settings.StartSize = *overrides.StartSize;
				}
				if (overrides.EndSize && IsValid(*overrides.EndSize, true)) {
					settings.EndSize = *overrides.EndSize;
				}
				if (overrides.StartColor && IsValid(*overrides.StartColor)) {
					settings.StartColor = *overrides.StartColor;
				}
				if (overrides.EndColor && IsValid(*overrides.EndColor)) {
					settings.EndColor = *overrides.EndColor;
				}
			}

			//----------------------------------------------------------------------------
			//! 色の範囲から、成分ごとに色を抽選する。
			//! @param [in,out] random 使う乱数。抽選で状態が進む
			//! @param [in]     range  色の範囲
			//! @return 抽選した色
			//----------------------------------------------------------------------------
			DirectX::XMFLOAT4 SampleColor(
				std::mt19937& random,
				const Resource::EffectColorRange& range)
			{
				return DirectX::XMFLOAT4(
					RandomRange(random, range.Min[0], range.Max[0]),
					RandomRange(random, range.Min[1], range.Max[1]),
					RandomRange(random, range.Min[2], range.Max[2]),
					RandomRange(random, range.Min[3], range.Max[3]));
			}

			//----------------------------------------------------------------------------
			//! 2つの色の間を直線で補間する。
			//! @param [in] start 割合0の時の色
			//! @param [in] end   割合1の時の色
			//! @param [in] ratio 割合
			//! @return 補間した色
			//----------------------------------------------------------------------------
			DirectX::XMFLOAT4 LerpColor(
				const DirectX::XMFLOAT4& start,
				const DirectX::XMFLOAT4& end,
				float ratio)
			{
				return DirectX::XMFLOAT4(
					start.x + (end.x - start.x) * ratio,
					start.y + (end.y - start.y) * ratio,
					start.z + (end.z - start.z) * ratio,
					start.w + (end.w - start.w) * ratio);
			}
		} // namespace

		//----------------------------------------------------------------------------
		//! 粒子を出す。最大数を超える分は出さない。
		//! @detail 定義が無い・読み込めていない・持ち主の位置が無い時は何もしない。
		//----------------------------------------------------------------------------
		void EffectManager::EmitterState::Spawn(std::size_t requestedCount)
		{
			if (!Resource || !OwnerTransform || !Resource->IsLoaded()) {
				return;
			}

			const std::size_t maxParticles = std::min(Settings.MaxParticles, MaximumParticleCount);
			const std::size_t available = maxParticles > Particles.size()
				? maxParticles - Particles.size()
				: 0;
			const std::size_t spawnCount = std::min(requestedCount, available);
			// 発生箱はOwnerのローカル空間で抽選し、Transformの行列でワールドへ移す。
			const Matrix4x4& ownerMatrix = OwnerTransform->GetMatrix();
			for (std::size_t index = 0; index < spawnCount; ++index) {
				const Vector3 localOffset(
					RandomRange(Random, Settings.SpawnBox.Min[0], Settings.SpawnBox.Max[0]),
					RandomRange(Random, Settings.SpawnBox.Min[1], Settings.SpawnBox.Max[1]),
					RandomRange(Random, Settings.SpawnBox.Min[2], Settings.SpawnBox.Max[2]));
				Particle particle;
				particle.Position = Vector3::Transform(localOffset, ownerMatrix);
				particle.Velocity = Vector3(
					RandomRange(Random, Settings.Velocity.Min[0], Settings.Velocity.Max[0]),
					RandomRange(Random, Settings.Velocity.Min[1], Settings.Velocity.Max[1]),
					RandomRange(Random, Settings.Velocity.Min[2], Settings.Velocity.Max[2]));
				particle.Lifetime = RandomRange(Random, Settings.Lifetime.Min, Settings.Lifetime.Max);
				particle.StartSize = RandomRange(Random, Settings.StartSize.Min, Settings.StartSize.Max);
				particle.EndSize = RandomRange(Random, Settings.EndSize.Min, Settings.EndSize.Max);
				particle.StartColor = SampleColor(Random, Settings.StartColor);
				particle.EndColor = SampleColor(Random, Settings.EndColor);
				Particles.emplace_back(particle);
			}
		}

		//----------------------------------------------------------------------------
		//! 定義に対応する、持ち主の居ない粒子のまとまりを返す。無ければ作る。
		//! @detail 末尾に足すので、前に返した参照は、次に呼んだ時に無効になる事がある。
		//----------------------------------------------------------------------------
		EffectManager::LooseState& EffectManager::FindLoose(const std::shared_ptr<Resource::EffectResource>& resource)
		{
			for (LooseState& state : m_loose) {
				if (state.Resource == resource) {
					return state;
				}
			}
			m_loose.push_back(LooseState{ resource, {} });
			return m_loose.back();
		}

		//----------------------------------------------------------------------------
		//! 持ち主の居ない粒子（ある所へ一度だけ出す、火花・銃口の光など）を、定義の発生数（burstCount）だけ出す。
		//! @detail Componentを置かずに出せる。その定義の粒子の最大数を超える分は出さない。
		//----------------------------------------------------------------------------
		void EffectManager::SpawnBurst(const std::shared_ptr<Resource::EffectResource>& resource,
			const Vector3& position, const Vector3& up)
		{
			if (!resource || !resource->IsLoaded()) {
				return;
			}
			LooseState& state = FindLoose(resource);
			const Resource::EffectEmitterSettings& settings = resource->GetSettings();
			const std::size_t maxParticles = std::min(settings.MaxParticles, MaximumParticleCount);
			const std::size_t available = maxParticles > state.Particles.size() ? maxParticles - state.Particles.size() : 0;
			const std::size_t count = std::min(settings.BurstCount, available);
			const Matrix4x4 basis = MakeUpBasis(up);
			for (std::size_t index = 0; index < count; ++index) {
				const Vector3 localOffset(
					RandomRange(state.Random, settings.SpawnBox.Min[0], settings.SpawnBox.Max[0]),
					RandomRange(state.Random, settings.SpawnBox.Min[1], settings.SpawnBox.Max[1]),
					RandomRange(state.Random, settings.SpawnBox.Min[2], settings.SpawnBox.Max[2]));
				const Vector3 localVelocity(
					RandomRange(state.Random, settings.Velocity.Min[0], settings.Velocity.Max[0]),
					RandomRange(state.Random, settings.Velocity.Min[1], settings.Velocity.Max[1]),
					RandomRange(state.Random, settings.Velocity.Min[2], settings.Velocity.Max[2]));
				EmitterState::Particle particle;
				particle.Position = position + Vector3::TransformNormal(localOffset, basis);
				particle.Velocity = Vector3::TransformNormal(localVelocity, basis);
				particle.Lifetime = RandomRange(state.Random, settings.Lifetime.Min, settings.Lifetime.Max);
				particle.StartSize = RandomRange(state.Random, settings.StartSize.Min, settings.StartSize.Max);
				particle.EndSize = RandomRange(state.Random, settings.EndSize.Min, settings.EndSize.Max);
				particle.StartColor = SampleColor(state.Random, settings.StartColor);
				particle.EndColor = SampleColor(state.Random, settings.EndColor);
				state.Particles.emplace_back(particle);
			}
		}

		//----------------------------------------------------------------------------
		//! fromからtoまでの1枚の帯（弾の通り道の筋など）を出す。
		//! @detail その定義の粒子が最大数に達していたら出さない。
		//----------------------------------------------------------------------------
		void EffectManager::SpawnStreak(const std::shared_ptr<Resource::EffectResource>& resource,
			const Vector3& from, const Vector3& to)
		{
			if (!resource || !resource->IsLoaded()) {
				return;
			}
			LooseState& state = FindLoose(resource);
			const Resource::EffectEmitterSettings& settings = resource->GetSettings();
			if (state.Particles.size() >= std::min(settings.MaxParticles, MaximumParticleCount)) {
				return;
			}
			EmitterState::Particle particle;
			particle.Position = (from + to) * 0.5f;
			particle.Axis = (to - from) * 0.5f;
			particle.IsStreak = true;
			particle.Lifetime = RandomRange(state.Random, settings.Lifetime.Min, settings.Lifetime.Max);
			particle.StartSize = RandomRange(state.Random, settings.StartSize.Min, settings.StartSize.Max);
			particle.EndSize = RandomRange(state.Random, settings.EndSize.Min, settings.EndSize.Max);
			particle.StartColor = SampleColor(state.Random, settings.StartColor);
			particle.EndColor = SampleColor(state.Random, settings.EndColor);
			state.Particles.emplace_back(particle);
		}

		//----------------------------------------------------------------------------
		//! 持ち主の居ない粒子を描く。
		//! @detail 半透明の段で、Sceneが置く描くだけの物から呼ぶ。
		//----------------------------------------------------------------------------
		void EffectManager::DrawLoose()
		{
			// 反射のプローブを撮る時と影を描く時は描かない（一瞬の光が写り込まないように）。
			if (Renderer::IsProbeCapture() || Renderer::IsShadowPass()) {
				return;
			}
			for (const LooseState& state : m_loose) {
				if (state.Resource && !state.Particles.empty()) {
					DrawParticles(*state.Resource, state.Particles);
				}
			}
		}

		//----------------------------------------------------------------------------
		//! 持ち主の居ない粒子を全部消す。
		//! @detail Sceneの始めと終わりに呼ぶ。
		//----------------------------------------------------------------------------
		void EffectManager::ClearLoose() noexcept
		{
			m_loose.clear();
		}

		//----------------------------------------------------------------------------
		//! 持ち主の居ない粒子の数を返す。
		//----------------------------------------------------------------------------
		std::size_t EffectManager::GetLooseParticleCount() const noexcept
		{
			std::size_t count = 0;
			for (const LooseState& state : m_loose) {
				count += state.Particles.size();
			}
			return count;
		}

		//----------------------------------------------------------------------------
		//! 何も読み込んでいない状態で作る。
		//----------------------------------------------------------------------------
		EffectManager::EffectManager() = default;
		//----------------------------------------------------------------------------
		//! 発生口・定義・描画用の資源を手放す。
		//----------------------------------------------------------------------------
		EffectManager::~EffectManager() = default;

		//----------------------------------------------------------------------------
		//! エフェクト定義（JSON）を読み込む。同じ実パスには同じResourceを返す。
		//! @detail 読み込んだ後、定義が実際に置かれていたパスでもう一度探し、同じファイルを二重に持たない。
		//----------------------------------------------------------------------------
		std::shared_ptr<Resource::EffectResource> EffectManager::Load(
			const std::filesystem::path& filePath)
		{
			if (filePath.empty()) {
				m_lastError = "エフェクト定義のファイルパスが空です。";
				return nullptr;
			}

			const std::wstring key = CreateKey(filePath);
			if (const auto found = m_effects.find(key); found != m_effects.end()) {
				m_lastError.clear();
				return found->second;
			}

			auto effect = std::make_shared<Resource::EffectResource>();
			if (!effect->Load(filePath)) {
				m_lastError = effect->GetLastError();
				return nullptr;
			}

			const std::wstring resolvedKey = CreateKey(effect->GetFilePath());
			if (const auto found = m_effects.find(resolvedKey); found != m_effects.end()) {
				m_lastError.clear();
				return found->second;
			}

			m_effects.emplace(resolvedKey, effect);
			m_lastError.clear();
			return effect;
		}

		//----------------------------------------------------------------------------
		//! 読み込み済みの定義を返す。
		//----------------------------------------------------------------------------
		std::shared_ptr<Resource::EffectResource> EffectManager::Get(
			const std::filesystem::path& filePath) const
		{
			const auto found = m_effects.find(CreateKey(filePath));
			return found != m_effects.end() ? found->second : nullptr;
		}

		//----------------------------------------------------------------------------
		//! 定義を読み込み済みかを返す。
		//----------------------------------------------------------------------------
		bool EffectManager::Contains(const std::filesystem::path& filePath) const
		{
			return m_effects.contains(CreateKey(filePath));
		}

		//----------------------------------------------------------------------------
		//! 定義を共有の一覧から外す。
		//----------------------------------------------------------------------------
		void EffectManager::Unload(const std::filesystem::path& filePath)
		{
			// 実行中Emitterは共有参照を持つため、キャッシュから外しても安全に再生を続ける。
			m_effects.erase(CreateKey(filePath));
		}

		//----------------------------------------------------------------------------
		//! 定義・発生口・粒子・描画用の資源を全て手放す。
		//----------------------------------------------------------------------------
		void EffectManager::Clear() noexcept
		{
			// Scene破棄後に呼ばれるが、残存登録もここでまとめて解放する。
			m_emitters.clear();
			m_loose.clear();
			m_vertexBuffer.Reset();
			m_noCullRasterizer.Reset();
			m_backCullRasterizer.Reset();
			m_vertexCapacity = 0;
			m_shader.reset();
			m_effects.clear();
			m_lastError.clear();
		}

		//----------------------------------------------------------------------------
		//! 発生口を登録する。
		//! @detail ComponentのInitで登録し、Uninitで解除する。Resourceは発生口ごとに共有参照する。
		//! 定義が無い・読み込めていない・持ち主が無い時と、番号を使い切った時は0を返す。
		//----------------------------------------------------------------------------
		EffectManager::EmitterHandle EffectManager::RegisterEmitter(
			const std::shared_ptr<Resource::EffectResource>& resource,
			Component::Component* component,
			Component::Transform* transform,
			const Resource::EffectEmitterOverrides& overrides)
		{
			if (!resource || !resource->IsLoaded() || !component || !transform || m_nextHandle == 0) {
				return 0;
			}

			auto state = std::make_unique<EmitterState>();
			state->Resource = resource;
			state->OwnerComponent = component;
			state->OwnerTransform = transform;
			state->Overrides = overrides;
			state->Settings = resource->GetSettings();
			ApplyOverrides(state->Settings, overrides);
			state->Particles.reserve(std::min(state->Settings.MaxParticles, MaximumParticleCount));
			const EmitterHandle handle = m_nextHandle++;
			m_emitters.emplace(handle, std::move(state));
			return handle;
		}

		//----------------------------------------------------------------------------
		//! 発生口の登録を解除する。出ていた粒子も消える。
		//----------------------------------------------------------------------------
		void EffectManager::ReleaseEmitter(EmitterHandle handle) noexcept
		{
			m_emitters.erase(handle);
		}

		//----------------------------------------------------------------------------
		//! 発生口の粒子を消して、最初から出し始める。
		//! @detail 定義へ上書きを当て直してから出す。一度に出す（Burst）定義は、ここで全部出して出し終わりにする。
		//----------------------------------------------------------------------------
		void EffectManager::Play(EmitterHandle handle)
		{
			const auto found = m_emitters.find(handle);
			if (found == m_emitters.end()) {
				return;
			}

			EmitterState& state = *found->second;
			state.Particles.clear();
			state.EmissionTimer = 0.0f;
			state.IsEmitting = true;
			state.Settings = state.Resource->GetSettings();
			ApplyOverrides(state.Settings, state.Overrides);
			if (state.Settings.EmissionMode == Resource::EffectEmissionMode::Burst) {
				state.Spawn(state.Settings.BurstCount);
				state.IsEmitting = false;
			}
		}

		//----------------------------------------------------------------------------
		//! 発生口から新しい粒子を出すのをやめる。
		//! @detail 出ている粒子は、寿命が切れるまで残る。
		//----------------------------------------------------------------------------
		void EffectManager::Stop(EmitterHandle handle) noexcept
		{
			if (const auto found = m_emitters.find(handle); found != m_emitters.end()) {
				found->second->IsEmitting = false;
			}
		}

		//----------------------------------------------------------------------------
		//! 発生口ごとの上書きの値を差し替える。
		//! @detail 定義の値から当て直す。出ている粒子はそのまま。
		//----------------------------------------------------------------------------
		void EffectManager::SetOverrides(
			EmitterHandle handle,
			const Resource::EffectEmitterOverrides& overrides)
		{
			if (const auto found = m_emitters.find(handle); found != m_emitters.end()) {
				found->second->Overrides = overrides;
				found->second->Settings = found->second->Resource->GetSettings();
				ApplyOverrides(found->second->Settings, overrides);
			}
		}

		//----------------------------------------------------------------------------
		//! 発生口が動いているかを返す。
		//----------------------------------------------------------------------------
		bool EffectManager::IsPlaying(EmitterHandle handle) const noexcept
		{
			const auto found = m_emitters.find(handle);
			return found != m_emitters.end() &&
				(found->second->IsEmitting || !found->second->Particles.empty());
		}

		//----------------------------------------------------------------------------
		//! 全ての粒子を動かし、寿命の切れた物を消し、続けて出す発生口から新しい粒子を出す。
		//! @detail deltaTimeが0以下か有限でない時は何もしない。持ち主のComponentが非アクティブの発生口は止めておく。
		//----------------------------------------------------------------------------
		void EffectManager::Update(float deltaTime)
		{
			if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
			}

			// 持ち主の居ない粒子：動かして、寿命の切れた物を消す。
			for (LooseState& state : m_loose) {
				const auto& settings = state.Resource->GetSettings();
				const Vector3 acceleration(settings.Acceleration[0], settings.Acceleration[1], settings.Acceleration[2]);
				for (EmitterState::Particle& particle : state.Particles) {
					particle.Age += deltaTime;
					if (!particle.IsStreak) {
						particle.Velocity += acceleration * deltaTime;
						particle.Position += particle.Velocity * deltaTime;
					}
				}
				std::erase_if(state.Particles, [](const EmitterState::Particle& particle) {
					return particle.Age >= particle.Lifetime;
				});
			}

			for (auto& [handle, statePointer] : m_emitters) {
				(void)handle;
				EmitterState& state = *statePointer;
				if (!state.OwnerComponent || !state.OwnerComponent->IsActive()) {
					continue;
				}

				const Vector3 acceleration(
					state.Settings.Acceleration[0],
					state.Settings.Acceleration[1],
					state.Settings.Acceleration[2]);
				for (EmitterState::Particle& particle : state.Particles) {
					particle.Age += deltaTime;
					particle.Velocity += acceleration * deltaTime;
					particle.Position += particle.Velocity * deltaTime;
				}
				std::erase_if(state.Particles, [](const EmitterState::Particle& particle) {
					return particle.Age >= particle.Lifetime;
				});

				if (!state.IsEmitting ||
					state.Settings.EmissionMode != Resource::EffectEmissionMode::Continuous) {
					continue;
				}

				state.EmissionTimer += deltaTime;
				const double interval = state.Settings.EmissionInterval;
				const double elapsed = state.EmissionTimer;
				const double due = std::floor(elapsed / interval);
				if (due < 1.0) {
					continue;
				}

				// 大きなdeltaTimeでも発生ループが無制限に増えないよう、上限数分だけ処理する。
				const std::size_t cycleLimit = std::min(
					state.Settings.MaxParticles,
					MaximumParticleCount);
				const std::size_t cycles = due >= static_cast<double>(cycleLimit)
					? cycleLimit
					: static_cast<std::size_t>(due);
				for (std::size_t cycle = 0; cycle < cycles; ++cycle) {
					state.Spawn(state.Settings.BurstCount);
				}
				state.EmissionTimer = static_cast<float>(std::fmod(elapsed, interval));
			}
		}

		//----------------------------------------------------------------------------
		//! 1つの発生口の粒子を描く。
		//! @detail 持ち主のComponentが非アクティブの間は描かない。
		//----------------------------------------------------------------------------
		void EffectManager::DrawEmitter(EmitterHandle handle)
		{
			const auto found = m_emitters.find(handle);
			if (found == m_emitters.end()) {
				return;
			}

			EmitterState& state = *found->second;
			if (state.Particles.empty() || !state.OwnerComponent ||
				!state.OwnerComponent->IsActive() || !state.Resource || !state.Resource->IsLoaded() ||
				!EnsureShader() || !EnsureRasterizerStates()) {
				return;
			}

			DrawParticles(*state.Resource, state.Particles);
		}

		//----------------------------------------------------------------------------
		//! 粒子の一覧を、カメラから遠い順に、選んだ合成で描く。
		//! @detail Componentの発生口と、持ち主の居ない粒子の両方が使う。
		//! 描き終えたら、裏面を消す設定と、普通の半透明の合成へ戻す。
		//----------------------------------------------------------------------------
		void EffectManager::DrawParticles(const Resource::EffectResource& resource, const std::vector<EmitterState::Particle>& particles)
		{
			if (particles.empty() || !resource.IsLoaded() || !EnsureShader() || !EnsureRasterizerStates()) {
				return;
			}
			ID3D11DeviceContext* context = Renderer::GetDeviceContext();
			if (!context || !resource.GetTexture()->IsLoaded()) {
				return;
			}
			const Resource::EffectEmitterSettings& settings = resource.GetSettings();

			std::vector<std::size_t> drawOrder(particles.size());
			for (std::size_t index = 0; index < drawOrder.size(); ++index) {
				drawOrder[index] = index;
			}
			const Matrix4x4& view = Renderer::GetCurrentViewMatrix();
			std::sort(drawOrder.begin(), drawOrder.end(), [&](std::size_t left, std::size_t right) {
				const Vector3 leftView = Vector3::Transform(particles[left].Position, view);
				const Vector3 rightView = Vector3::Transform(particles[right].Position, view);
				return leftView.z > rightView.z;
			});

			std::vector<EffectVertex> vertices;
			vertices.reserve(drawOrder.size() * 6);
			constexpr std::array<DirectX::XMFLOAT2, 4> corners = {
				DirectX::XMFLOAT2(-0.5f, -0.5f),
				DirectX::XMFLOAT2(-0.5f, 0.5f),
				DirectX::XMFLOAT2(0.5f, 0.5f),
				DirectX::XMFLOAT2(0.5f, -0.5f)
			};
			constexpr std::array<DirectX::XMFLOAT2, 4> uvs = {
				DirectX::XMFLOAT2(0.0f, 1.0f),
				DirectX::XMFLOAT2(0.0f, 0.0f),
				DirectX::XMFLOAT2(1.0f, 0.0f),
				DirectX::XMFLOAT2(1.0f, 1.0f)
			};
			constexpr std::array<std::size_t, 6> indices = { 0, 1, 2, 0, 2, 3 };
			for (const std::size_t particleIndex : drawOrder) {
				const EmitterState::Particle& particle = particles[particleIndex];
				const float ratio = std::clamp(particle.Age / particle.Lifetime, 0.0f, 1.0f);
				const float size = particle.StartSize + (particle.EndSize - particle.StartSize) * ratio;
				const DirectX::XMFLOAT4 color = LerpColor(particle.StartColor, particle.EndColor, ratio);
				const DirectX::XMFLOAT3 center(particle.Position.x, particle.Position.y, particle.Position.z);
				// 筋は決めた向き、伸ばす粒子は 速さ×Stretch の半分の向きへ板を伸ばす。
				const Vector3 axisVector = particle.IsStreak ? particle.Axis : particle.Velocity * (settings.Stretch * 0.5f);
				const DirectX::XMFLOAT3 axis(axisVector.x, axisVector.y, axisVector.z);
				for (const std::size_t vertexIndex : indices) {
					vertices.push_back({ center, corners[vertexIndex], uvs[vertexIndex], color, size, axis, settings.Intensity });
				}
			}

			if (!EnsureVertexBuffer(vertices.size())) {
				return;
			}

			D3D11_MAPPED_SUBRESOURCE mapped{};
			if (FAILED(context->Map(m_vertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)) ||
				!mapped.pData) {
				return;
			}
			std::memcpy(mapped.pData, vertices.data(), vertices.size() * sizeof(EffectVertex));
			context->Unmap(m_vertexBuffer.Get(), 0);

			const UINT stride = sizeof(EffectVertex);
			constexpr UINT offset = 0;
			ID3D11Buffer* vertexBuffer = m_vertexBuffer.Get();
			context->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);
			context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			Renderer::SetBlendState(static_cast<int>(settings.BlendMode));
			context->RSSetState(m_noCullRasterizer.Get());
			resource.GetTexture()->Bind(0);
			if (m_shader->Bind()) {
				context->Draw(static_cast<UINT>(vertices.size()), 0);
			}
			Resource::TextureResource::Unbind(0);
			context->RSSetState(m_backCullRasterizer.Get());
			Renderer::SetBlendState(BS_ALPHABLEND);
		}

		//----------------------------------------------------------------------------
		//! 粒子を描くシェーダーを用意する。
		//! @detail ShaderManagerに読み込めていない物が残っていたら、外してから読み直す。
		//----------------------------------------------------------------------------
		bool EffectManager::EnsureShader()
		{
			if (m_shader && m_shader->IsLoaded()) {
				return true;
			}

			const auto cached = ShaderManager::Instance().Get(EffectShaderKey);
			if (cached && !cached->IsLoaded()) {
				ShaderManager::Instance().Unload(EffectShaderKey);
			}

			const std::vector<D3D11_INPUT_ELEMENT_DESC> inputElements = {
				{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(EffectVertex, Center), D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(EffectVertex, Corner), D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(EffectVertex, TexCoord), D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(EffectVertex, Color), D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "TEXCOORD", 2, DXGI_FORMAT_R32_FLOAT, 0, offsetof(EffectVertex, Size), D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "TEXCOORD", 3, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(EffectVertex, Axis), D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "TEXCOORD", 4, DXGI_FORMAT_R32_FLOAT, 0, offsetof(EffectVertex, Intensity), D3D11_INPUT_PER_VERTEX_DATA, 0 }
			};
			m_shader = ShaderManager::Instance().Load(EffectShaderKey, EffectShaderPath, inputElements);
			if (!m_shader || !m_shader->IsLoaded()) {
				m_lastError = ShaderManager::Instance().GetLastError();
				return false;
			}
			m_lastError.clear();
			return true;
		}

		//----------------------------------------------------------------------------
		//! 頂点バッファが足りなければ、大きく作り直す。
		//! @detail 小さくはしない。足りている時は作り直さない。
		//----------------------------------------------------------------------------
		bool EffectManager::EnsureVertexBuffer(std::size_t vertexCount)
		{
			if (vertexCount <= m_vertexCapacity) {
				return m_vertexBuffer != nullptr;
			}

			ID3D11Device* device = Renderer::GetDevice();
			if (!device || vertexCount > std::numeric_limits<UINT>::max() / sizeof(EffectVertex)) {
				return false;
			}

			D3D11_BUFFER_DESC description{};
			description.ByteWidth = static_cast<UINT>(vertexCount * sizeof(EffectVertex));
			description.Usage = D3D11_USAGE_DYNAMIC;
			description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
			description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
			Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
			if (FAILED(device->CreateBuffer(&description, nullptr, buffer.GetAddressOf()))) {
				m_lastError = "Effect用の動的頂点バッファを作成できませんでした。";
				return false;
			}
			m_vertexBuffer = std::move(buffer);
			m_vertexCapacity = vertexCount;
			return true;
		}

		//----------------------------------------------------------------------------
		//! 裏面を消さない・消すの2つのRasterizerStateを用意する。
		//----------------------------------------------------------------------------
		bool EffectManager::EnsureRasterizerStates()
		{
			if (m_noCullRasterizer && m_backCullRasterizer) {
				return true;
			}

			ID3D11Device* device = Renderer::GetDevice();
			if (!device) {
				return false;
			}

			D3D11_RASTERIZER_DESC description{};
			description.FillMode = D3D11_FILL_SOLID;
			description.CullMode = D3D11_CULL_NONE;
			description.DepthClipEnable = TRUE;
			if (FAILED(device->CreateRasterizerState(&description, m_noCullRasterizer.GetAddressOf()))) {
				m_lastError = "Effect用のカリング無効RasterizerStateを作成できませんでした。";
				return false;
			}

			description.CullMode = D3D11_CULL_BACK;
			if (FAILED(device->CreateRasterizerState(&description, m_backCullRasterizer.GetAddressOf()))) {
				m_noCullRasterizer.Reset();
				m_lastError = "Effect用の標準RasterizerStateを作成できませんでした。";
				return false;
			}
			return true;
		}

		//----------------------------------------------------------------------------
		//! ファイルパスから、定義の一覧のキーを作る。
		//----------------------------------------------------------------------------
		std::wstring EffectManager::CreateKey(const std::filesystem::path& filePath)
		{
			// 4つのManagerで同じ作り方にする（→ Utility/ResourcePath）。
			return MakeResourceKey(filePath);
		}
	} // namespace Manager
} // namespace Engine
