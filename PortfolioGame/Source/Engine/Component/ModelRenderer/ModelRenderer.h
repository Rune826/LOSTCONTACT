#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "../Component.h"
#include "../../Utility/CommonTypes.h"
#include "../../Resource/Material/MaterialResource.h"

namespace Engine {
	namespace Resource {
		class ModelResource;
		class ShaderResource;
	}

	namespace Component {
		class Transform;

		// ModelResourceを、所有GameObjectのTransformに合わせて描画するコンポーネント。
		// 通常はEngine内蔵の標準シェーダー(ModelLit)を使うため、ゲーム側でシェーダーを指定する必要はない。
		// Model・Shaderはshared_ptrで共有し、透明度など個体固有の状態だけを保持する。
		class ModelRenderer : public Component {
		public:
			ModelRenderer() = delete;
			explicit ModelRenderer(std::filesystem::path filePath);
			explicit ModelRenderer(
				std::shared_ptr<Resource::ModelResource> model) noexcept;

			void Init() override;
			void Draw() override;
			void Uninit() override;
			// 透明度1未満なら、GameObjectManagerの半透明パスへ自動的に振り分ける。
			RenderPass GetRenderPass() const noexcept override {
				return m_opacity < 1.0f
					? RenderPass::Transparent
					: RenderPass::Opaque;
			}

			// パス指定時はModelManagerを通して同じモデルを共有する。
			bool SetModel(const std::filesystem::path& filePath);
			bool SetModel(std::shared_ptr<Resource::ModelResource> model);
			const std::shared_ptr<Resource::ModelResource>& GetModel() const noexcept {
				return m_model;
			}
			const std::filesystem::path& GetModelFilePath() const noexcept;

			// GameObjectのTransformへ影響させず、描画モデルだけに回転を追加する。
			void SetRotationOffset(const Quaternion& rotation) noexcept;
			const Quaternion& GetRotationOffset() const noexcept {
				return m_rotationOffset;
			}
			// X・Y・Z軸の角度で回転を設定・取得する。角度の単位はラジアン。
			void SetRotationOffsetEuler(const Vector3& eulerAngles) noexcept;
			Vector3 GetRotationOffsetEuler() const noexcept;

			// Transform・Collider・カメラへ影響させず、見た目だけを動かす追加行列。
			// 回転補正でモデルの向きをそろえた後、GameObjectのローカル空間(+Z=前)で掛ける。
			void SetPoseOffset(const Matrix4x4& matrix) noexcept {
				m_poseOffset = matrix;
			}
			const Matrix4x4& GetPoseOffset() const noexcept {
				return m_poseOffset;
			}
			void ClearPoseOffset() noexcept {
				m_poseOffset = Matrix4x4::Identity;
			}

			// このModelRendererだけに適用する透明度を0.0～1.0で設定する。
			// 共有しているModelResourceのマテリアルは変更しない。
			void SetOpacity(float opacity) noexcept;
			float GetOpacity() const noexcept { return m_opacity; }

			// このModelRendererだけ、全メッシュの拡散色(RGB)を指定色へ置き換える。
			// 同じモデルを共有する別個体と色を分けるためのもので、αは元のマテリアルと透明度に従う。
			void SetDiffuseColorOverride(const Color& color) noexcept {
				m_diffuseColorOverride = color;
				m_hasDiffuseColorOverride = true;
			}
			void ClearDiffuseColorOverride() noexcept {
				m_hasDiffuseColorOverride = false;
			}
			bool HasDiffuseColorOverride() const noexcept {
				return m_hasDiffuseColorOverride;
			}
			const Color& GetDiffuseColorOverride() const noexcept {
				return m_diffuseColorOverride;
			}

			// このModelRendererだけ、全メッシュの金属（0〜1）と粗さ（0〜1）を指定の値へ置き換える。
			// 材質の情報を持たないモデル（立方体を伸ばした隠れ場所・目標地点など）に、表面の性質を与えるのに使う。
			void SetSurfaceOverride(float metallic, float roughness) noexcept {
				m_metallicOverride = metallic;
				m_roughnessOverride = roughness;
				m_hasSurfaceOverride = true;
			}
			void ClearSurfaceOverride() noexcept {
				m_hasSurfaceOverride = false;
			}
			bool HasSurfaceOverride() const noexcept {
				return m_hasSurfaceOverride;
			}
			float GetMetallicOverride() const noexcept { return m_metallicOverride; }
			float GetRoughnessOverride() const noexcept { return m_roughnessOverride; }

