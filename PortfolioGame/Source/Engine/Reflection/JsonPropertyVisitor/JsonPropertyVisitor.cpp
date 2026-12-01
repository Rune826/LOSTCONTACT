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
			// 角度は度で、小数第4位までに丸めて書く。ラジアンとの変換で出る端数を消し、保存のたびに値が揺れないようにする。
			constexpr double AngleRoundScale = 10000.0;
			constexpr double RadiansToDegrees = 180.0 / 3.14159265358979323846;

			// 範囲外の値を範囲へ収め、収めたことを知らせる（JSONを手で書いた時の書き間違いに気づけるように）。
			float ClampToRange(const char* key, float value, float minimum, float maximum)
			{
				if (value >= minimum && value <= maximum) {
					return value;
				}
				Engine::LogWarning(std::string(key) + " の値 " + std::to_string(value) + " が範囲外なので、範囲へ収めました。");
				return std::clamp(value, minimum, maximum);
			}

			// 配列の先頭count個を有限のfloatとして読む。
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

			// Componentを数える時の名前。同じ型の2つ目からは「型名#1」「型名#2」になる。
			std::string MakeComponentKey(const char* typeName, int index)
			{
				return index == 0 ? std::string(typeName) : std::string(typeName) + "#" + std::to_string(index);
			}

			// エディタに出すComponentへ、キーを付けて順に関数を呼ぶ。
			// Transformを他の値が決めるGameObject（鬼・カメラ）では、Transformを飛ばす。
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

		Json ToJsonArray(const Vector3& value)
		{
			return Json::array({ ToJsonNumber(value.x), ToJsonNumber(value.y), ToJsonNumber(value.z) });
		}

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
		JsonPropertyWriter::JsonPropertyWriter(Json& target, PropertyScopeFilter filter) noexcept
			: m_target(target),
			m_filter(filter)
		{
		}

		bool JsonPropertyWriter::Float(const char* key, const char*, float& value, const FloatRange&)
		{
			if (Accepts()) {
				m_target[key] = ToJsonNumber(value);
			}
			return false;
		}

		bool JsonPropertyWriter::Angle(const char* key, const char*, float& radians, float, float)
		{
			if (Accepts()) {
				const double degrees = static_cast<double>(radians) * RadiansToDegrees;
				m_target[key] = std::round(degrees * AngleRoundScale) / AngleRoundScale;
			}
			return false;
		}

		bool JsonPropertyWriter::Int(const char* key, const char*, int& value, int, int)
		{
			if (Accepts()) {
				m_target[key] = value;
			}
			return false;
		}

		bool JsonPropertyWriter::Bool(const char* key, const char*, bool& value)
		{
			if (Accepts()) {
				m_target[key] = value;
			}
			return false;
		}

		bool JsonPropertyWriter::Vec3(const char* key, const char*, Vector3& value, const FloatRange&)
		{
			if (Accepts()) {
				m_target[key] = ToJsonArray(value);
			}
			return false;
		}

		bool JsonPropertyWriter::Rotation(const char* key, const char*, Quaternion& value)
		{
			if (Accepts()) {
				m_target[key] = Json::array({
					ToJsonNumber(value.x), ToJsonNumber(value.y), ToJsonNumber(value.z), ToJsonNumber(value.w) });
			}
			return false;
		}

		bool JsonPropertyWriter::ColorValue(const char* key, const char*, Color& value)
		{
			if (Accepts()) {
				m_target[key] = Json::array({
					ToJsonNumber(value.x), ToJsonNumber(value.y), ToJsonNumber(value.z), ToJsonNumber(value.w) });
			}
			return false;
		}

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
		JsonPropertyReader::JsonPropertyReader(const Json& source, PropertyScopeFilter filter) noexcept
			: m_source(source),
			m_filter(filter)
		{
		}

		const Json* JsonPropertyReader::Find(const char* key) const
		{
			if (!PassesScopeFilter(GetScope(), m_filter) || !m_source.is_object()) {
				return nullptr;
			}
			const auto found = m_source.find(key);
			return found != m_source.end() ? &*found : nullptr;
		}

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

		bool JsonPropertyReader::Bool(const char* key, const char*, bool& value)
		{
			const Json* found = Find(key);
			if (!found || !found->is_boolean() || found->get<bool>() == value) {
				return false;
			}
			value = found->get<bool>();
			return true;
		}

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
