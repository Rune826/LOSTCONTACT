//! @file MapObjectRecord.cpp
//! @brief MapObjectRecordの値を読む関数の実装

#include "MapObjectRecord.h"

#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Map {
		//----------------------------------------------------------------------------
		//! 記録のTransformの位置を読む。
		//! @detail values の Transform の position を読む。無ければ原点を返す。
		//----------------------------------------------------------------------------
		Engine::Vector3 ReadRecordPosition(const MapObjectRecord& record)
		{
			Engine::Vector3 position = Engine::Vector3::Zero;
			const auto transform = record.Values.find("Transform");
			if (transform != record.Values.end() && transform->is_object()) {
				const auto found = transform->find("position");
				if (found != transform->end()) {
					Engine::Reflection::FromJsonArray(*found, position);
				}
			}
			return position;
		}

		//----------------------------------------------------------------------------
		//! 記録のEnemyの巡回路を読む。
		//! @detail values の EnemyController の waypoints を読む。
		//----------------------------------------------------------------------------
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
			// 1つでも読めない地点があれば、並び全体を使わない
			// （JsonPropertyReader::WorldPointsと同じ規則。途中までの巡回路にしない）。
			for (const Json& element : *found) {
				Engine::Vector3 point;
				if (!Engine::Reflection::FromJsonArray(element, point)) {
					Engine::LogError(record.Name + " の巡回路に読めない地点があるので、巡回路を使いません。");
					return {};
				}
				waypoints.push_back(point);
			}
			return waypoints;
		}

		//----------------------------------------------------------------------------
		//! 組み立て方を決める値（params）の真偽値を読む。
		//----------------------------------------------------------------------------
		bool ReadRecordFlag(const MapObjectRecord& record, const char* key)
		{
			const auto found = record.Params.find(key);
			return found != record.Params.end() && found->is_boolean() && found->get<bool>();
		}

		//----------------------------------------------------------------------------
		//! 種類kindの物がちょうど1つなら、それを返す。
		//----------------------------------------------------------------------------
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
