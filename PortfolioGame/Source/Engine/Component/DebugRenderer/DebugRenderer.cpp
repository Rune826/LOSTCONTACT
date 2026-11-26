#include "DebugRenderer.h"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "../Collider/BoxCollider/BoxCollider.h"
#include "../Collider/CapsuleCollider/CapsuleCollider.h"
#include "../Collider/SphereCollider/SphereCollider.h"
#include "../../GameObject/GameObject.h"
#include "../../Manager/ShaderManager/ShaderManager.h"
#include "../../Renderer/Renderer.h"
#include "../../Resource/Shader/ShaderResource.h"
#include "../../Utility/Debug.h"

namespace Engine {
		namespace Component {
			namespace {
				// ゲーム側のShader名と衝突しないEngine予約キーで共有する。
				constexpr const char* DebugShaderKey = "__engine_builtin_collider_debug";
			constexpr const char* DebugShaderPath = "Shaders/Builtin/ColliderDebug.hlsl";
			constexpr DirectX::XMFLOAT4 DebugLineColor(0.0f, 1.0f, 0.2f, 1.0f);

			DirectX::XMFLOAT3 ToFloat3(const Vector3& value) noexcept
			{
				return DirectX::XMFLOAT3(value.x, value.y, value.z);
			}
		}

		DebugRenderer::DebugRenderer(Collider* collider) noexcept
			: m_collider(collider)
		{
		}

		void DebugRenderer::Init()
		{
			// 対象の寿命とTransformをそろえるため、同一GameObjectの対応形状だけを許可する。
			if (!m_collider) {
				LogError("DebugRendererにColliderが設定されていません。");
				return;
			}

			if (!m_owner || m_collider->GetOwner() != m_owner) {
				LogError("DebugRendererと対象Colliderは同じGameObjectへ追加してください。");
				return;
			}

			if (!dynamic_cast<BoxCollider*>(m_collider) &&
				!dynamic_cast<SphereCollider*>(m_collider) &&
				!dynamic_cast<CapsuleCollider*>(m_collider)) {
				LogError("DebugRendererが対応していないColliderです。");
				return;
			}

			if (!EnsureShader() || !CreateVertexBuffer()) {
				return;
			}

			m_isReady = true;
		}

		void DebugRenderer::Draw()
		{
			// 当たり判定の線は、影を落とさない。反射のプローブにも映さない。深度の下描き（環境光の遮蔽の元）にも入れない。
			if (Renderer::IsDepthOnlyPass() || Renderer::IsProbeCapture()) {
				return;
			}
			// 非アクティブなColliderや、初期化に失敗したComponentは描画しない。
			if (!m_isReady || !m_collider || !m_collider->IsActive() ||
				!m_shader || !m_shader->IsLoaded() || !m_vertexBuffer) {
				return;
			}

			ID3D11DeviceContext* context = Renderer::GetDeviceContext();
			if (!context) {
				return;
			}

			// Colliderが同期済みのワールド境界を、形状ごとの線分一覧へ変換する。
			std::array<DebugVertex, MaxVertexCount> vertices{};
			std::size_t vertexCount = 0;
			if (dynamic_cast<BoxCollider*>(m_collider)) {
				vertexCount = BuildBoxVertices(vertices);
			}
			else if (dynamic_cast<SphereCollider*>(m_collider)) {
				vertexCount = BuildSphereVertices(vertices);
			}
			else if (dynamic_cast<CapsuleCollider*>(m_collider)) {
				vertexCount = BuildCapsuleVertices(vertices);
			}

			if (vertexCount == 0 || vertexCount > vertices.size()) {
				return;
			}

			// 初期化時に作ったGPUバッファへ、今フレームのCollider形状だけを書き込む。
			D3D11_MAPPED_SUBRESOURCE mappedResource{};
			const HRESULT mapResult = context->Map(
				m_vertexBuffer.Get(),
				0,
				D3D11_MAP_WRITE_DISCARD,
				0,
				&mappedResource);
			if (FAILED(mapResult) || !mappedResource.pData) {
				return;
			}

			std::memcpy(
				mappedResource.pData,
				vertices.data(),
				sizeof(DebugVertex) * vertexCount);
			context->Unmap(m_vertexBuffer.Get(), 0);

			if (!m_shader->Bind()) {
				return;
			}

			constexpr UINT stride = sizeof(DebugVertex);
			constexpr UINT offset = 0;
			ID3D11Buffer* vertexBuffer = m_vertexBuffer.Get();
			context->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);
			context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);

