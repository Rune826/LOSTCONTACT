#include "ModelRenderer.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../TextureRenderer/TextureRenderer.h"
#include "../Transform/Transform.h"
#include "../../Editor/PropertyVisitor.h"
#include "../../GameObject/GameObject.h"
#include "../../Manager/ModelManager/ModelManager.h"
#include "../../Manager/ShaderManager/ShaderManager.h"
#include "../../Renderer/GraphicsSettings.h"
#include "../../Renderer/Renderer.h"
#include "../../Resource/Material/MaterialResource.h"
#include "../../Resource/Model/ModelResource.h"
#include "../../Resource/Shader/ShaderResource.h"
#include "../../Resource/Texture/TextureResource.h"
#include "../../Utility/Debug.h"
#include "../../Utility/FrameProfiler.h"

namespace Engine {
	namespace Component {
		namespace {
			// ゲーム側から見えない、標準モデル描画専用の予約キーとHLSL。
			constexpr const char* DefaultShaderKey = "__engine_builtin_model_lit";
			constexpr const char* DefaultShaderPath = "Shaders/Builtin/ModelLit.hlsl";
			// 長さがほぼ0のクォータニオンを正規化すると不正な値になるため、判定に使う。
			constexpr float RotationEpsilon = 1.0e-8f;
		}

		ModelRenderer::ModelRenderer(std::filesystem::path filePath)
			: m_requestedFilePath(std::move(filePath))
		{
		}

		ModelRenderer::ModelRenderer(
			std::shared_ptr<Resource::ModelResource> model) noexcept
			: m_model(std::move(model))
		{
		}

		void ModelRenderer::Init()
		{
			// 描画に必要なTransform、Model、Shaderを順番に解決する。
			ResolveTransform();

			if (!m_model && !m_requestedFilePath.empty()) {
				if (!SetModel(m_requestedFilePath)) {
					Debug::LogError(m_lastError);
					return;
				}
			}

			// ゲーム側の指定がなくても、Engine内蔵の標準シェーダーを利用できるようにする。
			if (!EnsureDefaultShader()) {
				Debug::LogError(m_lastError);
				return;
			}

			RefreshStateError();
			if (!m_lastError.empty()) {
				Debug::LogError(m_lastError);
			}
		}

