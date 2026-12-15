//! @file JsonPropertyVisitor.h
//! @brief Component::Reflectの値をJSONへ書き出す・JSONから読み込むPropertyVisitorと、GameObject単位の読み書き

#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "../PropertyVisitor.h"

namespace Engine {
	class GameObject;

	namespace Reflection {
		//! キーを書いた順のまま保つJSON。
		//! @detail 保存したファイルの並びがReflectの順になり、差分を読みやすい。
		using Json = nlohmann::ordered_json;

		//  floatを、同じfloatへ読み戻せる一番短い10進数としてJSONへ入れる。
		//! @param [in] value 入れる値
		//! @return JSONの数値（0.1fを0.10000000149011612と書かない）
		Json ToJsonNumber(float value);
		//  3成分の値を、3要素の数値の配列にする。
		//! @param [in] value 入れる値
		//! @return x・y・zの順の配列
		Json ToJsonArray(const Vector3& value);
		//  3要素の数値の配列を読む。
		//! @param [in]  source 読むJSON
		//! @param [out] value  読んだ値。読めなかった時は変えない
		//! @retval true  読んだ
		//! @retval false 形が違う・有限でない値がある
		bool FromJsonArray(const Json& source, Vector3& value);

		//! Component::Reflectの値をJSONへ書き出す。filterに合わない層の値は書かない。
		//! @detail 値は書き出すだけで変えないので、各関数は常にfalseを返す。
		class JsonPropertyWriter final : public PropertyVisitor {
		public:
			//  書き出し先と扱う層を受け取って作る。
			//! @param [in,out] target 書き出し先のJSON。呼び出し側が、書き終えるまで持っておく
			//! @param [in]     filter 書く層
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
			//! 今の値の層を書くかを返す。
			//! @retval true  書く
			//! @retval false filterに合わないので書かない
			bool Accepts() const noexcept { return PassesScopeFilter(GetScope(), m_filter); }

			Json& m_target;					//!< 書き出し先のJSON（非所有）
			PropertyScopeFilter m_filter;	//!< 書く層
		};

		//! JSONの値をComponent::Reflectへ渡す。
		//! @detail キーが無い・形が違う・有限でない値は読まずにfalseを返し、今の値を残す。
		//! 今の値と同じ時もfalseを返す（同じ値を読み直すたびに、Setterの後始末が走らないように）。
		class JsonPropertyReader final : public PropertyVisitor {
		public:
			//  読み込み元と扱う層を受け取って作る。
			//! @param [in] source 読み込み元のJSON。呼び出し側が、読み終えるまで持っておく
			//! @param [in] filter 読む層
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
			//  層が合い、キーがある時だけ、その値を返す。
			//! @param [in] key JSONのキー
			//! @return キーの値。層が合わない・読み込み元がオブジェクトでない・キーが無い時はnullptr
			const Json* Find(const char* key) const;

			const Json& m_source;			//!< 読み込み元のJSON（非所有）
			PropertyScopeFilter m_filter;	//!< 読む層
		};

		//  GameObjectが持つComponentのうち、エディタに出す物の値をJSONへ書く。
		//! @param [in,out] object 書き出すGameObject。各ComponentのReflectを呼ぶ
		//! @param [in]     filter 書く層
		//! @return Componentごとの値。`{ "型名": { ... }, "型名#1": { ... } }` の形
		Json WriteObjectValues(GameObject& object, PropertyScopeFilter filter);
		//  WriteObjectValuesの形のJSONを、同じ型名・同じ番号のComponentへ読み込む。
		//! @param [in,out] object 読み込む先のGameObject
		//! @param [in]     values WriteObjectValuesの形のJSON。オブジェクトでなければ何もしない
		//! @param [in]     filter 読む層
		void ReadObjectValues(GameObject& object, const Json& values, PropertyScopeFilter filter);
	} // namespace Reflection
} // namespace Engine
