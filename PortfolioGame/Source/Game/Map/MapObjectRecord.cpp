#include "MapObjectRecord.h"

namespace Game {
	namespace Map {
		Engine::Vector3 ReadRecordPosition(const MapObjectRecord& record)
		{
			Engine::Vector3 position = Engine::Vector3::Zero;
			const auto transform = record.Values.find("Transform");
			if (transform != record.Values.end() && transform->is_object()) {
				const auto found = transform->find("position");
				if (found != transform->end()) {
					Engine::Editor::FromJsonArray(*found, position);
				}
			}
			return position;
		}

		std::vector<Engine::Vector3> ReadRecordWaypoints(const MapObjectRecord& record)
		{
			std::vector<Engine::Vector3> waypoints;
			const auto controller = record.Values.find("EnemyController");
			if (controller == record.Values.end() || !controller->is_object()) {
				return waypoints;
			}
			const auto found = controller->find("waypoints");
			if (found == controller->end() || !found->is_array()) {
				return waypoints;
			}
			for (const Json& element : *found) {
				Engine::Vector3 point;
				if (Engine::Editor::FromJsonArray(element, point)) {
					waypoints.push_back(point);
				}
			}
			return waypoints;
		}

		bool ReadRecordFlag(const MapObjectRecord& record, const char* key)
		{
			const auto found = record.Params.find(key);
			return found != record.Params.end() && found->is_boolean() && found->get<bool>();
		}

		const MapObjectRecord* FindSingleRecord(const std::vector<MapObjectRecord>& records, std::string_view kind)
		{
			const MapObjectRecord* found = nullptr;
			for (const MapObjectRecord& record : records) {
				if (record.Kind != kind) {
					continue;
				}
				if (found) {
					return nullptr;	// 2つ以上ある。
				}
				found = &record;
			}
			return found;
		}
	} // namespace Map
} // namespace Game
