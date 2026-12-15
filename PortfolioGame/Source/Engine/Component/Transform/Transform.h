//! @file Transform.h
//! @brief 3Dオブジェクトの位置・回転・拡大率を持つTransformコンポーネント

#pragma once
#include "../Component.h"
#include "../../Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		//! 3Dオブジェクトの位置・回転・拡大率と、それらをまとめた変換行列を管理する。
		//! @detail 各Setterで行列を即時再計算するため、GetMatrixは追加計算なしで参照できる。
		class Transform : public Component {
		public:
			Transform() noexcept = default;
			//  位置を指定して作る。回転なし・等倍になる。
			//! @param [in] position 位置
			explicit Transform(const Vector3& position) noexcept;
			//  位置・回転・拡大率を指定して作る。
			//! @param [in] position 位置
			//! @param [in] rotation 回転。長さを1にそろえて持つ。長さがほぼ0なら回転なし
			//! @param [in] scale    拡大率
			Transform(
				const Vector3& position,
				const Quaternion& rotation,
				const Vector3& scale) noexcept;

			//  位置を設定する。
			//! @param [in] position 位置
			void SetPosition(const Vector3& position) noexcept;
			//  位置をX・Y・Zで設定する。
			//! @param [in] x X座標
			//! @param [in] y Y座標
			//! @param [in] z Z座標
			void SetPosition(float x, float y, float z) noexcept;
			//! 位置を返す。
			//! @return 位置
			const Vector3& GetPosition() const noexcept { return m_position; }

			//  回転をクォータニオンで設定する。
			//! @param [in] rotation 回転。長さを1にそろえて持つ。長さがほぼ0なら回転なし
			void SetRotation(const Quaternion& rotation) noexcept;
			//! 回転をクォータニオンで返す。
			//! @detail クォータニオンは、回転計算で角度の引っ掛かりが起きにくい形式。
			//! @return 長さ1の回転
			const Quaternion& GetRotation() const noexcept { return m_rotation; }

			//  X・Y・Z軸の角度で回転を設定する。角度の単位はラジアン。
			//! @param [in] eulerAngles X・Y・Z軸それぞれの回転角（ラジアン）
			void SetEulerAngles(const Vector3& eulerAngles) noexcept;
			//  X・Y・Z軸の角度を1つずつ渡して回転を設定する。角度の単位はラジアン。
			//! @param [in] x X軸の回転角（ラジアン）
			//! @param [in] y Y軸の回転角（ラジアン）
			//! @param [in] z Z軸の回転角（ラジアン）
			void SetEulerAngles(float x, float y, float z) noexcept;
			//  回転をX・Y・Z軸の角度で返す。角度の単位はラジアン。
			//! @return X・Y・Z軸それぞれの回転角（ラジアン）
			Vector3 GetEulerAngles() const noexcept;

			//  拡大率を設定する。
			//! @param [in] scale 拡大率。小さな正の値より小さい成分はその値まで上げ、有限でない成分は1にする
			void SetScale(const Vector3& scale) noexcept;
			//  拡大率をX・Y・Zで設定する。
			//! @param [in] x X方向の拡大率
			//! @param [in] y Y方向の拡大率
			//! @param [in] z Z方向の拡大率
			void SetScale(float x, float y, float z) noexcept;
			//  X・Y・Zを同じ拡大率にする。
			//! @param [in] uniformScale 3方向に共通の拡大率
			void SetScale(float uniformScale) noexcept;
			//! 拡大率を返す。
			//! @return 拡大率
			const Vector3& GetScale() const noexcept { return m_scale; }

			//  変換行列を設定し、位置・回転・拡大率へ分解して持つ。
			//! @param [in] matrix 変換行列。Scale→Rotation→Translationの順に適用する物
			//! @retval true  設定した
			//! @retval false 位置・回転・拡大率へ分解できなかった。現在値を維持する
			bool SetMatrix(const Matrix4x4& matrix) noexcept;
			//! 変換行列を返す。
			//! @detail 行列はScale→Rotation→Translationの順に適用する。各Setterで作り直してあるので、追加の計算は無い。
			//! @return 位置・回転・拡大率をまとめた変換行列
			const Matrix4x4& GetMatrix() const noexcept { return m_matrix; }

			//  位置・回転・拡大率を初期状態へ戻す。
			void Reset() noexcept;

			//! 型名「Transform」を返す。
			//! @detail 位置・回転・拡大率は1体ごとの置き方として、シーンのJSONへ保存する。
			//! @return "Transform"
			const char* GetTypeName() const noexcept override { return "Transform"; }
			//  位置・回転・拡大率を、1体ごとの値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Reflection::PropertyVisitor& visitor) override;

		private:
			//  現在の位置・回転・拡大率から変換行列を作り直す。
			void RebuildMatrix() noexcept;

			Vector3 m_position = Vector3::Zero;				//!< 位置
			Quaternion m_rotation = Quaternion::Identity;	//!< 回転（長さ1）
			Vector3 m_scale = Vector3::One;					//!< 拡大率
			Matrix4x4 m_matrix = Matrix4x4::Identity;		//!< 位置・回転・拡大率をまとめた変換行列
		};
	} // namespace Component
} // namespace Engine