		void ModelRenderer::Draw()
		{
			if (!IsReady()) {
				return;
			}

			ID3D11DeviceContext* context = Renderer::GetDeviceContext();
			if (!context) {
				return;
			}

			// Transformで作られた位置・回転・Scaleの行列。
			// モデルだけの補正回転、見た目用の追加行列、GameObjectのTransformの順に適用する。
			const Matrix4x4 rotationOffsetMatrix =
				Matrix4x4::CreateFromQuaternion(m_rotationOffset);
			Matrix4x4 worldMatrix =
				rotationOffsetMatrix * m_poseOffset * m_transform->GetMatrix();

			// 物を包む球（明かりを選ぶのにも使う）。境界が無いモデルは、半径0（＝全部の明かりを調べる）。
			Vector3 sphereCenter = Vector3::Zero;
			float sphereRadius = 0.0f;
			// 見えない物は描かない。モデルを包む箱を、ワールドの球（中心と半径）へ直して、今のカメラ（影の地図へ描いている時は、
			// その光）から映る範囲に入っているかを調べる。映っても、画面上で小さすぎる物は描かない（描画設定）。
			if (m_model->HasBounds()) {
				const Resource::ModelBounds& bounds = m_model->GetBounds();
				const Vector3 center = Vector3::Transform(bounds.Center, worldMatrix);
				// 拡大率は、行列の3つの軸の長さのうち一番大きい物（球が物をはみ出さないように）。
				const float scale = std::sqrt((std::max)({
					worldMatrix._11 * worldMatrix._11 + worldMatrix._12 * worldMatrix._12 + worldMatrix._13 * worldMatrix._13,
					worldMatrix._21 * worldMatrix._21 + worldMatrix._22 * worldMatrix._22 + worldMatrix._23 * worldMatrix._23,
					worldMatrix._31 * worldMatrix._31 + worldMatrix._32 * worldMatrix._32 + worldMatrix._33 * worldMatrix._33 }));
				sphereCenter = center;
				sphereRadius = bounds.Size.Length() * 0.5f * scale;
				// 深度の下描きでは数えない（本番の描画と同じ物を省くので、2回数える事になる）。
				switch (Renderer::TestSphereVisibility(sphereCenter, sphereRadius)) {
				case Renderer::Visibility::OutOfView:
					if (!Renderer::IsDepthPrepass()) {
						FrameProfiler::Instance().Add(FrameProfiler::Counter::CulledOutOfView);
					}
					return;
				case Renderer::Visibility::TooSmall:
					if (!Renderer::IsDepthPrepass()) {
						FrameProfiler::Instance().Add(FrameProfiler::Counter::CulledTooSmall);
					}
					return;
				default:
					break;
				}
			}

			// 個体が選んだShaderをBindし、以降のBuffer・Texture・Materialを組み合わせて描く。
			const std::shared_ptr<Resource::ShaderResource> activeShader =
				GetActiveShader();
			if (!activeShader || !activeShader->Bind()) {
				return;
			}
			Renderer::SetWorldMatrix(&worldMatrix);

			context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

			// 影の地図・深度の下描きへ描いている間は、距離（深度）だけが要る。画像と材質は使われないので、設定しない。
			const bool isDepthOnly = Renderer::IsDepthOnlyPass();
			// この物へ光が届く明かりだけを、画素の計算に使わせる。
			if (!isDepthOnly) {
				if (sphereRadius > 0.0f) {
					Renderer::SetObjectLights(sphereCenter, sphereRadius);
				}
				else {
					Renderer::SetAllObjectLights();
				}
			}

			// 同じGameObjectにTextureRendererがあれば、その画像をモデル表面へ貼り付ける。
			// Componentを追加する順番に描画結果が左右されないよう、Componentの数が変わったら探し直す
			// （毎回探すと、描画のたびに全Componentの型を調べることになる）。
			if (m_owner && m_cachedComponentCount != m_owner->GetComponents().size()) {
				m_cachedComponentCount = m_owner->GetComponents().size();
				m_cachedTextureRenderer = m_owner->GetComponent<TextureRenderer>();
			}
			TextureRenderer* textureRenderer = m_owner ? m_cachedTextureRenderer : nullptr;
			// TextureRendererの画像は、モデル全体に貼る（材質ごとの画像より優先する）。
			const bool hasOverrideTexture = !isDepthOnly &&
				textureRenderer && textureRenderer->IsActive() && textureRenderer->Bind(0);
			if (!hasOverrideTexture && !isDepthOnly) {
				TextureRenderer::Unbind(0);
			}

			constexpr UINT stride = sizeof(Resource::ModelVertex);
			constexpr UINT offset = 0;
			// 共有Model内の各メッシュへ、対応Materialとこの個体のOpacityを適用する。
			for (const Resource::ModelMesh& mesh : m_model->GetMeshes()) {
				ID3D11Buffer* vertexBuffer = mesh.VertexBuffer.Get();
				context->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);
				context->IASetIndexBuffer(mesh.IndexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
				if (isDepthOnly) {
					context->DrawIndexed(mesh.IndexCount, 0, 0);
					FrameProfiler::Instance().Add(FrameProfiler::Counter::DrawCalls);
					FrameProfiler::Instance().Add(Renderer::IsShadowPass()
						? FrameProfiler::Counter::ShadowDrawCalls : FrameProfiler::Counter::PrepassDrawCalls);
					continue;
				}

				// メッシュの材質へテクスチャ使用状態を反映してから描画する。
				Resource::MaterialData material =
					m_model->GetMaterial(mesh.MaterialIndex).GetData();
				// TextureRendererが無ければ、モデルが材質ごとに持つ画像を貼る（部品ごとに違う画像を使うキットのモデル）。
				// どちらも無ければ、材質の色だけで描く。
				bool textureEnabled = hasOverrideTexture;
				// 法線・ORM・発光の画像のビット。TextureRendererの画像を貼った物は、材質の画像と組にならないので使わない。
				std::int32_t companionBits = 0;
				if (!hasOverrideTexture) {
					const std::shared_ptr<Resource::TextureResource>& texture =
						m_model->GetDiffuseTexture(mesh.MaterialIndex);
					textureEnabled = texture && texture->Bind(0);
					if (!textureEnabled) {
						TextureRenderer::Unbind(0);
					}
					else {
						// 材質の画像の色をそのまま出す（材質の拡散色を掛けない。スキンモデルと同じ扱い）。
						material.Diffuse.x = 1.0f;
						material.Diffuse.y = 1.0f;
						material.Diffuse.z = 1.0f;
					}
					companionBits = Resource::BindCompanionTextures(
						&m_model->GetCompanionTextures(mesh.MaterialIndex), GraphicsSettings::Instance().Get().NormalMapsEnabled, material);
				}
				else {
					Resource::BindCompanionTextures(nullptr, true, material);
				}
				material.TextureEnabled = (textureEnabled ? Resource::MaterialData::TextureDiffuseBit : 0) | companionBits;
				// 個体の拡散色が指定されていれば、RGBだけを置き換える。
				if (m_hasDiffuseColorOverride) {
					material.Diffuse.x = m_diffuseColorOverride.x;
					material.Diffuse.y = m_diffuseColorOverride.y;
					material.Diffuse.z = m_diffuseColorOverride.z;
				}
				// 個体の金属・粗さが指定されていれば、置き換える。
				if (m_hasSurfaceOverride) {
					material.Surface.x = std::clamp(m_metallicOverride, 0.0f, 1.0f);
					material.Surface.y = std::clamp(m_roughnessOverride, 0.0f, 1.0f);
				}
				// 共有MaterialResourceは書き換えず、この描画だけ透明度を反映する。
				material.Diffuse.w = std::clamp(
					material.Diffuse.w * m_opacity,
					0.0f,
					1.0f);
				// 個体ごとの演出値は共有MaterialResourceを書き換えず、この描画だけへ渡す。
				material.EffectParameters = m_effectParameters;
				material.EffectHeightBounds[0] = m_effectHeightBounds.x;
				material.EffectHeightBounds[1] = m_effectHeightBounds.y;
				Renderer::SetMaterial(material);
				context->DrawIndexed(mesh.IndexCount, 0, 0);
				FrameProfiler::Instance().Add(FrameProfiler::Counter::DrawCalls);
			}
		}

