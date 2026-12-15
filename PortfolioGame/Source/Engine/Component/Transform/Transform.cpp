//! @file Transform.cpp
//! @brief Transformコンポーネントの実装

#include "Transform.h"

#include <algorithm>
#include <cmath>

#include "../../Reflection/PropertyVisitor.h"

namespace Engine {
	namespace Component {
		namespace {
			//! 長さの2乗がこれ以下のクォータニオンを、長さがほぼ0とみなす。
			//! @detail 長さがほぼ0のクォータニオンを正規化すると不正な値になるため、判定に使う。
			constexpr float RotationEpsilon = 1.0e-8f;
			//! 保存データから読んだ回転を、長さ1とみなす誤差（長さの2乗と1の差）。
			constexpr float UnitRotationTolerance = 1.0e-5f;
		}

		//----------------------------------------------------------------------------
		//! 位置を指定して作る。回転なし・等倍になる。
		//----------------------------------------------------------------------------
		Transform::Transform(const Vector3& position) noexcept
			: m_position(position)
		{
			RebuildMatrix();
		}

		//----------------------------------------------------------------------------
		//! 位置・回転・拡大率を指定して作る。
		//! @detail 回転は長さを1にそろえ、長さがほぼ0なら回転なしにする。拡大率はSetScaleと違い、そのまま使う。
		//----------------------------------------------------------------------------
		Transform::Transform(
			const Vector3& position,
			const Quaternion& rotation,
			const Vector3& scale) noexcept
			: m_position(position),
			m_rotation(rotation),
			m_scale(scale)
		{
			// 回転計算が安定するよう、受け取ったクォータニオンの長さを1にそろえる。
			if (m_rotation.LengthSquared() > RotationEpsilon) {
				m_rotation.Normalize();
			}
			else {
				m_rotation = Quaternion::Identity;
			}

			RebuildMatrix();
		}

		//----------------------------------------------------------------------------
		//! 位置を設定する。
		//----------------------------------------------------------------------------
		void Transform::SetPosition(const Vector3& position) noexcept
		{
			// 個別値とキャッシュ行列が食い違わないよう、Setterごとに即時更新する。
			m_position = position;
			RebuildMatrix();
		}

		//----------------------------------------------------------------------------
		//! 位置をX・Y・Zで設定する。
		//----------------------------------------------------------------------------
		void Transform::SetPosition(float x, float y, float z) noexcept
		{
			SetPosition(Vector3(x, y, z));
		}

		//----------------------------------------------------------------------------
		//! 回転をクォータニオンで設定する。
		//! @detail クォータニオンは、回転計算で角度の引っ掛かりが起きにくい形式。受け取った回転は長さを1にそろえて持つ。
		//----------------------------------------------------------------------------
		void Transform::SetRotation(const Quaternion& rotation) noexcept
		{
			// 0除算を避けるため、長さがほぼ0なら回転なしとして扱う。
			if (rotation.LengthSquared() > RotationEpsilon) {
				m_rotation = rotation;
				m_rotation.Normalize();
			}
			else {
				m_rotation = Quaternion::Identity;
			}

			RebuildMatrix();
		}

		//----------------------------------------------------------------------------
		//! X・Y・Z軸の角度で回転を設定する。角度の単位はラジアン。
		//----------------------------------------------------------------------------
		void Transform::SetEulerAngles(const Vector3& eulerAngles) noexcept
		{
			// DirectXではY軸回転、X軸回転、Z軸回転の順で引数を渡す。
			m_rotation = Quaternion::CreateFromYawPitchRoll(
				eulerAngles.y,
				eulerAngles.x,
				eulerAngles.z);
			RebuildMatrix();
		}

		//----------------------------------------------------------------------------
		//! X・Y・Z軸の角度を1つずつ渡して回転を設定する。角度の単位はラジアン。
		//----------------------------------------------------------------------------
		void Transform::SetEulerAngles(float x, float y, float z) noexcept
		{
			SetEulerAngles(Vector3(x, y, z));
		}

		//----------------------------------------------------------------------------
		//! 回転をX・Y・Z軸の角度で返す。角度の単位はラジアン。
		//----------------------------------------------------------------------------
		Vector3 Transform::GetEulerAngles() const noexcept
		{
			// クォータニオンからX・Y・Z軸の角度へ戻す。
			// asinへ渡す値は、計算誤差で範囲外にならないよう-1～1に収める。
			const float sinPitch = std::clamp(
				2.0f * (m_rotation.w * m_rotation.x - m_rotation.y * m_rotation.z),
				-1.0f,
				1.0f);

			const float pitch = std::asin(sinPitch);
			const float yaw = std::atan2(
				2.0f * (m_rotation.x * m_rotation.z + m_rotation.w * m_rotation.y),
				1.0f - 2.0f * (m_rotation.x * m_rotation.x + m_rotation.y * m_rotation.y));
			const float roll = std::atan2(
				2.0f * (m_rotation.x * m_rotation.y + m_rotation.w * m_rotation.z),
				1.0f - 2.0f * (m_rotation.x * m_rotation.x + m_rotation.z * m_rotation.z));

			return Vector3(pitch, yaw, roll);
		}

