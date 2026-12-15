//! @file ModelRenderer.cpp
//! @brief ModelRendererコンポーネントの実装

#include "ModelRenderer.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../Transform/Transform.h"
#include "../../Reflection/PropertyVisitor.h"
#include "../../GameObject/GameObject.h"
#include "../../Manager/ModelManager/ModelManager.h"
#include "../../Manager/ShaderManager/ShaderManager.h"
#include "../../Renderer/GraphicsSettings/GraphicsSettings.h"
#include "../../Renderer/Renderer.h"
#include "../../Resource/Material/MaterialResource.h"
#include "../../Resource/Model/ModelResource.h"
#include "../../Resource/Shader/ShaderResource.h"
#include "../../Resource/Texture/TextureResource.h"
#include "../../Utility/Debug/Debug.h"
#include "../../Utility/FrameProfiler/FrameProfiler.h"

namespace Engine {
	namespace Component {
		namespace {
			//! ゲーム側から見えない、標準モデル描画専用のシェーダーの予約キー。
			constexpr const char* DefaultShaderKey = "__engine_builtin_model_lit";
			//! 標準モデル描画専用のHLSLのパス。
			constexpr const char* DefaultShaderPath = "Shaders/Builtin/ModelLit.hlsl";
			//! 長さの2乗がこれ以下のクォータニオンを、長さがほぼ0とみなす。
			//! @detail 長さがほぼ0のクォータニオンを正規化すると不正な値になるため、判定に使う。
			constexpr float RotationEpsilon = 1.0e-8f;
		}

		//----------------------------------------------------------------------------
		//! モデルのファイルを指定して作る。読み込みはInitで行う。
		//----------------------------------------------------------------------------
		ModelRenderer::ModelRenderer(std::filesystem::path filePath)
			: m_requestedFilePath(std::move(filePath))
		{
		}

		//----------------------------------------------------------------------------
		//! 読み込み済みのモデルを指定して作る。
		//----------------------------------------------------------------------------
		ModelRenderer::ModelRenderer(
			std::shared_ptr<Resource::ModelResource> model) noexcept
			: m_model(std::move(model))
		{
		}

		//----------------------------------------------------------------------------
		//! Transformを探し（無ければ足し）、モデルと標準シェーダーを読み込む。
		//! @detail 描けない理由があれば、エラーを出してGetLastErrorへ残す。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 見えている時だけ、明かり・材質・画像を設定してメッシュごとに描く。
		//! @detail 映る範囲の外・画面上で小さすぎる物は描かない。影の地図・深度の下描きへ描いている間は、距離（深度）だけを描く。
		//----------------------------------------------------------------------------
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
			// 補助光を持っていれば、このモデルだけへ一緒に送る。
			if (!isDepthOnly) {
				const ObjectFillLight fill{ m_fillDirection, m_fillRadiance };
				const ObjectFillLight* fillLight = m_hasFillLight ? &fill : nullptr;
				if (sphereRadius > 0.0f) {
					Renderer::SetObjectLights(sphereCenter, sphereRadius, fillLight);
				}
				else {
					Renderer::SetAllObjectLights(fillLight);
				}
			}
			// ワールド行列と明かりの一覧を、まとめて1回送る。
			Renderer::CommitObjectConstants();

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
				// モデルが材質ごとに持つ画像を貼る（部品ごとに違う画像を使うキットのモデル）。
				// 無ければ、前の描画の画像が残らないよう外してから、材質の色だけで描く。
				const std::shared_ptr<Resource::TextureResource>& texture =
					m_model->GetDiffuseTexture(mesh.MaterialIndex);
				const bool textureEnabled = texture && texture->Bind(0);
				if (!textureEnabled) {
					Resource::TextureResource::Unbind(0);
				}
				else {
					// 材質の画像の色をそのまま出す（材質の拡散色を掛けない。スキンモデルと同じ扱い）。
					material.Diffuse.x = 1.0f;
					material.Diffuse.y = 1.0f;
					material.Diffuse.z = 1.0f;
				}
				// 法線・ORM・発光の画像も貼る。
				const std::int32_t companionBits = Resource::BindCompanionTextures(
					&m_model->GetCompanionTextures(mesh.MaterialIndex), GraphicsSettings::Instance().Get().AreNormalMapsEnabled(), material);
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

