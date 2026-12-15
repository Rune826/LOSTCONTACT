//! @file JsonPropertyVisitor.cpp
//! @brief JsonPropertyWriter・JsonPropertyReaderと、GameObject単位のJSONの読み書きの実装

#include "JsonPropertyVisitor.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <map>
#include <string_view>
#include <system_error>

#include "../../GameObject/GameObject.h"
#include "../../Utility/Debug/Debug.h"

namespace Engine {
	namespace Reflection {
		namespace {
			//! 角度を書く時の丸めの細かさ（10000で小数第4位まで）。
			//! @detail 角度は度で、小数第4位までに丸めて書く。ラジアンとの変換で出る端数を消し、保存のたびに値が揺れないようにする。
			constexpr double AngleRoundScale = 10000.0;
			//! ラジアンを度へ直す倍率。
			constexpr double RadiansToDegrees = 180.0 / 3.14159265358979323846;

			//----------------------------------------------------------------------------
			//! 範囲外の値を範囲へ収め、収めたことを知らせる。
			//! @detail JSONを手で書いた時の書き間違いに気づけるように、警告を出す。
			//! @param [in] key     JSONのキー（警告に出す）
			//! @param [in] value   読んだ値
			//! @param [in] minimum 範囲の下限
			//! @param [in] maximum 範囲の上限
			//! @return 範囲へ収めた値
			//----------------------------------------------------------------------------
			float ClampToRange(const char* key, float value, float minimum, float maximum)
			{
				if (value >= minimum && value <= maximum) {
					return value;
				}
				Engine::LogWarning(std::string(key) + " の値 " + std::to_string(value) + " が範囲外なので、範囲へ収めました。");
				return std::clamp(value, minimum, maximum);
			}

			//----------------------------------------------------------------------------
			//! ちょうどCount個の要素の配列を、有限のfloatとして読む。
			//! @tparam Count 要素の数
			//! @param [in]  source 読むJSON
			//! @param [out] values 読んだ値。途中で失敗した時は、そこまでの要素だけが書き換わっている
			//! @retval true  読んだ
			//! @retval false 配列でない・要素の数が違う・数値でないか有限でない要素がある
			//----------------------------------------------------------------------------
			template <std::size_t Count>
			bool ReadFloats(const Json& source, std::array<float, Count>& values)
			{
				if (!source.is_array() || source.size() != Count) {
					return false;
				}
				for (std::size_t index = 0; index < Count; ++index) {
					if (!source[index].is_number()) {
						return false;
					}
					const float value = source[index].get<float>();
					if (!std::isfinite(value)) {
						return false;
					}
					values[index] = value;
				}
				return true;
			}

			//----------------------------------------------------------------------------
			//! Componentを数える時の名前を作る。
			//! @detail 同じ型の2つ目からは「型名 `#1`」「型名 `#2`」になる。
			//! @param [in] typeName Componentの型名
			//! @param [in] index    同じ型の中での番号（0から）
			//! @return 名前。indexが0なら型名そのもの
			//----------------------------------------------------------------------------
			std::string MakeComponentKey(const char* typeName, int index)
			{
				return index == 0 ? std::string(typeName) : std::string(typeName) + "#" + std::to_string(index);
			}

			//----------------------------------------------------------------------------
			//! エディタに出すComponentへ、キーを付けて順に関数を呼ぶ。
			//! @detail 型名が無い物・エディタで非表示の物は飛ばす。
			//! Transformを他の値が決めるGameObject（Enemy・カメラ）では、Transformを飛ばす。
			//! @tparam Function Componentとキーを受け取る関数
			//! @param [in,out] object   Componentを持つGameObject
			//! @param [in]     function Componentごとに呼ぶ関数
			//----------------------------------------------------------------------------
			template <typename Function>
			void ForEachEditableComponent(GameObject& object, Function&& function)
			{
				std::map<std::string, int> counts;
				for (const auto& component : object.GetComponents()) {
					const char* typeName = component->GetTypeName();
					if (!typeName || component->IsEditorHidden()) {
						continue;
					}
					if (object.IsTransformDerived() && std::string_view(typeName) == "Transform") {
						continue;
					}
					const int index = counts[typeName]++;
					function(*component, MakeComponentKey(typeName, index));
				}
			}
		}