		void ModelRenderer::Uninit()
		{
			// shared_ptrを手放すだけで、他Componentが共有中のGPU Resourceは維持される。
			m_transform = nullptr;
			m_requestedFilePath.clear();
			m_model.reset();
			m_defaultShader.reset();
			m_shaderOverride.reset();
			m_rotationOffset = Quaternion::Identity;
			m_poseOffset = Matrix4x4::Identity;
			m_opacity = 1.0f;
			m_diffuseColorOverride = Color(1.0f, 1.0f, 1.0f, 1.0f);
			m_hasDiffuseColorOverride = false;
			m_metallicOverride = Resource::MaterialData::DefaultMetallic;
			m_roughnessOverride = Resource::MaterialData::DefaultRoughness;
			m_hasSurfaceOverride = false;
			m_effectParameters = Vector4::Zero;
			m_effectHeightBounds = Vector2::Zero;
			m_lastError.clear();
		}

		bool ModelRenderer::SetModel(const std::filesystem::path& filePath)
		{
			if (filePath.empty()) {
				m_lastError = "モデルのファイルパスが空です。";
				return false;
			}

			auto model = Manager::ModelManager::Instance().Load(filePath);
			if (!model) {
				m_lastError = Manager::ModelManager::Instance().GetLastError();
				return false;
			}

			m_model = std::move(model);
			m_requestedFilePath = m_model->GetFilePath();
			// 初期読み込み失敗後にモデルを差し替えた場合も、標準描画へ復帰できるようにする。
			const std::shared_ptr<Resource::ShaderResource> activeShader =
				GetActiveShader();
			if (!activeShader || !activeShader->IsLoaded()) {
				EnsureDefaultShader();
			}
			RefreshStateError();
			return true;
		}

