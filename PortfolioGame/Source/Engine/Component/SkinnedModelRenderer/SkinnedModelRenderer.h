#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "../Component.h"
#include "../../Utility/CommonTypes.h"

namespace Engine {
	namespace Resource {
		class ShaderResource;
		class SkinnedModelResource;
	}

	namespace Component {
		class Transform;

		// 骨で動かすモデル（SkinnedModelResource）を、所有GameObjectのTransformに合わせて描画するコンポーネント。
		// 姿勢は自分では決めない。Animatorが毎フレーム渡す骨ごとのスキン行列で描く（渡されるまではバインド姿勢）。
		// Engine内蔵のシェーダー(ModelSkinned)を使う。材質の画像はモデルが持つ。
		class SkinnedModelRenderer : public Component {
		public:
			SkinnedModelRenderer() = delete;
			explicit SkinnedModelRenderer(std::filesystem::path filePath);

			void Init() override;
			void Draw() override;
			void Uninit() override;
			// 透明度1未満なら、GameObjectManagerの半透明パスへ自動的に振り分ける。
			RenderPass GetRenderPass() const noexcept override {
				return m_opacity < 1.0f
					? RenderPass::Transparent
					: RenderPass::Opaque;
			}

			const std::shared_ptr<Resource::SkinnedModelResource>& GetModel() const noexcept {
				return m_model;
			}

			// Transform・Collider・カメラへ影響させず、見た目だけに掛ける追加行列（モデルの縮尺・向きの補正）。
			// 骨で動かした後、GameObjectのTransformより先に掛ける。
			void SetModelOffset(const Matrix4x4& matrix) noexcept { m_modelOffset = matrix; }
			const Matrix4x4& GetModelOffset() const noexcept { return m_modelOffset; }

			// このSkinnedModelRendererだけに適用する透明度を0.0～1.0で設定する。
			void SetOpacity(float opacity) noexcept;
			float GetOpacity() const noexcept { return m_opacity; }

			// 材質と画像の色へ掛ける色（RGB）。体を暗くする・色味を変える時に使う。既定は白（そのまま）。
			void SetColorTint(const Color& color) noexcept { m_colorTint = color; }
			const Color& GetColorTint() const noexcept { return m_colorTint; }

			// このモデルだけを照らす補助光（影なしの平行光。床や壁は照らさない）。
			// toLight は面から光へ向かう向き（ワールド）、radiance は色 × 明るさ。暗い所でもプレイヤーの姿が分かるようにするのに使う。
			void SetFillLight(const Vector3& toLight, const Vector3& radiance) noexcept {
				m_fillDirection = toLight;
				m_fillRadiance = radiance;
				m_hasFillLight = true;
			}
			void ClearFillLight() noexcept { m_hasFillLight = false; }
			bool HasFillLight() const noexcept { return m_hasFillLight; }

			// 骨ごとのスキン行列（骨のOffset × 今の姿勢のモデル空間の行列）を、モデルの骨と同じ並びで渡す。
			// 数が骨の数と合わない時は受け取らない（前の姿勢のまま描く）。
			void SetSkinMatrices(const std::vector<Matrix4x4>& matrices);

			bool IsReady() const noexcept;
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			Transform* m_transform = nullptr; // 同じGameObjectが所有する非所有参照。
			std::filesystem::path m_requestedFilePath;
			std::shared_ptr<Resource::SkinnedModelResource> m_model;
			std::shared_ptr<Resource::ShaderResource> m_shader;
			std::vector<Matrix4x4> m_skinMatrices;
			Matrix4x4 m_modelOffset = Matrix4x4::Identity;
			float m_opacity = 1.0f;
			Color m_colorTint = Color(1.0f, 1.0f, 1.0f, 1.0f);
			Vector3 m_fillDirection = Vector3::Zero;
			Vector3 m_fillRadiance = Vector3::Zero;
			bool m_hasFillLight = false;
			std::string m_lastError;
		};
	} // namespace Component
} // namespace Engine