		//----------------------------------------------------------------------------
		//! floatを、同じfloatへ読み戻せる一番短い10進数としてJSONへ入れる。
		//! @detail 一番短い表記を作れなかった時は、floatをそのままdoubleにして入れる。
		//----------------------------------------------------------------------------
		Json ToJsonNumber(float value)
		{
			// floatの一番短い10進表記をdoubleとして持たせると、dumpも同じ表記になる。
			std::array<char, 32> buffer{};
			const std::to_chars_result written = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
			double result = static_cast<double>(value);
			if (written.ec == std::errc()) {
				double parsed = 0.0;
				const std::from_chars_result read = std::from_chars(buffer.data(), written.ptr, parsed);
				if (read.ec == std::errc()) {
					result = parsed;
				}
			}
			return Json(result);
		}

		//----------------------------------------------------------------------------
		//! 3成分の値を、3要素の数値の配列にする。
		//----------------------------------------------------------------------------
		Json ToJsonArray(const Vector3& value)
		{
			return Json::array({ ToJsonNumber(value.x), ToJsonNumber(value.y), ToJsonNumber(value.z) });
		}

		//----------------------------------------------------------------------------
		//! 3要素の数値の配列を読む。
		//! @detail 全ての要素を読めた時だけvalueを書き換える。
		//----------------------------------------------------------------------------
		bool FromJsonArray(const Json& source, Vector3& value)
		{
			std::array<float, 3> values{};
			if (!ReadFloats(source, values)) {
				return false;
			}
			value = Vector3(values[0], values[1], values[2]);
			return true;
		}

		// -----------------------------------------------------------------------------
		// 書き出し
		// -----------------------------------------------------------------------------

		//----------------------------------------------------------------------------
		//! 書き出し先と扱う層を受け取って作る。
		//----------------------------------------------------------------------------
		JsonPropertyWriter::JsonPropertyWriter(Json& target, PropertyScopeFilter filter) noexcept
			: m_target(target),
			m_filter(filter)
		{
		}

		//----------------------------------------------------------------------------
		//! 小数の値を、一番短い10進数で書く。
		//----------------------------------------------------------------------------
		bool JsonPropertyWriter::Float(const char* key, const char*, float& value, const FloatRange&)
		{
			if (Accepts()) {
				m_target[key] = ToJsonNumber(value);
			}
			return false;
		}

		//----------------------------------------------------------------------------
		//! 角度を、度にして小数第4位までに丸めて書く。
		//----------------------------------------------------------------------------
		bool JsonPropertyWriter::Angle(const char* key, const char*, float& radians, float, float)
		{
			if (Accepts()) {
				const double degrees = static_cast<double>(radians) * RadiansToDegrees;
				m_target[key] = std::round(degrees * AngleRoundScale) / AngleRoundScale;
			}
			return false;
		}

		//----------------------------------------------------------------------------
		//! 整数の値を書く。
		//----------------------------------------------------------------------------
		bool JsonPropertyWriter::Int(const char* key, const char*, int& value, int, int)
		{
			if (Accepts()) {
				m_target[key] = value;
			}
			return false;
		}

		//----------------------------------------------------------------------------
		//! 真偽の値を書く。
		//----------------------------------------------------------------------------
		bool JsonPropertyWriter::Bool(const char* key, const char*, bool& value)
		{
			if (Accepts()) {
				m_target[key] = value;
			}
			return false;
		}

		//----------------------------------------------------------------------------
		//! 3成分の値を、3要素の配列で書く。
		//----------------------------------------------------------------------------
		bool JsonPropertyWriter::Vec3(const char* key, const char*, Vector3& value, const FloatRange&)
		{
			if (Accepts()) {
				m_target[key] = ToJsonArray(value);
			}
			return false;
		}

		//----------------------------------------------------------------------------
		//! 回転を、クォータニオンのx・y・z・wの4要素の配列で書く。
		//----------------------------------------------------------------------------
		bool JsonPropertyWriter::Rotation(const char* key, const char*, Quaternion& value)
		{
			if (Accepts()) {
				m_target[key] = Json::array({
					ToJsonNumber(value.x), ToJsonNumber(value.y), ToJsonNumber(value.z), ToJsonNumber(value.w) });
			}
			return false;
		}

