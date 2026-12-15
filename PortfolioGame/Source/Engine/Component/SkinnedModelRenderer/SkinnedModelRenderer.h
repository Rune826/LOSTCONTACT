//! @file SkinnedModelRenderer.h
//! @brief 骨で動かすモデルを描くSkinnedModelRendererコンポーネント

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

		//! 骨で動かすモデル（SkinnedModelResource）を、所有GameObjectのTransformに合わせて描画するコンポーネント。
		//! @detail 姿勢は自分では決めない。Animatorが毎フレーム渡す骨ごとのスキン行列で描く（渡されるまではバインド姿勢）。
		//! Engine内蔵のシェーダー（ModelSkinned）を使う。材質の画像はモデルが持つ。
		class SkinnedModelRenderer : public Component {
		public:
			SkinnedModelRenderer() = delete;
			//  モデルのファイルを指定して作る。読み込みはInitで行う。
			//! @param [in] filePath 骨で動かすモデルのファイルのパス
			explicit SkinnedModelRenderer(std::filesystem::path filePath);

			void Init() override;
			void Draw() override;
			void Uninit() override;
			//! 描く段を返す。透明度1未満なら、GameObjectManagerの半透明パスへ自動的に振り分ける。
			//! @return 透明度1未満ならRenderPass::Transparent、それ以外はRenderPass::Opaque
			RenderPass GetRenderPass() const noexcept override {
				return m_opacity < 1.0f
					? RenderPass::Transparent
					: RenderPass::Opaque;
			}

			//! 読み込んだモデルを返す。
			//! @return 読み込んだモデル。Initの前・読み込みに失敗した時は空
			const std::shared_ptr<Resource::SkinnedModelResource>& GetModel() const noexcept {
				return m_model;
			}

			//! Transform・Collider・カメラへ影響させず、見た目だけに掛ける追加行列（モデルの縮尺・向きの補正）を設定する。
			//! @detail 骨で動かした後、GameObjectのTransformより先に掛ける。
			//! @param [in] matrix 見た目だけに掛ける追加行列
			void SetModelOffset(const Matrix4x4& matrix) noexcept { m_modelOffset = matrix; }
			//! 見た目だけに掛ける追加行列を返す。
			//! @return 見た目だけに掛ける追加行列
			const Matrix4x4& GetModelOffset() const noexcept { return m_modelOffset; }

			//  このSkinnedModelRendererだけに適用する透明度を0.0～1.0で設定する。
			//! @param [in] opacity 透明度。0〜1に収める。有限でなければ何もしない
			void SetOpacity(float opacity) noexcept;
			//! このSkinnedModelRendererだけに適用する透明度を返す。
			//! @return 透明度（0〜1）
			float GetOpacity() const noexcept { return m_opacity; }

			//! 材質と画像の色へ掛ける色（RGB）を設定する。
			//! @detail 体を暗くする・色味を変える時に使う。既定は白（そのまま）。
			//! @param [in] color 掛ける色（RGB。αは使わない）
			void SetColorTint(const Color& color) noexcept { m_colorTint = color; }
			//! 材質と画像の色へ掛ける色を返す。
			//! @return 掛ける色（RGB）
			const Color& GetColorTint() const noexcept { return m_colorTint; }

			//! このモデルだけを照らす補助光（影なしの平行光。床や壁は照らさない）を設定する。
			//! @detail 暗い所でもPlayerの姿が分かるようにするのに使う。
			//! @param [in] toLight  面から光へ向かう向き（ワールド）
			//! @param [in] radiance 色 × 明るさ
			void SetFillLight(const Vector3& toLight, const Vector3& radiance) noexcept {
				m_fillDirection = toLight;
				m_fillRadiance = radiance;
				m_hasFillLight = true;
			}
			//! 補助光を外す。
			void ClearFillLight() noexcept { m_hasFillLight = false; }
			//! 補助光を持っているかを返す。
			//! @retval true  補助光を持っている
			//! @retval false 持っていない
			bool HasFillLight() const noexcept { return m_hasFillLight; }

			//  骨ごとのスキン行列を、モデルの骨と同じ並びで渡す。
			//! @param [in] matrices 骨ごとのスキン行列（骨のOffset × 今の姿勢のモデル空間の行列）。
			//! 数が骨の数と合わない時は受け取らない（前の姿勢のまま描く）
			void SetSkinMatrices(const std::vector<Matrix4x4>& matrices);

			//  描く準備ができているかを返す。
			//! @retval true  Transform・モデル・シェーダーがそろっている
			//! @retval false どれかが無い（読み込みに失敗した時も）
			bool IsReady() const noexcept;
			//! 最後に起きたエラーの文を返す。
			//! @return エラーの文。Initが成功した時とUninitの後は空
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			Transform* m_transform = nullptr; //!< 描く位置。同じGameObjectが所有する非所有参照。
			std::filesystem::path m_requestedFilePath;					//!< 読み込むモデルのファイルのパス
			std::shared_ptr<Resource::SkinnedModelResource> m_model;	//!< 読み込んだモデル（AnimationManagerと共有）
			std::shared_ptr<Resource::ShaderResource> m_shader;			//!< 骨で動かすモデル用のシェーダー（ShaderManagerと共有）
			std::vector<Matrix4x4> m_skinMatrices;						//!< 骨ごとのスキン行列（モデルの骨と同じ並び）
			Matrix4x4 m_modelOffset = Matrix4x4::Identity;				//!< 見た目だけに掛ける追加行列
			float m_opacity = 1.0f;										//!< このモデルだけの透明度（0〜1）
			Color m_colorTint = Color(1.0f, 1.0f, 1.0f, 1.0f);			//!< 材質と画像の色へ掛ける色（RGB）
			Vector3 m_fillDirection = Vector3::Zero;					//!< 補助光の、面から光へ向かう向き（ワールド）
			Vector3 m_fillRadiance = Vector3::Zero;						//!< 補助光の色 × 明るさ
			bool m_hasFillLight = false;								//!< 補助光を持っているか
			std::string m_lastError;									//!< 最後に起きたエラーの文
		};
	} // namespace Component
} // namespace Engine