			// このモデルだけを照らす補助光（影なしの平行光。床や壁は照らさない）。
			// toLight は面から光へ向かう向き（ワールド）、radiance は色 × 明るさ。プレイヤーが持つ銃を、体と同じに照らすのに使う。
			void SetFillLight(const Vector3& toLight, const Vector3& radiance) noexcept {
				m_fillDirection = toLight;
				m_fillRadiance = radiance;
				m_hasFillLight = true;
			}
			void ClearFillLight() noexcept { m_hasFillLight = false; }
			bool HasFillLight() const noexcept { return m_hasFillLight; }

			// 任意のシェーダーへ渡す個体ごとの演出パラメータ。
			// 標準ModelLitは値を使わず、専用シェーダーだけが解釈する。
			void SetEffectParameters(const Vector4& parameters) noexcept {
				m_effectParameters = parameters;
			}
			const Vector4& GetEffectParameters() const noexcept {
				return m_effectParameters;
			}

			// 演出シェーダーが掃引を正規化するための基準値。
			// x=メッシュローカルの下端Y、y=メッシュローカルの高さ。
			void SetEffectHeightBounds(const Vector2& bounds) noexcept {
				m_effectHeightBounds = bounds;
			}
			const Vector2& GetEffectHeightBounds() const noexcept {
				return m_effectHeightBounds;
			}

			void ClearEffectParameters() noexcept {
				m_effectParameters = Vector4::Zero;
				m_effectHeightBounds = Vector2::Zero;
			}

			// 標準シェーダー以外が必要な場合だけ、任意シェーダーを上書き設定する。
			bool SetShaderOverride(std::shared_ptr<Resource::ShaderResource> shader);
			bool ClearShaderOverride();
			const std::shared_ptr<Resource::ShaderResource>& GetShaderOverride() const noexcept {
				return m_shaderOverride;
			}
			std::shared_ptr<Resource::ShaderResource> GetActiveShader() const noexcept;
			bool IsUsingDefaultShader() const noexcept;

			// 透明度と色の置き換えを、同じ種類のGameObjectで共通の調整値として出す。モデルのパスは表示だけ。
			const char* GetTypeName() const noexcept override { return "ModelRenderer"; }
			void Reflect(Reflection::PropertyVisitor& visitor) override;

			// Transform・Model・有効なShaderがすべてそろっている場合だけ描画可能。
			bool IsReady() const noexcept;
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			void ResolveTransform();
			bool EnsureDefaultShader();
			void RefreshStateError();

			Transform* m_transform = nullptr; // 同じGameObjectが所有する非所有参照。
			std::filesystem::path m_requestedFilePath;
			std::shared_ptr<Resource::ModelResource> m_model;
			std::shared_ptr<Resource::ShaderResource> m_defaultShader;
			std::shared_ptr<Resource::ShaderResource> m_shaderOverride;
			Quaternion m_rotationOffset = Quaternion::Identity;
			Matrix4x4 m_poseOffset = Matrix4x4::Identity;
			float m_opacity = 1.0f;
			Color m_diffuseColorOverride = Color(1.0f, 1.0f, 1.0f, 1.0f);
			bool m_hasDiffuseColorOverride = false;
			float m_metallicOverride = Resource::MaterialData::DefaultMetallic;
			float m_roughnessOverride = Resource::MaterialData::DefaultRoughness;
			bool m_hasSurfaceOverride = false;
			Vector3 m_fillDirection = Vector3::Zero;
			Vector3 m_fillRadiance = Vector3::Zero;
			bool m_hasFillLight = false;
			Vector4 m_effectParameters = Vector4::Zero;
			Vector2 m_effectHeightBounds = Vector2::Zero;
			std::string m_lastError;
		};
	} // namespace Component
} // namespace Engine