		//----------------------------------------------------------------------------
		//! 拡大率を設定する。
		//! @detail 小さな正の値より小さい成分はその値まで上げ、有限でない成分は1にする。
		//----------------------------------------------------------------------------
		void Transform::SetScale(const Vector3& scale) noexcept
		{
			// 0 や負の拡大率は、行列を分解できない・当たり判定が裏返るので、小さな正の値までにする。
			constexpr float MinimumScale = 0.001f;
			const Vector3 clamped(
				std::isfinite(scale.x) ? (std::max)(scale.x, MinimumScale) : 1.0f,
				std::isfinite(scale.y) ? (std::max)(scale.y, MinimumScale) : 1.0f,
				std::isfinite(scale.z) ? (std::max)(scale.z, MinimumScale) : 1.0f);
			m_scale = clamped;
			RebuildMatrix();
		}

		//----------------------------------------------------------------------------
		//! 拡大率をX・Y・Zで設定する。
		//----------------------------------------------------------------------------
		void Transform::SetScale(float x, float y, float z) noexcept
		{
			SetScale(Vector3(x, y, z));
		}

		//----------------------------------------------------------------------------
		//! X・Y・Zを同じ拡大率にする。
		//----------------------------------------------------------------------------
		void Transform::SetScale(float uniformScale) noexcept
		{
			SetScale(Vector3(uniformScale, uniformScale, uniformScale));
		}

		//----------------------------------------------------------------------------
		//! 変換行列を設定し、位置・回転・拡大率へ分解して持つ。
		//! @detail 分解できなかった時は、何も変えずにfalseを返す。拡大率はSetScaleと違い、分解した値をそのまま使う。
		//----------------------------------------------------------------------------
		bool Transform::SetMatrix(const Matrix4x4& matrix) noexcept
		{
			// 外部行列を受けた場合も、以後の個別Setterが使えるよう3要素へ分解して保持する。
			Vector3 scale;
			Quaternion rotation;
			Vector3 position;
			// 使用中のDirectXTKではDecomposeがconst関数ではないため、受け取った行列を複製して使う。
			Matrix4x4 decomposableMatrix = matrix;

			// 分解に成功してからメンバーへ反映し、失敗時に一部だけ変わるのを防ぐ。
			if (!decomposableMatrix.Decompose(scale, rotation, position)) {
				return false;
			}

			m_position = position;
			m_rotation = rotation;
			m_rotation.Normalize();
			m_scale = scale;
			m_matrix = matrix;
			return true;
		}

		//----------------------------------------------------------------------------
		//! 位置・回転・拡大率を、1体ごとの値としてvisitorへ渡す。
		//! @detail 値はPropertyScope::Instanceで渡し、シーンのJSONへ1体ごとの置き方として保存する。
		//! 変えられた値は、各Setterを通して行列まで作り直す。
		//----------------------------------------------------------------------------
		void Transform::Reflect(Reflection::PropertyVisitor& visitor)
		{
			visitor.SetScope(Reflection::PropertyScope::Instance);
			Vector3 position = m_position;
			if (visitor.Vec3("position", "位置", position)) {
				SetPosition(position);
			}
			Quaternion rotation = m_rotation;
			if (visitor.Rotation("rotation", "回転", rotation)) {
				// 長さがほぼ1なら正規化し直さない。
				// 保存と読み込みを繰り返しても、値が1ビットも動かないようにする。
				if (std::abs(rotation.LengthSquared() - 1.0f) <= UnitRotationTolerance) {
					m_rotation = rotation;
					RebuildMatrix();
				}
				else {
					SetRotation(rotation);
				}
			}
			Vector3 scale = m_scale;
			if (visitor.Vec3("scale", "拡大率", scale, { 0.0f, 0.0f, "%.3f", 0.01f })) {
				SetScale(scale);
			}
		}

		//----------------------------------------------------------------------------
		//! 位置・回転・拡大率を初期状態へ戻す。
		//----------------------------------------------------------------------------
		void Transform::Reset() noexcept
		{
			// 初期状態は原点・無回転・等倍で、対応する行列はIdentityになる。
			m_position = Vector3::Zero;
			m_rotation = Quaternion::Identity;
			m_scale = Vector3::One;
			m_matrix = Matrix4x4::Identity;
		}

		//----------------------------------------------------------------------------
		//! 現在の位置・回転・拡大率から変換行列を作り直す。
		//----------------------------------------------------------------------------
		void Transform::RebuildMatrix() noexcept
		{
			// 頂点へ「拡大・縮小 → 回転 → 移動」の順で適用される行列を作る。
			m_matrix =
				Matrix4x4::CreateScale(m_scale) *
				Matrix4x4::CreateFromQuaternion(m_rotation) *
				Matrix4x4::CreateTranslation(m_position);
		}
	} // namespace Component
} // namespace Engine
