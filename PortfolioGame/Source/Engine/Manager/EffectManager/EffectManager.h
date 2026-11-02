#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <d3d11.h>
#include <wrl/client.h>

#include "../../Resource/Effect/EffectResource.h"
#include "../../Utility/CommonTypes.h"
#include "../../Utility/NonCopyable.h"

namespace Engine {
	namespace Resource {
		class ShaderResource;
	}
	class GameObject;
	namespace Component {
		class Component;
		class Transform;
	}

	namespace Manager {
		// Effect定義キャッシュと全EmitterのCPUシミュレーション・描画を集約する。
		class EffectManager : public NonCopyable {
		public:
			using EmitterHandle = std::uint64_t;

			static EffectManager& Instance()
			{
				static EffectManager instance;
				return instance;
			}

			~EffectManager();

			// JSON定義をキャッシュし、同じ実パスには同じResourceを返す。
			std::shared_ptr<Resource::EffectResource> Load(const std::filesystem::path& filePath);
			std::shared_ptr<Resource::EffectResource> Get(const std::filesystem::path& filePath) const;
			bool Contains(const std::filesystem::path& filePath) const;
			void Unload(const std::filesystem::path& filePath);
			void Clear() noexcept;

			std::size_t GetCount() const noexcept { return m_effects.size(); }
			const std::string& GetLastError() const noexcept { return m_lastError; }

			// ComponentのInitで登録し、Uninitで解除する。ResourceはEmitterごとに共有参照する。
			EmitterHandle RegisterEmitter(
				const std::shared_ptr<Resource::EffectResource>& resource,
				Component::Component* component,
				Component::Transform* transform,
				const Resource::EffectEmitterOverrides& overrides);
			void ReleaseEmitter(EmitterHandle handle) noexcept;
			void Play(EmitterHandle handle);
			void Stop(EmitterHandle handle) noexcept;
			void SetOverrides(
				EmitterHandle handle,
				const Resource::EffectEmitterOverrides& overrides);
			bool IsPlaying(EmitterHandle handle) const noexcept;
			void Update(float deltaTime);
			void DrawEmitter(EmitterHandle handle);

		private:
			struct EmitterState {
				struct Particle {
					Vector3 Position = Vector3::Zero;
					Vector3 Velocity = Vector3::Zero;
					float Age = 0.0f;
					float Lifetime = 1.0f;
					float StartSize = 1.0f;
					float EndSize = 0.0f;
					DirectX::XMFLOAT4 StartColor{ 1, 1, 1, 1 };
					DirectX::XMFLOAT4 EndColor{ 1, 1, 1, 0 };
				};

				std::shared_ptr<Resource::EffectResource> Resource;
				Component::Component* OwnerComponent = nullptr;
				Component::Transform* OwnerTransform = nullptr;
				Resource::EffectEmitterOverrides Overrides;
				Resource::EffectEmitterSettings Settings;
				std::vector<Particle> Particles;
				std::mt19937 Random{ std::random_device{}() };
				float EmissionTimer = 0.0f;
				bool IsEmitting = false;

				void Spawn(std::size_t requestedCount);
			};

			EffectManager();
			static std::wstring CreateKey(const std::filesystem::path& filePath);
			bool EnsureShader();
			bool EnsureRasterizerStates();
			bool EnsureVertexBuffer(std::size_t vertexCount);

			std::unordered_map<std::wstring, std::shared_ptr<Resource::EffectResource>> m_effects;
			std::unordered_map<EmitterHandle, std::unique_ptr<EmitterState>> m_emitters;
			Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertexBuffer;
			Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_noCullRasterizer;
			Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_backCullRasterizer;
			std::shared_ptr<Resource::ShaderResource> m_shader;
			std::size_t m_vertexCapacity = 0;
			EmitterHandle m_nextHandle = 1;
			std::string m_lastError;
		};
	} // namespace Manager
} // namespace Engine