		bool ModelRenderer::SetModel(
			std::shared_ptr<Resource::ModelResource> model)
		{
			// 不正なリソースでは、現在の有効なモデルを置き換えない。
			if (!model || !model->IsLoaded()) {
				m_lastError = "未読み込みのModelResourceは設定できません。";
				return false;
			}

			m_model = std::move(model);
			m_requestedFilePath = m_model->GetFilePath();
			const std::shared_ptr<Resource::ShaderResource> activeShader =
				GetActiveShader();
			if (!activeShader || !activeShader->IsLoaded()) {
				EnsureDefaultShader();
			}
			RefreshStateError();
			return true;
		}

		const std::filesystem::path& ModelRenderer::GetModelFilePath() const noexcept
		{
			return m_model ? m_model->GetFilePath() : m_requestedFilePath;
		}

		void ModelRenderer::SetRotationOffset(
			const Quaternion& rotation) noexcept
		{
			// 0除算を避けるため、長さがほぼ0なら回転なしとして扱う。
			if (rotation.LengthSquared() > RotationEpsilon) {
				m_rotationOffset = rotation;
				m_rotationOffset.Normalize();
			}
			else {
				m_rotationOffset = Quaternion::Identity;
			}
		}

		void ModelRenderer::SetRotationOffsetEuler(
			const Vector3& eulerAngles) noexcept
		{
			// DirectXではY軸回転、X軸回転、Z軸回転の順で引数を渡す。
			m_rotationOffset = Quaternion::CreateFromYawPitchRoll(
				eulerAngles.y,
				eulerAngles.x,
				eulerAngles.z);
		}

		Vector3 ModelRenderer::GetRotationOffsetEuler() const noexcept
		{
			// クォータニオンからX・Y・Z軸の角度へ戻す。
			const float sinPitch = std::clamp(
				2.0f * (
					m_rotationOffset.w * m_rotationOffset.x -
					m_rotationOffset.y * m_rotationOffset.z),
				-1.0f,
				1.0f);

			const float pitch = std::asin(sinPitch);
			const float yaw = std::atan2(
				2.0f * (
					m_rotationOffset.x * m_rotationOffset.z +
					m_rotationOffset.w * m_rotationOffset.y),
				1.0f - 2.0f * (
					m_rotationOffset.x * m_rotationOffset.x +
					m_rotationOffset.y * m_rotationOffset.y));
			const float roll = std::atan2(
				2.0f * (
					m_rotationOffset.x * m_rotationOffset.y +
					m_rotationOffset.w * m_rotationOffset.z),
				1.0f - 2.0f * (
					m_rotationOffset.x * m_rotationOffset.x +
					m_rotationOffset.z * m_rotationOffset.z));

			return Vector3(pitch, yaw, roll);
		}

		void ModelRenderer::SetOpacity(float opacity) noexcept
		{
			if (!std::isfinite(opacity)) {
				return;
			}

			m_opacity = std::clamp(opacity, 0.0f, 1.0f);
		}

		void ModelRenderer::Reflect(Editor::PropertyVisitor& visitor)
		{
			visitor.SetScope(Editor::PropertyScope::Kind);
			const std::u8string modelPath = GetModelFilePath().generic_u8string();
			visitor.Text("モデル", std::string(modelPath.begin(), modelPath.end()));
			float opacity = m_opacity;
			if (visitor.Float("opacity", "透明度", opacity, { 0.0f, 1.0f, "%.2f" })) {
				SetOpacity(opacity);
			}
			visitor.Bool("hasDiffuseColorOverride", "色を置き換える", m_hasDiffuseColorOverride);
			visitor.ColorValue("diffuseColorOverride", "置き換える色", m_diffuseColorOverride);
			visitor.Bool("hasSurfaceOverride", "金属・粗さを置き換える", m_hasSurfaceOverride);
			visitor.Float("metallic", "金属（0で非金属、1で金属）", m_metallicOverride, { 0.0f, 1.0f, "%.2f" });
			visitor.Float("roughness", "粗さ（0で鏡、1でざらざら）", m_roughnessOverride, { 0.0f, 1.0f, "%.2f" });
		}

