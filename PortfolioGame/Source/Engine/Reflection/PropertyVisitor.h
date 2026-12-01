#pragma once

#include <cstdio>
#include <string>
#include <vector>

#include "../Utility/CommonTypes.h"

namespace Engine {
	// Componentの値を1つずつ渡す仕組み（Component::Reflect）と、その値のJSONでの読み書き。
	// シーンエディタのインスペクターだけでなく、Releaseでも保存データ（Prefabs.json・マップ）の読み込みに使う。
	namespace Reflection {
		// 値の層。Kindは同じ種類のGameObjectで共通の調整値、Instanceは1体ごとの置き方。
		enum class PropertyScope {
			Kind,
			Instance,
		};

		// どの層を扱うか。JSONの読み書きとインスペクターの編集可否で使う。
		enum class PropertyScopeFilter {
			KindOnly,
			InstanceOnly,
			All,
		};

		inline bool PassesScopeFilter(PropertyScope scope, PropertyScopeFilter filter) noexcept
		{
			switch (filter) {
			case PropertyScopeFilter::KindOnly: return scope == PropertyScope::Kind;
			case PropertyScopeFilter::InstanceOnly: return scope == PropertyScope::Instance;
			case PropertyScopeFilter::All: return true;
			}
			return false;
		}

		// 表示するだけの値（PropertyVisitor::Text）に使う、「(x, y, z)」と数値1つの文字列。
		inline std::string FormatVector(const Vector3& value)
		{
			char buffer[96];
			std::snprintf(buffer, sizeof(buffer), "(%.2f, %.2f, %.2f)", value.x, value.y, value.z);
			return buffer;
		}

		inline std::string FormatFloat(float value)
		{
			char buffer[32];
			std::snprintf(buffer, sizeof(buffer), "%.2f", value);
			return buffer;
		}

		// インスペクターでの数値の動かし方。MinとMaxが同じなら範囲なしのドラッグ、違えばスライダーにする。
		struct FloatRange {
			float Min = 0.0f;
			float Max = 0.0f;
			const char* Format = "%.2f";
			float DragSpeed = 1.0f;
		};

		// Componentが持つ値を1つずつ受け取る。Component::Reflectが、インスペクターの表示・JSONへの書き出し・
		// JSONからの読み込みの3つを同じ関数で済ませるための受け口。
		// 各関数は値を変えた時だけtrueを返す。検証付きのSetterがある値は、Component側がローカル変数で受けて、
		// trueの時だけSetterを呼ぶ。keyはJSONのキー（英数字で、変えると保存済みの値を読めなくなる）、labelは表示名。
		class PropertyVisitor {
		public:
			virtual ~PropertyVisitor() = default;

			// これ以降に渡す値の層。Reflectの中で切り替える。
			void SetScope(PropertyScope scope) noexcept { m_scope = scope; }
			PropertyScope GetScope() const noexcept { return m_scope; }

			virtual bool Float(const char* key, const char* label, float& value, const FloatRange& range = {}) = 0;
			// ラジアンで持つ角度。インスペクターとJSONでは度で扱う。
			virtual bool Angle(const char* key, const char* label, float& radians, float minDegrees, float maxDegrees) = 0;
			virtual bool Int(const char* key, const char* label, int& value, int minimum, int maximum) = 0;
			virtual bool Bool(const char* key, const char* label, bool& value) = 0;
			virtual bool Vec3(const char* key, const char* label, Vector3& value, const FloatRange& range = {}) = 0;
			// 回転。JSONではクォータニオン、インスペクターではX・Y・Z軸の度で扱う。
			virtual bool Rotation(const char* key, const char* label, Quaternion& value) = 0;
			virtual bool ColorValue(const char* key, const char* label, Color& value) = 0;
			// ワールド座標の地点の並び（巡回路など）。エディタは画面上にも地点を描き、ギズモで動かせる。
			virtual bool WorldPoints(const char* key, const char* label, std::vector<Vector3>& value) = 0;

			// 表示するだけの値。JSONには書かない。
			virtual void Text(const char* label, const std::string& value)
			{
				(void)label;
				(void)value;
			}

			// 確かめるためだけに動かす値（スライダー）。インスペクターには出すが、JSONには書かず、読みもしない
			// （調整値を変えた結果を、その場で見るための入力。例：体力を仮に減らして、画面の赤みの出方を見る）。変えた時だけtrue。
			virtual bool PreviewFloat(const char* label, float& value, const FloatRange& range)
			{
				(void)label;
				(void)value;
				(void)range;
				return false;
			}
			// 値が多い時の見出し。falseを返したら中身を描かずEndGroupも呼ばない。JSONの形には影響しない。
			virtual bool BeginGroup(const char* label)
			{
				(void)label;
				return true;
			}
			virtual void EndGroup() {}

		private:
			PropertyScope m_scope = PropertyScope::Kind;
		};

		// 検証付きのSetterがある値の定型。今の値を写しで受け、変えられた時だけSetterを呼ぶ。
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
