#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "../../../Engine/Reflection/JsonPropertyVisitor/JsonPropertyVisitor.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Game {
	namespace Map {
		using Json = Engine::Reflection::Json;

		// マップに置く1体ぶんの値。
		struct MapObjectRecord {
			std::string Name;				// 1体ごとの名前（「鬼A」「壁_012」）。マップの中で重ならない。
			std::string Kind;				// 種類（"Wall"、"Enemy"）。どの組み立て方で作るかを決める。
			Json Params = Json::object();	// 組み立て方を決める値（壁の窓の有無など）。作った後は変えられない。
			Json Values = Json::object();	// 1体ごとの値。{ "Transform": { ... }, "EnemyController": { "waypoints": ... } } の形。
		};

		// Transformの位置。無ければ原点。
		Engine::Vector3 ReadRecordPosition(const MapObjectRecord& record);
		// 鬼の巡回路。読めない地点が1つでもあれば、エラーを出して空を返す。
		std::vector<Engine::Vector3> ReadRecordWaypoints(const MapObjectRecord& record);
		// 組み立て方を決める値（params）の真偽値。無ければfalse。
		bool ReadRecordFlag(const MapObjectRecord& record, const char* key);
		// 種類kindの物がちょうど1つならそれを、無いか2つ以上ならnullptrを返す。
		const MapObjectRecord* FindSingleRecord(const std::vector<MapObjectRecord>& records, std::string_view kind);
	} // namespace Map
} // namespace Game
