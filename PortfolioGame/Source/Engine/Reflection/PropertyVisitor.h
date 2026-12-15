//! @file PropertyVisitor.h
//! @brief Componentの値を1つずつ渡す受け口PropertyVisitorと、値の層・数値の範囲の型
//! @detail Componentの値を1つずつ渡す仕組み（Component::Reflect）と、その値のJSONでの読み書き。
//! シーンエディタのインスペクターだけでなく、Releaseでも保存データ（Prefabs.json・マップ）の読み込みに使う。

#pragma once

#include <cstdio>
#include <string>
#include <vector>

#include "../Utility/CommonTypes.h"

namespace Engine {
	namespace Reflection {
		//! 値の層。
		enum class PropertyScope {
			Kind,		//!< 同じ種類のGameObjectで共通の調整値
			Instance,	//!< 1体ごとの置き方
		};

		//! どの層を扱うか。JSONの読み書きとインスペクターの編集可否で使う。
		enum class PropertyScopeFilter {
			KindOnly,		//!< Kindの値だけ
			InstanceOnly,	//!< Instanceの値だけ
			All,			//!< 両方
		};

		//! 値の層が、扱う層に入るかを調べる。
		//! @param [in] scope  値の層
		//! @param [in] filter 扱う層
		//! @retval true  扱う
		//! @retval false 扱わない
		inline bool PassesScopeFilter(PropertyScope scope, PropertyScopeFilter filter) noexcept
		{
			switch (filter) {
			case PropertyScopeFilter::KindOnly: return scope == PropertyScope::Kind;
			case PropertyScopeFilter::InstanceOnly: return scope == PropertyScope::Instance;
			case PropertyScopeFilter::All: return true;
			}
			return false;
		}

		//! 表示するだけの値（PropertyVisitor::Text）に使う、「(x, y, z)」の文字列を作る。
		//! @param [in] value 表す値
		//! @return 小数第2位までの「(x, y, z)」
		inline std::string FormatVector(const Vector3& value)
		{
			char buffer[96];
			std::snprintf(buffer, sizeof(buffer), "(%.2f, %.2f, %.2f)", value.x, value.y, value.z);
			return buffer;
		}

		//! 表示するだけの値（PropertyVisitor::Text）に使う、数値1つの文字列を作る。
		//! @param [in] value 表す値
		//! @return 小数第2位までの数値
		inline std::string FormatFloat(float value)
		{
			char buffer[32];
			std::snprintf(buffer, sizeof(buffer), "%.2f", value);
			return buffer;
		}

		//! インスペクターでの数値の動かし方。
		//! @detail MinとMaxが同じなら範囲なしのドラッグ、違えばスライダーにする。
		struct FloatRange {
			float Min = 0.0f;				//!< 範囲の下限
			float Max = 0.0f;				//!< 範囲の上限
			const char* Format = "%.2f";	//!< 数値の表示の書式（printfの形）
			float DragSpeed = 1.0f;			//!< ドラッグで動かす速さ
		};

		//! Componentが持つ値を1つずつ受け取る。
		//! @detail Component::Reflectが、インスペクターの表示・JSONへの書き出し・
		//! JSONからの読み込みの3つを同じ関数で済ませるための受け口。
		//!
		//! 各関数は値を変えた時だけtrueを返す。検証付きのSetterがある値は、Component側がローカル変数で受けて、
		//! trueの時だけSetterを呼ぶ。
		//! keyはJSONのキー（英数字で、変えると保存済みの値を読めなくなる）、labelは表示名。
		class PropertyVisitor {
		public:
			virtual ~PropertyVisitor() = default;

			//! これ以降に渡す値の層を設定する。Reflectの中で切り替える。
			//! @param [in] scope 値の層
			void SetScope(PropertyScope scope) noexcept { m_scope = scope; }
			//! 今の値の層を返す。
			//! @return 値の層
			PropertyScope GetScope() const noexcept { return m_scope; }

