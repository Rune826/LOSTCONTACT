#include "SkinnedModelRenderer.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../Transform/Transform.h"
#include "../../GameObject/GameObject.h"
#include "../../Manager/AnimationManager/AnimationManager.h"
#include "../../Manager/ShaderManager/ShaderManager.h"
#include "../../Renderer/GraphicsSettings/GraphicsSettings.h"
#include "../../Renderer/Renderer.h"
#include "../../Resource/Material/MaterialResource.h"
#include "../../Resource/Model/SkinnedModelResource/SkinnedModelResource.h"
#include "../../Resource/Shader/ShaderResource.h"
#include "../../Resource/Texture/TextureResource.h"
#include "../../Utility/Debug/Debug.h"
#include "../../Utility/FrameProfiler/FrameProfiler.h"

namespace Engine {
	namespace Component {
		namespace {
			// ゲーム側から見えない、スキンモデル描画専用の予約キーとHLSL。
			constexpr const char* ShaderKey = "__engine_builtin_model_skinned";
			constexpr const char* ShaderPath = "Shaders/Builtin/ModelSkinned.hlsl";
		}

		SkinnedModelRenderer::SkinnedModelRenderer(std::filesystem::path filePath)
			: m_requestedFilePath(std::move(filePath))
		{
		}

		void SkinnedModelRenderer::Init()
		{
			if (m_owner) {
				m_transform = m_owner->GetComponent<Transform>();
				if (!m_transform) {
					// SkinnedModelRendererだけ追加された場合も描画位置を持てるようTransformを補う。
					m_transform = m_owner->AddComponent<Transform>();
				}
			}

			m_model = Manager::AnimationManager::Instance().LoadModel(m_requestedFilePath);
			if (!m_model) {
				m_lastError = Manager::AnimationManager::Instance().GetLastError();
				LogError(m_lastError);
				return;
			}

			// Animatorが姿勢を渡すまでは、頂点を動かさない単位行列を入れておき、読み込んだままの形（バインド姿勢）で描く。
			m_skinMatrices.assign(m_model->GetBones().size(), Matrix4x4::Identity);

			// SkinnedVertexとHLSLのVSInputを結び付ける入力レイアウトでコンパイルする（同じキーなら2体目以降は共有）。
			m_shader = Manager::ShaderManager::Instance().Load(
				ShaderKey,
				ShaderPath,
				Resource::SkinnedModelResource::GetInputLayout());
			if (!m_shader || !m_shader->IsLoaded()) {
				m_lastError =
					"スキンモデル用シェーダーの読み込みに失敗しました: " +
					Manager::ShaderManager::Instance().GetLastError();
				LogError(m_lastError);
				return;
			}
			m_lastError.clear();
		}

		void SkinnedModelRenderer::Draw()
		{
			if (!IsReady()) {
				return;
			}

			ID3D11DeviceContext* context = Renderer::GetDeviceContext();
			if (!context || !m_shader->Bind()) {
				return;
			}

			// 見た目用の追加行列（縮尺・向き）、GameObjectのTransformの順に適用する。骨による変形はシェーダーが先に行う。
			Matrix4x4 worldMatrix = m_modelOffset * m_transform->GetMatrix();
			Renderer::SetWorldMatrix(&worldMatrix);
			Renderer::SetBoneMatrices(m_skinMatrices.data(), static_cast<uint32_t>(m_skinMatrices.size()));

			context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			// 骨で形が変わるので、物を包む球を決めにくい。数が少ない（人物だけ）ので、全部の明かりを調べさせる。
			const bool isDepthOnly = Renderer::IsDepthOnlyPass();
			if (!isDepthOnly) {
				// 補助光を持っていれば、このモデルだけへ一緒に送る（持っていなければ 0 が送られ、前の物の補助光は残らない）。
				const ObjectFillLight fill{ m_fillDirection, m_fillRadiance };
				Renderer::SetAllObjectLights(m_hasFillLight ? &fill : nullptr);
			}
			// ワールド行列と明かりの一覧を、まとめて1回送る。
			Renderer::CommitObjectConstants();

			constexpr UINT stride = sizeof(Resource::SkinnedVertex);
			constexpr UINT offset = 0;
			for (const Resource::ModelMesh& mesh : m_model->GetMeshes()) {
				ID3D11Buffer* vertexBuffer = mesh.VertexBuffer.Get();
				context->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);
				context->IASetIndexBuffer(mesh.IndexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
				// 影の地図・深度の下描きへ描いている間は、距離（深度）だけが要る。画像と材質は使われないので、設定しない。
				if (isDepthOnly) {
					context->DrawIndexed(mesh.IndexCount, 0, 0);
					FrameProfiler::Instance().Add(FrameProfiler::Counter::DrawCalls);
					FrameProfiler::Instance().Add(Renderer::IsShadowPass()
						? FrameProfiler::Counter::ShadowDrawCalls : FrameProfiler::Counter::PrepassDrawCalls);
					continue;
				}

				// 材質ごとの画像を貼る。画像が無い材質は、前の描画の画像が残らないよう外してから材質の色だけで描く。
				const std::shared_ptr<Resource::TextureResource>& texture =
					m_model->GetDiffuseTexture(mesh.MaterialIndex);
				const bool textureEnabled = texture && texture->Bind(0);
				if (!textureEnabled) {
					Resource::TextureResource::Unbind(0);
				}

				// 共有MaterialResourceは書き換えず、この描画だけ色と透明度を反映する。
				Resource::MaterialData material =
					m_model->GetMaterial(mesh.MaterialIndex).GetData();
				// 法線・ORM・発光の画像も貼る。
				const std::int32_t companionBits =
					Resource::BindCompanionTextures(
						&m_model->GetCompanionTextures(mesh.MaterialIndex), GraphicsSettings::Instance().Get().AreNormalMapsEnabled(), material);
				material.TextureEnabled = (textureEnabled ? Resource::MaterialData::TextureDiffuseBit : 0) | companionBits;
				material.Diffuse.x *= m_colorTint.x;
				material.Diffuse.y *= m_colorTint.y;
				material.Diffuse.z *= m_colorTint.z;
				material.Diffuse.w = std::clamp(material.Diffuse.w * m_opacity, 0.0f, 1.0f);
				Renderer::SetMaterial(material);
				context->DrawIndexed(mesh.IndexCount, 0, 0);
				FrameProfiler::Instance().Add(FrameProfiler::Counter::DrawCalls);
			}
		}

		void SkinnedModelRenderer::Uninit()
		{
			// shared_ptrを手放すだけで、他Componentが共有中のGPU Resourceは維持される。
			m_transform = nullptr;
			m_model.reset();
			m_shader.reset();
			m_skinMatrices.clear();
			m_lastError.clear();
		}

		void SkinnedModelRenderer::SetOpacity(float opacity) noexcept
		{
			if (!std::isfinite(opacity)) {
				return;
			}
			m_opacity = std::clamp(opacity, 0.0f, 1.0f);
		}

		void SkinnedModelRenderer::SetSkinMatrices(const std::vector<Matrix4x4>& matrices)
		{
			if (!m_model || matrices.size() != m_model->GetBones().size()) {
				return;
			}
			m_skinMatrices = matrices;
		}

		bool SkinnedModelRenderer::IsReady() const noexcept
		{
			return m_transform &&
				m_model && m_model->IsLoaded() &&
				m_shader && m_shader->IsLoaded();
		}
	} // namespace Component
} // namespace Engine