			// Shader側で深度を最前面にしているため、深度書き込みを有効にして線を残す。
			Renderer::SetDepthEnable(true);
			context->Draw(static_cast<UINT>(vertexCount), 0);
		}

		void DebugRenderer::Uninit()
		{
			m_isReady = false;
			m_vertexBuffer.Reset();
			m_shader.reset();
			m_collider = nullptr;
		}

		bool DebugRenderer::EnsureShader()
		{
			// キャッシュが壊れている場合だけ破棄し、同じEngine内蔵Shaderを全表示で共有する。
			const std::shared_ptr<Resource::ShaderResource> cachedShader =
				Manager::ShaderManager::Instance().Get(DebugShaderKey);
			if (cachedShader && !cachedShader->IsLoaded()) {
				Manager::ShaderManager::Instance().Unload(DebugShaderKey);
			}

			const std::vector<D3D11_INPUT_ELEMENT_DESC> inputElements = {
				{
					"POSITION",
					0,
					DXGI_FORMAT_R32G32B32_FLOAT,
					0,
					static_cast<UINT>(offsetof(DebugVertex, Position)),
					D3D11_INPUT_PER_VERTEX_DATA,
					0
				},
				{
					"COLOR",
					0,
					DXGI_FORMAT_R32G32B32A32_FLOAT,
					0,
					static_cast<UINT>(offsetof(DebugVertex, Color)),
					D3D11_INPUT_PER_VERTEX_DATA,
					0
				}
			};

			m_shader = Manager::ShaderManager::Instance().Load(
				DebugShaderKey,
				DebugShaderPath,
				inputElements);
			if (!m_shader || !m_shader->IsLoaded()) {
				LogError(
					std::string("Colliderデバッグシェーダーの読み込みに失敗しました: ") +
					Manager::ShaderManager::Instance().GetLastError());
				return false;
			}

			return true;
		}

		bool DebugRenderer::CreateVertexBuffer()
		{
			ID3D11Device* device = Renderer::GetDevice();
			if (!device) {
				LogError("Rendererの初期化前にDebugRendererを追加しようとしました。");
				return false;
			}

			// 頂点数は形状ごとに変わるため、CPUから毎フレーム書き替えられるBufferにする。
			D3D11_BUFFER_DESC bufferDescription{};
			bufferDescription.ByteWidth =
				static_cast<UINT>(sizeof(DebugVertex) * MaxVertexCount);
			bufferDescription.Usage = D3D11_USAGE_DYNAMIC;
			bufferDescription.BindFlags = D3D11_BIND_VERTEX_BUFFER;
			bufferDescription.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

			const HRESULT result = device->CreateBuffer(
				&bufferDescription,
				nullptr,
				m_vertexBuffer.GetAddressOf());
			if (FAILED(result)) {
				LogError("Colliderデバッグ描画用の頂点バッファ作成に失敗しました。");
				return false;
			}

			return true;
		}

		std::size_t DebugRenderer::BuildBoxVertices(
			std::array<DebugVertex, MaxVertexCount>& vertices) const noexcept
		{
			const auto* boxCollider = dynamic_cast<const BoxCollider*>(m_collider);
			if (!boxCollider || !boxCollider->HasValidBounds()) {
				return 0;
			}

			const OrientedBoundingBox& bounds = boxCollider->GetWorldBounds();
			std::array<Vector3, 8> corners{};
			for (std::size_t index = 0; index < corners.size(); ++index) {
				const float xSign = (index & 1) != 0 ? 1.0f : -1.0f;
				const float ySign = (index & 2) != 0 ? 1.0f : -1.0f;
				const float zSign = (index & 4) != 0 ? 1.0f : -1.0f;

				corners[index] =
					bounds.Center +
					bounds.Axis[0] * (bounds.HalfExtents.x * xSign) +
					bounds.Axis[1] * (bounds.HalfExtents.y * ySign) +
					bounds.Axis[2] * (bounds.HalfExtents.z * zSign);
			}

			// 各組は、箱の8頂点を結ぶ12本の辺を表す。
			constexpr std::array<std::array<std::size_t, 2>, 12> edges = { {
				{ 0, 1 }, { 2, 3 }, { 4, 5 }, { 6, 7 },
				{ 0, 2 }, { 1, 3 }, { 4, 6 }, { 5, 7 },
				{ 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 }
			} };

			std::size_t vertexIndex = 0;
			for (const auto& edge : edges) {
				vertices[vertexIndex++] = {
					ToFloat3(corners[edge[0]]),
					DebugLineColor
				};
				vertices[vertexIndex++] = {
					ToFloat3(corners[edge[1]]),
					DebugLineColor
				};
			}
			return vertexIndex;
		}

		std::size_t DebugRenderer::BuildSphereVertices(
			std::array<DebugVertex, MaxVertexCount>& vertices) const noexcept
		{
			const auto* sphereCollider = dynamic_cast<const SphereCollider*>(m_collider);
			if (!sphereCollider || !sphereCollider->HasValidBounds()) {
				return 0;
			}

			const BoundingSphere& bounds = sphereCollider->GetWorldBounds();
			if (bounds.Radius <= 0.0f) {
				return 0;
			}

			// XY・XZ・YZの3つの大円を描き、どの角度からも球形を確認できるようにする。
			std::size_t vertexIndex = 0;
			for (std::size_t circle = 0; circle < 3; ++circle) {
				for (std::size_t segment = 0; segment < SphereSegments; ++segment) {
					const float firstAngle =
						2.0f * PI * static_cast<float>(segment) /
						static_cast<float>(SphereSegments);
					const float secondAngle =
						2.0f * PI * static_cast<float>(segment + 1) /
						static_cast<float>(SphereSegments);

					const float firstCos = std::cos(firstAngle) * bounds.Radius;
					const float firstSin = std::sin(firstAngle) * bounds.Radius;
					const float secondCos = std::cos(secondAngle) * bounds.Radius;
					const float secondSin = std::sin(secondAngle) * bounds.Radius;

					Vector3 firstPoint;
					Vector3 secondPoint;
					switch (circle) {
					case 0:
						firstPoint = bounds.Center + Vector3(firstCos, firstSin, 0.0f);
						secondPoint = bounds.Center + Vector3(secondCos, secondSin, 0.0f);
						break;
					case 1:
						firstPoint = bounds.Center + Vector3(firstCos, 0.0f, firstSin);
						secondPoint = bounds.Center + Vector3(secondCos, 0.0f, secondSin);
						break;
					default:
						firstPoint = bounds.Center + Vector3(0.0f, firstCos, firstSin);
						secondPoint = bounds.Center + Vector3(0.0f, secondCos, secondSin);
						break;
					}

					vertices[vertexIndex++] = {
						ToFloat3(firstPoint),
						DebugLineColor
					};
					vertices[vertexIndex++] = {
						ToFloat3(secondPoint),
						DebugLineColor
					};
				}
			}

			return vertexIndex;
		}

		std::size_t DebugRenderer::BuildCapsuleVertices(
			std::array<DebugVertex, MaxVertexCount>& vertices) const noexcept
		{
			const auto* capsuleCollider =
				dynamic_cast<const CapsuleCollider*>(m_collider);
			if (!capsuleCollider || !capsuleCollider->HasValidBounds()) {
				return 0;
			}

			const BoundingCapsule& bounds =
				capsuleCollider->GetWorldBounds();
			if (bounds.Radius <= 0.0f) {
				return 0;
			}

			Vector3 axis = bounds.Axis;
			if (axis.LengthSquared() <= 0.0f) {
				return 0;
			}
			axis.Normalize();

			// Capsule軸と平行にならない基準軸から、断面円用の直交2軸を作る。
			const Vector3 reference =
				std::abs(axis.Dot(Vector3::UnitY)) < 0.99f
				? Vector3::UnitY
				: Vector3::UnitX;
			Vector3 radial0 = axis.Cross(reference);
			radial0.Normalize();
			Vector3 radial1 = axis.Cross(radial0);
			radial1.Normalize();

			std::size_t vertexIndex = 0;
			const auto addLine = [&](const Vector3& first, const Vector3& second) {
				vertices[vertexIndex++] = {
					ToFloat3(first),
					DebugLineColor
				};
				vertices[vertexIndex++] = {
					ToFloat3(second),
					DebugLineColor
				};
			};

			// 中心線の両端に、Y軸へ直交する断面円を描く。
			const bool hasCylinder =
				(bounds.PointB - bounds.PointA).LengthSquared() > 1.0e-8f;
			const std::size_t ringCount = hasCylinder ? 2 : 1;
			for (std::size_t ring = 0; ring < ringCount; ++ring) {
				const Vector3 ringCenter =
					ring == 0 ? bounds.PointA : bounds.PointB;
				for (std::size_t segment = 0;
					segment < CapsuleSegments;
					++segment) {
					const float firstAngle =
						2.0f * PI * static_cast<float>(segment) /
						static_cast<float>(CapsuleSegments);
					const float secondAngle =
						2.0f * PI * static_cast<float>(segment + 1) /
						static_cast<float>(CapsuleSegments);

					const Vector3 firstPoint =
						ringCenter +
						(radial0 * std::cos(firstAngle) +
							radial1 * std::sin(firstAngle)) *
							bounds.Radius;
					const Vector3 secondPoint =
						ringCenter +
						(radial0 * std::cos(secondAngle) +
							radial1 * std::sin(secondAngle)) *
							bounds.Radius;
					addLine(firstPoint, secondPoint);
				}
			}

			// 円柱部分を4本の直線で表す。
			if (hasCylinder) {
				for (const Vector3& radial : {
					radial0,
					-radial0,
					radial1,
					-radial1 }) {
					addLine(
						bounds.PointA + radial * bounds.Radius,
						bounds.PointB + radial * bounds.Radius);
				}
			}

			// 直交する2平面へ上下の半円を描き、丸い先端を表す。
			constexpr std::size_t HemisphereSegments =
				CapsuleSegments / 2;
			for (const Vector3& radial : { radial0, radial1 }) {
				for (std::size_t cap = 0; cap < 2; ++cap) {
					const Vector3 capCenter =
						cap == 0 ? bounds.PointA : bounds.PointB;
					const float axisSign = cap == 0 ? -1.0f : 1.0f;

					for (std::size_t segment = 0;
						segment < HemisphereSegments;
						++segment) {
						const float firstAngle =
							PI * static_cast<float>(segment) /
							static_cast<float>(HemisphereSegments);
						const float secondAngle =
							PI * static_cast<float>(segment + 1) /
							static_cast<float>(HemisphereSegments);

						const Vector3 firstPoint =
							capCenter +
							(radial * std::cos(firstAngle) +
								axis * (std::sin(firstAngle) * axisSign)) *
								bounds.Radius;
						const Vector3 secondPoint =
							capCenter +
							(radial * std::cos(secondAngle) +
								axis * (std::sin(secondAngle) * axisSign)) *
								bounds.Radius;
						addLine(firstPoint, secondPoint);
					}
				}
			}

			return vertexIndex;
		}
	} // namespace Component
} // namespace Engine