			//! 小数の値を渡す。
			//! @param [in]     key   JSONのキー
			//! @param [in]     label 表示名
			//! @param [in,out] value 値。変えられた時は書き換えて返す
			//! @param [in]     range インスペクターでの動かし方
			//! @retval true  値を変えた
			//! @retval false 変えていない
			virtual bool Float(const char* key, const char* label, float& value, const FloatRange& range = {}) = 0;
			//! ラジアンで持つ角度を渡す。インスペクターとJSONでは度で扱う。
			//! @param [in]     key        JSONのキー
			//! @param [in]     label      表示名
			//! @param [in,out] radians    角度（ラジアン）。変えられた時は書き換えて返す
			//! @param [in]     minDegrees 範囲の下限（度）
			//! @param [in]     maxDegrees 範囲の上限（度）
			//! @retval true  値を変えた
			//! @retval false 変えていない
			virtual bool Angle(const char* key, const char* label, float& radians, float minDegrees, float maxDegrees) = 0;
			//! 整数の値を渡す。
			//! @param [in]     key     JSONのキー
			//! @param [in]     label   表示名
			//! @param [in,out] value   値。変えられた時は書き換えて返す
			//! @param [in]     minimum 範囲の下限
			//! @param [in]     maximum 範囲の上限
			//! @retval true  値を変えた
			//! @retval false 変えていない
			virtual bool Int(const char* key, const char* label, int& value, int minimum, int maximum) = 0;
			//! 真偽の値を渡す。
			//! @param [in]     key   JSONのキー
			//! @param [in]     label 表示名
			//! @param [in,out] value 値。変えられた時は書き換えて返す
			//! @retval true  値を変えた
			//! @retval false 変えていない
			virtual bool Bool(const char* key, const char* label, bool& value) = 0;
			//! 3成分の値を渡す。
			//! @param [in]     key   JSONのキー
			//! @param [in]     label 表示名
			//! @param [in,out] value 値。変えられた時は書き換えて返す
			//! @param [in]     range インスペクターでの動かし方
			//! @retval true  値を変えた
			//! @retval false 変えていない
			virtual bool Vec3(const char* key, const char* label, Vector3& value, const FloatRange& range = {}) = 0;
			//! 回転を渡す。JSONではクォータニオン、インスペクターではX・Y・Z軸の度で扱う。
			//! @param [in]     key   JSONのキー
			//! @param [in]     label 表示名
			//! @param [in,out] value 回転。変えられた時は書き換えて返す
			//! @retval true  値を変えた
			//! @retval false 変えていない
			virtual bool Rotation(const char* key, const char* label, Quaternion& value) = 0;
			//! 色を渡す。
			//! @param [in]     key   JSONのキー
			//! @param [in]     label 表示名
			//! @param [in,out] value 色。変えられた時は書き換えて返す
			//! @retval true  値を変えた
			//! @retval false 変えていない
			virtual bool ColorValue(const char* key, const char* label, Color& value) = 0;
			//! ワールド座標の地点の並び（巡回路など）を渡す。
			//! @detail エディタは画面上にも地点を描き、ギズモで動かせる。
			//! @param [in]     key   JSONのキー
			//! @param [in]     label 表示名
			//! @param [in,out] value 地点の並び。変えられた時は書き換えて返す
			//! @retval true  値を変えた
			//! @retval false 変えていない
			virtual bool WorldPoints(const char* key, const char* label, std::vector<Vector3>& value) = 0;

			//! 表示するだけの値を渡す。JSONには書かない。
			//! @param [in] label 表示名
			//! @param [in] value 表示する文字列
			virtual void Text(const char* label, const std::string& value)
			{
				(void)label;
				(void)value;
			}

			//! 確かめるためだけに動かす値（スライダー）を渡す。
			//! @detail インスペクターには出すが、JSONには書かず、読みもしない
			//! （調整値を変えた結果を、その場で見るための入力。例：体力を仮に減らして、画面の赤みの出方を見る）。
			//! @param [in]     label 表示名
			//! @param [in,out] value 値。変えられた時は書き換えて返す
			//! @param [in]     range インスペクターでの動かし方
			//! @retval true  値を変えた
			//! @retval false 変えていない（既定の実装は常にfalse）
			virtual bool PreviewFloat(const char* label, float& value, const FloatRange& range)
			{
				(void)label;
				(void)value;
				(void)range;
				return false;
			}
			//! 値が多い時の見出しを始める。JSONの形には影響しない。
			//! @param [in] label 見出し
			//! @retval true  中身を描く。終わったらEndGroupを呼ぶ（既定の実装は常にtrue）
			//! @retval false 中身を描かずEndGroupも呼ばない
			virtual bool BeginGroup(const char* label)
			{
				(void)label;
				return true;
			}
			//! BeginGroupで始めた見出しを閉じる。
			virtual void EndGroup() {}

		private:
			PropertyScope m_scope = PropertyScope::Kind;	//!< これ以降に渡す値の層
		};

		//! 検証付きのSetterがある小数の値の定型。今の値を写しで受け、変えられた時だけSetterを呼ぶ。
		//! @tparam Setter floatを1つ受け取る関数
		//! @param [in,out] visitor 値を受け取る相手
		//! @param [in]     key     JSONのキー
		//! @param [in]     label   表示名
		//! @param [in]     current 今の値
		//! @param [in]     range   インスペクターでの動かし方
		//! @param [in]     setter  変えられた値を受け取る関数
		//! @retval true  値を変え、setterを呼んだ
		//! @retval false 変えていない
		template <typename Setter>
		bool ReflectFloat(
			PropertyVisitor& visitor, const char* key, const char* label,
			float current, const FloatRange& range, Setter&& setter)
		{
			float value = current;
			if (!visitor.Float(key, label, value, range)) {
				return false;
			}
			setter(value);
			return true;
		}

		//! 検証付きのSetterがある角度（ラジアン）の定型。今の値を写しで受け、変えられた時だけSetterを呼ぶ。
		//! @tparam Setter floatを1つ受け取る関数
		//! @param [in,out] visitor    値を受け取る相手
		//! @param [in]     key        JSONのキー
		//! @param [in]     label      表示名
		//! @param [in]     current    今の角度（ラジアン）
		//! @param [in]     minDegrees 範囲の下限（度）
		//! @param [in]     maxDegrees 範囲の上限（度）
		//! @param [in]     setter     変えられた角度（ラジアン）を受け取る関数
		//! @retval true  値を変え、setterを呼んだ
		//! @retval false 変えていない
		template <typename Setter>
		bool ReflectAngle(
			PropertyVisitor& visitor, const char* key, const char* label,
			float current, float minDegrees, float maxDegrees, Setter&& setter)
		{
			float value = current;
			if (!visitor.Angle(key, label, value, minDegrees, maxDegrees)) {
				return false;
			}
			setter(value);
			return true;
		}
	} // namespace Reflection
} // namespace Engine