		//----------------------------------------------------------------------------
		//! 色を、4要素の配列で書く。
		//----------------------------------------------------------------------------
		bool JsonPropertyWriter::ColorValue(const char* key, const char*, Color& value)
		{
			if (Accepts()) {
				m_target[key] = Json::array({
					ToJsonNumber(value.x), ToJsonNumber(value.y), ToJsonNumber(value.z), ToJsonNumber(value.w) });
			}
			return false;
		}

		//----------------------------------------------------------------------------
		//! 地点の並びを、3要素の配列の配列で書く。
		//----------------------------------------------------------------------------
		bool JsonPropertyWriter::WorldPoints(const char* key, const char*, std::vector<Vector3>& value)
		{
			if (Accepts()) {
				Json points = Json::array();
				for (const Vector3& point : value) {
					points.push_back(ToJsonArray(point));
				}
				m_target[key] = std::move(points);
			}
			return false;
		}

		// -----------------------------------------------------------------------------
		// 読み込み
		// -----------------------------------------------------------------------------

		//----------------------------------------------------------------------------
		//! 読み込み元と扱う層を受け取って作る。
		//----------------------------------------------------------------------------
		JsonPropertyReader::JsonPropertyReader(const Json& source, PropertyScopeFilter filter) noexcept
			: m_source(source),
			m_filter(filter)
		{
		}

		//----------------------------------------------------------------------------
		//! 層が合い、キーがある時だけ、その値を返す。
		//----------------------------------------------------------------------------
		const Json* JsonPropertyReader::Find(const char* key) const
		{
			if (!PassesScopeFilter(GetScope(), m_filter) || !m_source.is_object()) {
				return nullptr;
			}
			const auto found = m_source.find(key);
			return found != m_source.end() ? &*found : nullptr;
		}

		//----------------------------------------------------------------------------
		//! 小数の値を読む。
		//! @detail 範囲がある時は範囲へ収める（収めたら警告を出す）。
		//----------------------------------------------------------------------------
		bool JsonPropertyReader::Float(const char* key, const char*, float& value, const FloatRange& range)
		{
			const Json* found = Find(key);
			if (!found || !found->is_number()) {
				return false;
			}
			float read = found->get<float>();
			if (!std::isfinite(read)) {
				return false;
			}
			// インスペクターと同じ範囲へ収める（手で書いたJSONの、0除算や止まりにつながる値を入れない）。
			if (range.Min < range.Max) {
				read = ClampToRange(key, read, range.Min, range.Max);
			}
			if (read == value) {
				return false;
			}
			value = read;
			return true;
		}

		//----------------------------------------------------------------------------
		//! 度で書かれた角度を読み、ラジアンにして渡す。
		//! @detail 範囲がある時は、度のまま範囲へ収める（収めたら警告を出す）。
		//----------------------------------------------------------------------------
		bool JsonPropertyReader::Angle(const char* key, const char*, float& radians, float minDegrees, float maxDegrees)
		{
			const Json* found = Find(key);
			if (!found || !found->is_number()) {
				return false;
			}
			float degrees = found->get<float>();
			if (!std::isfinite(degrees)) {
				return false;
			}
			if (minDegrees < maxDegrees) {
				degrees = ClampToRange(key, degrees, minDegrees, maxDegrees);
			}
			const float read = DirectX::XMConvertToRadians(degrees);
			if (read == radians) {
				return false;
			}
			radians = read;
			return true;
		}

		//----------------------------------------------------------------------------
		//! 整数の値を読む。
		//! @detail 整数で書かれた物だけを読む。範囲がある時は範囲へ収める（収めたら警告を出す）。
		//----------------------------------------------------------------------------
		bool JsonPropertyReader::Int(const char* key, const char*, int& value, int minimum, int maximum)
		{
			const Json* found = Find(key);
			if (!found || !found->is_number_integer()) {
				return false;
			}
			int read = found->get<int>();
			if (minimum < maximum && (read < minimum || read > maximum)) {
				Engine::LogWarning(std::string(key) + " の値 " + std::to_string(read) + " が範囲外なので、範囲へ収めました。");
				read = std::clamp(read, minimum, maximum);
			}
			if (read == value) {
				return false;
			}
			value = read;
			return true;
		}

