#pragma once
#include "../Component.h"
#include "../../Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		// 3Dオブジェクトの位置・回転・拡大率と、それらをまとめた変換行列を管理する。
		// 各Setterで行列を即時再計算するため、GetMatrixは追加計算なしで参照できる。
		class Transform : public Component {
		public:
			Transform() noexcept = default;
			explicit Transform(const Vector3& position) noexcept;
			Transform(
				const Vector3& position,
				const Quaternion& rotation,
				const Vector3& scale) noexcept;

			// 位置を設定・取得する。
			void SetPosition(const Vector3& position) noexcept;
			void SetPosition(float x, float y, float z) noexcept;
			const Vector3& GetPosition() const noexcept { return m_position; }

			// 回転をクォータニオンで設定・取得する。
			// クォータニオンは、回転計算で角度の引っ掛かりが起きにくい形式。
			void SetRotation(const Quaternion& rotation) noexcept;
			const Quaternion& GetRotation() const noexcept { return m_rotation; }

			// X・Y・Z軸の角度で回転を設定・取得する。角度の単位はラジアン。
			void SetEulerAngles(const Vector3& eulerAngles) noexcept;
			void SetEulerAngles(float x, float y, float z) noexcept;
			Vector3 GetEulerAngles() const noexcept;

			// 拡大率を設定・取得する。
			void SetScale(const Vector3& scale) noexcept;
			void SetScale(float x, float y, float z) noexcept;
			void SetScale(float uniformScale) noexcept;
			const Vector3& GetScale() const noexcept { return m_scale; }

			// 変換行列を設定・取得する。行列はScale→Rotation→Translationの順に適用する。
			// 行列を位置・回転・拡大率へ分解できなかった場合はfalseを返し、現在値を維持する。
			bool SetMatrix(const Matrix4x4& matrix) noexcept;
			const Matrix4x4& GetMatrix() const noexcept { return m_matrix; }

			// 位置・回転・拡大率を初期状態へ戻す。
			void Reset() noexcept;

			// 位置・回転・拡大率は1体ごとの置き方として、シーンのJSONへ保存する。
			const char* GetTypeName() const noexcept override { return "Transform"; }
			void Reflect(Reflection::PropertyVisitor& visitor) override;

		private:
			// 現在の位置・回転・拡大率から変換行列を作り直す。
			void RebuildMatrix() noexcept;

			Vector3 m_position = Vector3::Zero;				// ポジション
			Quaternion m_rotation = Quaternion::Identity;	// ローテーション
			Vector3 m_scale = Vector3::One;					// スケール
			Matrix4x4 m_matrix = Matrix4x4::Identity;		// 位置・回転・拡大率をまとめた変換行列
		};
	} // namespace Component
} // namespace Engine

