#include "EffectManager.h"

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
			constexpr const char* EffectShaderKey = "__engine_builtin_effect_billboard";
			constexpr const char* EffectShaderPath = "Shaders/Builtin/EffectBillboard.hlsl";
			constexpr std::size_t MaximumParticleCount = 4096;

			struct EffectVertex {
				DirectX::XMFLOAT3 Center;
				DirectX::XMFLOAT2 Corner;
				DirectX::XMFLOAT2 TexCoord;
				DirectX::XMFLOAT4 Color;
				float Size;
			};

			std::filesystem::path ResolvePathForKey(const std::filesystem::path& filePath)
			{
				if (filePath.empty()) {
					return {};
				}

				std::error_code error;
				if (std::filesystem::exists(filePath, error)) {
					return std::filesystem::weakly_canonical(filePath, error);
				}

				if (filePath.is_relative()) {
					const auto projectPath = std::filesystem::current_path() / "PortfolioGame" / filePath;
					if (std::filesystem::exists(projectPath, error)) {
						return std::filesystem::weakly_canonical(projectPath, error);
					}
				}

				return std::filesystem::absolute(filePath, error).lexically_normal();
			}

			float RandomRange(std::mt19937& random, float minimum, float maximum)
			{
				return std::uniform_real_distribution<float>(minimum, maximum)(random);
			}

			bool IsValid(const Resource::EffectFloatRange& range, bool allowZero)
			{
				return std::isfinite(range.Min) && std::isfinite(range.Max) &&
					range.Min <= range.Max && (allowZero ? range.Min >= 0.0f : range.Min > 0.0f);
			}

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

		EffectManager::EffectManager() = default;
		EffectManager::~EffectManager() = default;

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

		std::shared_ptr<Resource::EffectResource> EffectManager::Get(
			const std::filesystem::path& filePath) const
		{
			const auto found = m_effects.find(CreateKey(filePath));
			return found != m_effects.end() ? found->second : nullptr;
		}

		bool EffectManager::Contains(const std::filesystem::path& filePath) const
		{
			return m_effects.contains(CreateKey(filePath));
		}

		void EffectManager::Unload(const std::filesystem::path& filePath)
		{
			// 実行中Emitterは共有参照を持つため、キャッシュから外しても安全に再生を続ける。
			m_effects.erase(CreateKey(filePath));
		}

		void EffectManager::Clear() noexcept
		{
			// Scene破棄後に呼ばれるが、残存登録もここでまとめて解放する。
			m_emitters.clear();
			m_vertexBuffer.Reset();
			m_noCullRasterizer.Reset();
			m_backCullRasterizer.Reset();
			m_vertexCapacity = 0;
			m_shader.reset();
			m_effects.clear();
			m_lastError.clear();
		}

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

		void EffectManager::ReleaseEmitter(EmitterHandle handle) noexcept
		{
			m_emitters.erase(handle);
		}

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

		void EffectManager::Stop(EmitterHandle handle) noexcept
		{
			if (const auto found = m_emitters.find(handle); found != m_emitters.end()) {
				found->second->IsEmitting = false;
			}
		}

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

		bool EffectManager::IsPlaying(EmitterHandle handle) const noexcept
		{
			const auto found = m_emitters.find(handle);
			return found != m_emitters.end() &&
				(found->second->IsEmitting || !found->second->Particles.empty());
		}

		void EffectManager::Update(float deltaTime)
		{
			if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
				return;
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

			ID3D11DeviceContext* context = Renderer::GetDeviceContext();
			if (!context || !state.Resource->GetTexture()->IsLoaded()) {
				return;
			}

			std::vector<std::size_t> drawOrder(state.Particles.size());
			for (std::size_t index = 0; index < drawOrder.size(); ++index) {
				drawOrder[index] = index;
			}
			const Matrix4x4& view = Renderer::GetCurrentViewMatrix();
			std::sort(drawOrder.begin(), drawOrder.end(), [&](std::size_t left, std::size_t right) {
				const Vector3 leftView = Vector3::Transform(state.Particles[left].Position, view);
				const Vector3 rightView = Vector3::Transform(state.Particles[right].Position, view);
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
				const EmitterState::Particle& particle = state.Particles[particleIndex];
				const float ratio = std::clamp(particle.Age / particle.Lifetime, 0.0f, 1.0f);
				const float size = particle.StartSize + (particle.EndSize - particle.StartSize) * ratio;
				const DirectX::XMFLOAT4 color = LerpColor(particle.StartColor, particle.EndColor, ratio);
				const DirectX::XMFLOAT3 center(particle.Position.x, particle.Position.y, particle.Position.z);
				for (const std::size_t vertexIndex : indices) {
					vertices.push_back({ center, corners[vertexIndex], uvs[vertexIndex], color, size });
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
			Renderer::SetBlendState(static_cast<int>(state.Resource->GetSettings().BlendMode));
			context->RSSetState(m_noCullRasterizer.Get());
			state.Resource->GetTexture()->Bind(0);
			if (m_shader->Bind()) {
				context->Draw(static_cast<UINT>(vertices.size()), 0);
			}
			Resource::TextureResource::Unbind(0);
			context->RSSetState(m_backCullRasterizer.Get());
			Renderer::SetBlendState(BS_ALPHABLEND);
		}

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
				{ "TEXCOORD", 2, DXGI_FORMAT_R32_FLOAT, 0, offsetof(EffectVertex, Size), D3D11_INPUT_PER_VERTEX_DATA, 0 }
			};
			m_shader = ShaderManager::Instance().Load(EffectShaderKey, EffectShaderPath, inputElements);
			if (!m_shader || !m_shader->IsLoaded()) {
				m_lastError = ShaderManager::Instance().GetLastError();
				return false;
			}
			m_lastError.clear();
			return true;
		}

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

		std::wstring EffectManager::CreateKey(const std::filesystem::path& filePath)
		{
			std::wstring key = ResolvePathForKey(filePath).wstring();
			std::transform(key.begin(), key.end(), key.begin(), [](wchar_t character) {
				return static_cast<wchar_t>(std::towlower(character));
			});
			return key;
		}
	} // namespace Manager
} // namespace Engine
