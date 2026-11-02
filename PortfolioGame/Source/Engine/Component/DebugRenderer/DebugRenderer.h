#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>

#include "../Component.h"

namespace Engine {
	namespace Resource {
		class ShaderResource;
	}

	namespace Component {
		class Collider;

		// Colliderのワールド境界を、確認用の緑色ワイヤーフレームで描画する。
		// 毎フレームCPUで線分頂点を作り、再利用する動的頂点バッファへ転送する。
		class DebugRenderer final : public Component {
		public:
			// 対象Colliderは、このComponentと同じGameObjectへ先に追加しておく。
			explicit DebugRenderer(Collider* collider) noexcept;

			void Init() override;
			void Draw() override;
			void Uninit() override;

		private:
			struct DebugVertex {
				DirectX::XMFLOAT3 Position;
				DirectX::XMFLOAT4 Color;
			};

			static constexpr std::size_t SphereSegments = 32;
			static constexpr std::size_t CapsuleSegments = 32;
			// Capsuleは上下の円・4本の側線・4つの半円弧を描くため、Sphereより頂点数が多い。
			static constexpr std::size_t MaxVertexCount =
				CapsuleSegments * 8 + 8;

			// GPU準備と、形状別の線分頂点生成を分離する。
			bool EnsureShader();
			bool CreateVertexBuffer();
			std::size_t BuildBoxVertices(
				std::array<DebugVertex, MaxVertexCount>& vertices) const noexcept;
			std::size_t BuildSphereVertices(
				std::array<DebugVertex, MaxVertexCount>& vertices) const noexcept;
			std::size_t BuildCapsuleVertices(
				std::array<DebugVertex, MaxVertexCount>& vertices) const noexcept;

			Collider* m_collider = nullptr; // GameObjectが所有する描画対象。所有権は持たない。
			std::shared_ptr<Resource::ShaderResource> m_shader;
			Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertexBuffer;
			bool m_isReady = false;
		};
	} // namespace Component
} // namespace Engine