		//----------------------------------------------------------------------------
		//! モデルとシェーダーを手放し、個体ごとの状態を初期値へ戻す。
		//! @detail 補助光の設定は戻さない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! ファイルのパスを指定してモデルを差し替える。
		//! @detail 使えるシェーダーが無ければ、標準シェーダーを読み込み直す。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 読み込み済みのモデルへ差し替える。
		//! @detail 使えるシェーダーが無ければ、標準シェーダーを読み込み直す。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! モデルのファイルのパスを返す。
		//----------------------------------------------------------------------------
		const std::filesystem::path& ModelRenderer::GetModelFilePath() const noexcept
		{
			return m_model ? m_model->GetFilePath() : m_requestedFilePath;
		}

		//----------------------------------------------------------------------------
		//! GameObjectのTransformへ影響させず、描画モデルだけに回転を追加する。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 描画モデルだけに追加する回転を、X・Y・Z軸の角度で設定する。角度の単位はラジアン。
		//----------------------------------------------------------------------------
		void ModelRenderer::SetRotationOffsetEuler(
			const Vector3& eulerAngles) noexcept
		{
			// DirectXではY軸回転、X軸回転、Z軸回転の順で引数を渡す。
			m_rotationOffset = Quaternion::CreateFromYawPitchRoll(
				eulerAngles.y,
				eulerAngles.x,
				eulerAngles.z);
		}

		//----------------------------------------------------------------------------
		//! 描画モデルだけに追加する回転を、X・Y・Z軸の角度で返す。角度の単位はラジアン。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! このModelRendererだけに適用する透明度を0.0～1.0で設定する。
		//----------------------------------------------------------------------------
		void ModelRenderer::SetOpacity(float opacity) noexcept
		{
			if (!std::isfinite(opacity)) {
				return;
			}

			m_opacity = std::clamp(opacity, 0.0f, 1.0f);
		}

		//----------------------------------------------------------------------------
		//! 透明度と色・金属・粗さの置き換えを、同じ種類のGameObjectで共通の調整値としてvisitorへ渡す。モデルのパスは表示だけ。
		//----------------------------------------------------------------------------
		void ModelRenderer::Reflect(Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Reflection::PropertyScope::Kind);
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

		//----------------------------------------------------------------------------
		//! 標準シェーダー以外が必要な場合だけ、任意シェーダーを上書き設定する。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 上書きしたシェーダーを外し、標準シェーダーへ戻す。
		//----------------------------------------------------------------------------
		bool ModelRenderer::ClearShaderOverride()
		{
			m_shaderOverride.reset();
			if (!EnsureDefaultShader()) {
				return false;
			}

			RefreshStateError();
			return m_lastError.empty();
		}

		//----------------------------------------------------------------------------
		//! 描く時に使うシェーダーを返す。
		//----------------------------------------------------------------------------
		std::shared_ptr<Resource::ShaderResource>
			ModelRenderer::GetActiveShader() const noexcept
		{
			if (m_shaderOverride && m_shaderOverride->IsLoaded()) {
				return m_shaderOverride;
			}
			return m_defaultShader;
		}

		//----------------------------------------------------------------------------
		//! 標準シェーダーで描くかを返す。
		//----------------------------------------------------------------------------
		bool ModelRenderer::IsUsingDefaultShader() const noexcept
		{
			return !m_shaderOverride || !m_shaderOverride->IsLoaded();
		}

		//----------------------------------------------------------------------------
		//! 描画できるかを返す。
		//----------------------------------------------------------------------------
		bool ModelRenderer::IsReady() const noexcept
		{
			const std::shared_ptr<Resource::ShaderResource> activeShader =
				GetActiveShader();
			return m_transform &&
				m_model && m_model->IsLoaded() &&
				activeShader && activeShader->IsLoaded();
		}

		//----------------------------------------------------------------------------
		//! 同じGameObjectのTransformを探す（無ければ足す）。
		//! @detail 持ち主のGameObjectが無ければ、参照を空にする。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 標準シェーダーを読み込む（読み込み済みなら何もしない）。
		//! @detail 同じキーのシェーダーはShaderManagerが共有する。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 今の状態から、描けない理由をm_lastErrorへ入れ直す（描けるなら空にする）。
		//! @detail Transform・モデル・モデルの読み込み・シェーダーの順に調べ、最初に見つかった理由だけを残す。
		//----------------------------------------------------------------------------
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