		//----------------------------------------------------------------------------
		//! 真偽の値を読む。
		//----------------------------------------------------------------------------
		bool JsonPropertyReader::Bool(const char* key, const char*, bool& value)
		{
			const Json* found = Find(key);
			if (!found || !found->is_boolean() || found->get<bool>() == value) {
				return false;
			}
			value = found->get<bool>();
			return true;
		}

		//----------------------------------------------------------------------------
		//! 3成分の値を、3要素の配列から読む。範囲へは収めない。
		//----------------------------------------------------------------------------
		bool JsonPropertyReader::Vec3(const char* key, const char*, Vector3& value, const FloatRange&)
		{
			const Json* found = Find(key);
			Vector3 read;
			if (!found || !FromJsonArray(*found, read) || read == value) {
				return false;
			}
			value = read;
			return true;
		}

		//----------------------------------------------------------------------------
		//! 回転を、クォータニオンのx・y・z・wの4要素の配列から読む。
		//! @detail 長さはそろえずに、読んだままの値を渡す。
		//----------------------------------------------------------------------------
		bool JsonPropertyReader::Rotation(const char* key, const char*, Quaternion& value)
		{
			const Json* found = Find(key);
			std::array<float, 4> values{};
			if (!found || !ReadFloats(*found, values)) {
				return false;
			}
			const Quaternion read(values[0], values[1], values[2], values[3]);
			if (read == value) {
				return false;
			}
			value = read;
			return true;
		}

		//----------------------------------------------------------------------------
		//! 色を、4要素の配列から読む。
		//----------------------------------------------------------------------------
		bool JsonPropertyReader::ColorValue(const char* key, const char*, Color& value)
		{
			const Json* found = Find(key);
			std::array<float, 4> values{};
			if (!found || !ReadFloats(*found, values)) {
				return false;
			}
			const Color read(values[0], values[1], values[2], values[3]);
			if (read == value) {
				return false;
			}
			value = read;
			return true;
		}

		//----------------------------------------------------------------------------
		//! 地点の並びを、3要素の配列の配列から読む。
		//----------------------------------------------------------------------------
		bool JsonPropertyReader::WorldPoints(const char* key, const char*, std::vector<Vector3>& value)
		{
			const Json* found = Find(key);
			if (!found || !found->is_array()) {
				return false;
			}
			// 1つでも読めない地点があれば、並び全体を読まない（途中までの巡回路にしない）。
			std::vector<Vector3> points;
			points.reserve(found->size());
			for (const Json& element : *found) {
				Vector3 point;
				if (!FromJsonArray(element, point)) {
					Engine::LogError(std::string(key) + " に読めない地点があるので、地点の並びを読みません。");
					return false;
				}
				points.push_back(point);
			}
			if (points == value) {
				return false;
			}
			value = std::move(points);
			return true;
		}

		// -----------------------------------------------------------------------------
		// GameObject単位の読み書き
		// -----------------------------------------------------------------------------

		//----------------------------------------------------------------------------
		//! GameObjectが持つComponentのうち、エディタに出す物の値をJSONへ書く。
		//! @detail エディタに出す物は、型名があり、非表示でない物。
		//! 同じ型が複数ある時は2つ目から「`#番号`」を付ける。値の無いComponentは書かない。
		//----------------------------------------------------------------------------
		Json WriteObjectValues(GameObject& object, PropertyScopeFilter filter)
		{
			Json values = Json::object();
			ForEachEditableComponent(object, [&](Component::Component& component, const std::string& key) {
				Json componentValues = Json::object();
				JsonPropertyWriter writer(componentValues, filter);
				component.Reflect(writer);
				if (!componentValues.empty()) {
					values[key] = std::move(componentValues);
				}
			});
			return values;
		}

		//----------------------------------------------------------------------------
		//! WriteObjectValuesの形のJSONを、同じ型名・同じ番号のComponentへ読み込む。
		//! @detail JSONに無いComponent・値がオブジェクトでないComponentは読まない。
		//----------------------------------------------------------------------------
		void ReadObjectValues(GameObject& object, const Json& values, PropertyScopeFilter filter)
		{
			if (!values.is_object()) {
				return;
			}
			ForEachEditableComponent(object, [&](Component::Component& component, const std::string& key) {
				const auto found = values.find(key);
				if (found == values.end() || !found->is_object()) {
					return;
				}
				JsonPropertyReader reader(*found, filter);
				component.Reflect(reader);
			});
		}
	} // namespace Reflection
} // namespace Engine
