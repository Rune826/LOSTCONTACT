//! @file ModelRenderer.h
//! @brief モデルをTransformに合わせて描くModelRendererコンポーネント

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

		//! ModelResourceを、所有GameObjectのTransformに合わせて描画するコンポーネント。
		//! @detail 通常はEngine内蔵の標準シェーダー（ModelLit）を使うため、ゲーム側でシェーダーを指定する必要はない。
		//! Model・Shaderはshared_ptrで共有し、透明度など個体固有の状態だけを保持する。
		class ModelRenderer : public Component {
		public:
			ModelRenderer() = delete;
			//  モデルのファイルを指定して作る。読み込みはInitで行う。
			//! @param [in] filePath モデルのファイルのパス
			explicit ModelRenderer(std::filesystem::path filePath);
			//  読み込み済みのモデルを指定して作る。
			//! @param [in] model 使うモデル（他と共有してよい）
			explicit ModelRenderer(
				std::shared_ptr<Resource::ModelResource> model) noexcept;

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

			//  ファイルのパスを指定してモデルを差し替える。
			//! @param [in] filePath モデルのファイルのパス。ModelManagerを通して同じモデルを共有する
			//! @retval true  差し替えた
			//! @retval false パスが空か、読み込みに失敗した。今のモデルはそのまま（理由はGetLastError）
			bool SetModel(const std::filesystem::path& filePath);
			//  読み込み済みのモデルへ差し替える。
			//! @param [in] model 使うモデル
			//! @retval true  差し替えた
			//! @retval false 空か未読み込みのモデルだった。今のモデルはそのまま（理由はGetLastError）
			bool SetModel(std::shared_ptr<Resource::ModelResource> model);
			//! 使っているモデルを返す。
			//! @return 使っているモデル。まだ無ければ空
			const std::shared_ptr<Resource::ModelResource>& GetModel() const noexcept {
				return m_model;
			}
			//  モデルのファイルのパスを返す。
			//! @return モデルがあればそのファイルのパス、無ければ指定されたパス
			const std::filesystem::path& GetModelFilePath() const noexcept;

			//  GameObjectのTransformへ影響させず、描画モデルだけに回転を追加する。
			//! @param [in] rotation 追加する回転。長さを1にそろえて持つ。長さがほぼ0なら回転なし
			void SetRotationOffset(const Quaternion& rotation) noexcept;
			//! 描画モデルだけに追加する回転を返す。
			//! @return 追加する回転
			const Quaternion& GetRotationOffset() const noexcept {
				return m_rotationOffset;
			}
			//  描画モデルだけに追加する回転を、X・Y・Z軸の角度で設定する。角度の単位はラジアン。
			//! @param [in] eulerAngles X・Y・Z軸それぞれの回転角（ラジアン）
			void SetRotationOffsetEuler(const Vector3& eulerAngles) noexcept;
			//  描画モデルだけに追加する回転を、X・Y・Z軸の角度で返す。角度の単位はラジアン。
			//! @return X・Y・Z軸それぞれの回転角（ラジアン）
			Vector3 GetRotationOffsetEuler() const noexcept;

			//! Transform・Collider・カメラへ影響させず、見た目だけを動かす追加行列を設定する。
			//! @detail 回転補正でモデルの向きをそろえた後、GameObjectのローカル空間（+Z=前）で掛ける。
			//! @param [in] matrix 見た目だけを動かす追加行列
			void SetPoseOffset(const Matrix4x4& matrix) noexcept {
				m_poseOffset = matrix;
			}
			//! 見た目だけを動かす追加行列を返す。
			//! @return 見た目だけを動かす追加行列
			const Matrix4x4& GetPoseOffset() const noexcept {
				return m_poseOffset;
			}
			//! 見た目だけを動かす追加行列を外す（単位行列へ戻す）。
			void ClearPoseOffset() noexcept {
				m_poseOffset = Matrix4x4::Identity;
			}

			//  このModelRendererだけに適用する透明度を0.0～1.0で設定する。
			//! @param [in] opacity 透明度。0〜1に収める。有限でなければ何もしない。
			//! 共有しているModelResourceのマテリアルは変更しない
			void SetOpacity(float opacity) noexcept;
			//! このModelRendererだけに適用する透明度を返す。
			//! @return 透明度（0〜1）
			float GetOpacity() const noexcept { return m_opacity; }

			//! このModelRendererだけ、全メッシュの拡散色（RGB）を指定色へ置き換える。
			//! @detail 同じモデルを共有する別個体と色を分けるためのもので、αは元のマテリアルと透明度に従う。
			//! @param [in] color 置き換える色（RGB。αは使わない）
			void SetDiffuseColorOverride(const Color& color) noexcept {
				m_diffuseColorOverride = color;
				m_hasDiffuseColorOverride = true;
			}
			//! 拡散色の置き換えをやめる。
			void ClearDiffuseColorOverride() noexcept {
				m_hasDiffuseColorOverride = false;
			}
			//! 拡散色を置き換えているかを返す。
			//! @retval true  置き換えている
			//! @retval false 材質の色のまま
			bool HasDiffuseColorOverride() const noexcept {
				return m_hasDiffuseColorOverride;
			}
			//! 置き換える拡散色を返す。
			//! @return 置き換える色（置き換えていない時も、最後に設定した色）
			const Color& GetDiffuseColorOverride() const noexcept {
				return m_diffuseColorOverride;
			}

			//! このModelRendererだけ、全メッシュの金属（0〜1）と粗さ（0〜1）を指定の値へ置き換える。
			//! @detail 材質の情報を持たないモデル（立方体を伸ばした隠れ場所・目標地点など）に、表面の性質を与えるのに使う。
			//! @param [in] metallic  金属（0で非金属、1で金属）。描く時に0〜1へ収める
			//! @param [in] roughness 粗さ（0で鏡、1でざらざら）。描く時に0〜1へ収める
			void SetSurfaceOverride(float metallic, float roughness) noexcept {
				m_metallicOverride = metallic;
				m_roughnessOverride = roughness;
				m_hasSurfaceOverride = true;
			}
			//! 金属・粗さの置き換えをやめる。
			void ClearSurfaceOverride() noexcept {
				m_hasSurfaceOverride = false;
			}
			//! 金属・粗さを置き換えているかを返す。
			//! @retval true  置き換えている
			//! @retval false 材質の値のまま
			bool HasSurfaceOverride() const noexcept {
				return m_hasSurfaceOverride;
			}
			//! 置き換える金属を返す。
			//! @return 金属（0で非金属、1で金属）
			float GetMetallicOverride() const noexcept { return m_metallicOverride; }
			//! 置き換える粗さを返す。
			//! @return 粗さ（0で鏡、1でざらざら）
			float GetRoughnessOverride() const noexcept { return m_roughnessOverride; }

			//! このモデルだけを照らす補助光（影なしの平行光。床や壁は照らさない）を設定する。
			//! @detail Playerが持つ銃を、体と同じに照らすのに使う。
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

			//! 任意のシェーダーへ渡す個体ごとの演出パラメータを設定する。
			//! @detail 標準ModelLitは値を使わず、専用シェーダーだけが解釈する。
			//! @param [in] parameters 演出パラメータ（意味は専用シェーダーが決める）
			void SetEffectParameters(const Vector4& parameters) noexcept {
				m_effectParameters = parameters;
			}
			//! 個体ごとの演出パラメータを返す。
			//! @return 演出パラメータ
			const Vector4& GetEffectParameters() const noexcept {
				return m_effectParameters;
			}

			//! 演出シェーダーが掃引を正規化するための基準値を設定する。
			//! @param [in] bounds x=メッシュローカルの下端Y、y=メッシュローカルの高さ
			void SetEffectHeightBounds(const Vector2& bounds) noexcept {
				m_effectHeightBounds = bounds;
			}
			//! 演出シェーダーが掃引を正規化するための基準値を返す。
			//! @return x=メッシュローカルの下端Y、y=メッシュローカルの高さ
			const Vector2& GetEffectHeightBounds() const noexcept {
				return m_effectHeightBounds;
			}

			//! 演出パラメータと掃引の基準値を0へ戻す。
			void ClearEffectParameters() noexcept {
				m_effectParameters = Vector4::Zero;
				m_effectHeightBounds = Vector2::Zero;
			}

			//  標準シェーダー以外が必要な場合だけ、任意シェーダーを上書き設定する。
			//! @param [in] shader 代わりに使うシェーダー
			//! @retval true  設定した
			//! @retval false 空か未読み込みのシェーダーだった。今の描画状態はそのまま
			bool SetShaderOverride(std::shared_ptr<Resource::ShaderResource> shader);
			//  上書きしたシェーダーを外し、標準シェーダーへ戻す。
			//! @retval true  標準シェーダーで描ける状態になった
			//! @retval false 標準シェーダーを読み込めなかったか、ほかに描けない理由がある（理由はGetLastError）
			bool ClearShaderOverride();
			//! 上書きしたシェーダーを返す。
			//! @return 上書きしたシェーダー。上書きしていなければ空
			const std::shared_ptr<Resource::ShaderResource>& GetShaderOverride() const noexcept {
				return m_shaderOverride;
			}
			//  描く時に使うシェーダーを返す。
			//! @return 読み込み済みの上書きシェーダーがあればそれ、無ければ標準シェーダー
			std::shared_ptr<Resource::ShaderResource> GetActiveShader() const noexcept;
			//  標準シェーダーで描くかを返す。
			//! @retval true  上書きシェーダーが無いか、読み込まれていない
			//! @retval false 上書きシェーダーで描く
			bool IsUsingDefaultShader() const noexcept;

			//! 型名「ModelRenderer」を返す。
			//! @return "ModelRenderer"
			const char* GetTypeName() const noexcept override { return "ModelRenderer"; }
			//  透明度と色・金属・粗さの置き換えを、同じ種類のGameObjectで共通の調整値としてvisitorへ渡す。モデルのパスは表示だけ。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Reflection::PropertyVisitor& visitor) override;

			//  描画できるかを返す。
			//! @retval true  Transform・Model・有効なShaderがすべてそろっている
			//! @retval false どれかが欠けている
			bool IsReady() const noexcept;
			//! 最後に起きたエラーの文を返す。
			//! @return エラーの文。状態を調べ直して描ける状態だった時は空
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			//  同じGameObjectのTransformを探す（無ければ足す）。
			void ResolveTransform();
			//  標準シェーダーを読み込む（読み込み済みなら何もしない）。
			//! @retval true  標準シェーダーが使える
			//! @retval false 読み込みに失敗した（理由はm_lastError）
			bool EnsureDefaultShader();
			//  今の状態から、描けない理由をm_lastErrorへ入れ直す（描けるなら空にする）。
			void RefreshStateError();

			Transform* m_transform = nullptr; //!< 描く位置。同じGameObjectが所有する非所有参照。
			std::filesystem::path m_requestedFilePath;						//!< 読み込むモデルのファイルのパス
			std::shared_ptr<Resource::ModelResource> m_model;				//!< 使うモデル（ModelManagerなどと共有）
			std::shared_ptr<Resource::ShaderResource> m_defaultShader;		//!< 標準シェーダー（ModelLit）
			std::shared_ptr<Resource::ShaderResource> m_shaderOverride;		//!< 上書きしたシェーダー。無ければ空
			Quaternion m_rotationOffset = Quaternion::Identity;				//!< 描画モデルだけに追加する回転
			Matrix4x4 m_poseOffset = Matrix4x4::Identity;					//!< 見た目だけを動かす追加行列
			float m_opacity = 1.0f;											//!< この個体だけの透明度（0〜1）
			Color m_diffuseColorOverride = Color(1.0f, 1.0f, 1.0f, 1.0f);	//!< 置き換える拡散色（RGB）
			bool m_hasDiffuseColorOverride = false;							//!< 拡散色を置き換えるか
			float m_metallicOverride = Resource::MaterialData::DefaultMetallic;		//!< 置き換える金属
			float m_roughnessOverride = Resource::MaterialData::DefaultRoughness;	//!< 置き換える粗さ
			bool m_hasSurfaceOverride = false;								//!< 金属・粗さを置き換えるか
			Vector3 m_fillDirection = Vector3::Zero;						//!< 補助光の、面から光へ向かう向き（ワールド）
			Vector3 m_fillRadiance = Vector3::Zero;							//!< 補助光の色 × 明るさ
			bool m_hasFillLight = false;									//!< 補助光を持っているか
			Vector4 m_effectParameters = Vector4::Zero;						//!< 専用シェーダーへ渡す演出パラメータ
			Vector2 m_effectHeightBounds = Vector2::Zero;					//!< 掃引の基準値（x=下端Y、y=高さ）
			std::string m_lastError;										//!< 最後に起きたエラーの文
		};
	} // namespace Component
} // namespace Engine
