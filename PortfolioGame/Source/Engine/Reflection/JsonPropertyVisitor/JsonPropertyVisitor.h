#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "../PropertyVisitor.h"

namespace Engine {
	class GameObject;

	namespace Reflection {
		// キーを書いた順のまま保つJSON。保存したファイルの並びがReflectの順になり、差分を読みやすい。
		using Json = nlohmann::ordered_json;

		// floatを、同じfloatへ読み戻せる一番短い10進数としてJSONへ入れる（0.1fを0.10000000149011612と書かない）。
		Json ToJsonNumber(float value);
		Json ToJsonArray(const Vector3& value);
		// 3要素の数値の配列を読む。形が違う・有限でない時はfalseを返してvalueを変えない。
		bool FromJsonArray(const Json& source, Vector3& value);

		// Component::Reflectの値をJSONへ書き出す。filterに合わない層の値は書かない。
		class JsonPropertyWriter final : public PropertyVisitor {
		public:
			JsonPropertyWriter(Json& target, PropertyScopeFilter filter) noexcept;

			bool Float(const char* key, const char* label, float& value, const FloatRange& range) override;
			bool Angle(const char* key, const char* label, float& radians, float minDegrees, float maxDegrees) override;
			bool Int(const char* key, const char* label, int& value, int minimum, int maximum) override;
			bool Bool(const char* key, const char* label, bool& value) override;
			bool Vec3(const char* key, const char* label, Vector3& value, const FloatRange& range) override;
			bool Rotation(const char* key, const char* label, Quaternion& value) override;
			bool ColorValue(const char* key, const char* label, Color& value) override;
			bool WorldPoints(const char* key, const char* label, std::vector<Vector3>& value) override;

		private:
			bool Accepts() const noexcept { return PassesScopeFilter(GetScope(), m_filter); }

			Json& m_target;
			PropertyScopeFilter m_filter;
		};

		// JSONの値をComponent::Reflectへ渡す。キーが無い・形が違う・有限でない値は読まずにfalseを返し、今の値を残す。
		// 今の値と同じ時もfalseを返す（同じ値を読み直すたびに、Setterの後始末が走らないように）。
		class JsonPropertyReader final : public PropertyVisitor {
		public:
			JsonPropertyReader(const Json& source, PropertyScopeFilter filter) noexcept;

			bool Float(const char* key, const char* label, float& value, const FloatRange& range) override;
			bool Angle(const char* key, const char* label, float& radians, float minDegrees, float maxDegrees) override;
			bool Int(const char* key, const char* label, int& value, int minimum, int maximum) override;
			bool Bool(const char* key, const char* label, bool& value) override;
			bool Vec3(const char* key, const char* label, Vector3& value, const FloatRange& range) override;
			bool Rotation(const char* key, const char* label, Quaternion& value) override;
			bool ColorValue(const char* key, const char* label, Color& value) override;
			bool WorldPoints(const char* key, const char* label, std::vector<Vector3>& value) override;

		private:
			// 層が合い、キーがある時だけ、その値を返す。
			const Json* Find(const char* key) const;

			const Json& m_source;
			PropertyScopeFilter m_filter;
		};

		// GameObjectが持つComponentのうち、エディタに出す物（型名があり、非表示でない物）の値を
		// { "型名": { ... }, "型名#1": { ... } } の形で書く。同じ型が複数ある時は2つ目から「#番号」を付ける。値の無いComponentは書かない。
		Json WriteObjectValues(GameObject& object, PropertyScopeFilter filter);
		// WriteObjectValuesの形のJSONを、同じ型名・同じ番号のComponentへ読み込む。
		void ReadObjectValues(GameObject& object, const Json& values, PropertyScopeFilter filter);
	} // namespace Reflection
} // namespace Engine