		bool ModelRenderer::SetShaderOverride(
			std::shared_ptr<Resource::ShaderResource> shader)
		{
			// 不正なOverrideでは、現在の有効な描画状態を壊さない。
			if (!shader || !shader->IsLoaded()) {
				m_lastError = "未読み込みのShaderResourceはOverrideに設定できません。";
				return false;
			}

			m_shaderOverride = std::move(shader);
			RefreshStateError();
			return true;
		}

		bool ModelRenderer::ClearShaderOverride()
		{
			m_shaderOverride.reset();
			if (!EnsureDefaultShader()) {
				return false;
			}

			RefreshStateError();
			return m_lastError.empty();
		}

		std::shared_ptr<Resource::ShaderResource>
			ModelRenderer::GetActiveShader() const noexcept
		{
			if (m_shaderOverride && m_shaderOverride->IsLoaded()) {
				return m_shaderOverride;
			}
			return m_defaultShader;
		}

		bool ModelRenderer::IsUsingDefaultShader() const noexcept
		{
			return !m_shaderOverride || !m_shaderOverride->IsLoaded();
		}

		bool ModelRenderer::IsReady() const noexcept
		{
			const std::shared_ptr<Resource::ShaderResource> activeShader =
				GetActiveShader();
			return m_transform &&
				m_model && m_model->IsLoaded() &&
				activeShader && activeShader->IsLoaded();
		}

		void ModelRenderer::ResolveTransform()
		{
			if (!m_owner) {
				m_transform = nullptr;
				return;
			}

			m_transform = m_owner->GetComponent<Transform>();
			if (!m_transform) {
				// ModelRendererだけ追加された場合も描画位置を持てるようTransformを補う。
				m_transform = m_owner->AddComponent<Transform>();
			}
		}

		bool ModelRenderer::EnsureDefaultShader()
		{
			if (m_defaultShader && m_defaultShader->IsLoaded()) {
				return true;
			}

			// キャッシュ内のリソースが明示的にUnloadされていた場合だけ作り直す。
			const std::shared_ptr<Resource::ShaderResource> cachedShader =
				Manager::ShaderManager::Instance().Get(DefaultShaderKey);
			if (cachedShader && !cachedShader->IsLoaded()) {
				Manager::ShaderManager::Instance().Unload(DefaultShaderKey);
			}
			// ModelVertexとHLSLのVSInputを結び付ける入力レイアウトでコンパイルする。
			m_defaultShader = Manager::ShaderManager::Instance().Load(
				DefaultShaderKey,
				DefaultShaderPath,
				Resource::ModelResource::GetInputLayout());
			if (!m_defaultShader || !m_defaultShader->IsLoaded()) {
				m_lastError =
					"標準シェーダーの読み込みに失敗しました: " +
					Manager::ShaderManager::Instance().GetLastError();
				return false;
			}
			return true;
		}

		void ModelRenderer::RefreshStateError()
		{
			if (!m_transform) {
				m_lastError = "ModelRendererを所有するGameObjectがありません。";
			}
			else if (!m_model) {
				m_lastError = "ModelRendererにモデルが設定されていません。";
			}
			else if (!m_model->IsLoaded()) {
				m_lastError = "ModelRendererに未読み込みのModelResourceが設定されています。";
			}
			else {
				const std::shared_ptr<Resource::ShaderResource> activeShader =
					GetActiveShader();
				if (!activeShader || !activeShader->IsLoaded()) {
					m_lastError = "ModelRendererで利用できるシェーダーがありません。";
				}
				else {
					m_lastError.clear();
				}
			}
		}
	} // namespace Component
} // namespace Engine
