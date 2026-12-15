//! @file MapObjectRecord.h
//! @brief マップに置く1体ぶんの値と、その値を読む関数

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "../../../Engine/Reflection/JsonPropertyVisitor/JsonPropertyVisitor.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Game {
	namespace Map {
		//! マップの値を持つJSONの型。
		using Json = Engine::Reflection::Json;

		//! マップに置く1体ぶんの値。
		struct MapObjectRecord {
			std::string Name;				//!< 1体ごとの名前（「ロッカー_001」「壁_012」）。マップの中で重ならない。
			std::string Kind;				//!< 種類（"Wall"、"Enemy"）。どの組み立て方で作るかを決める。
			Json Params = Json::object();	//!< 組み立て方を決める値（壁の窓の有無など）。作った後は変えられない。
			//! 1体ごとの値。`{ "Transform": { ... }, "EnemyController": { "waypoints": ... } }` の形。
			Json Values = Json::object();
		};

		//  記録のTransformの位置を読む。
		//! @param [in] record 読む記録
		//! @return 位置。無ければ原点
		Engine::Vector3 ReadRecordPosition(const MapObjectRecord& record);
		//  記録のEnemyの巡回路を読む。
		//! @param [in] record 読む記録
		//! @return 巡回路の地点。無い時と、読めない地点が1つでもある時（エラーを出す）は空
		std::vector<Engine::Vector3> ReadRecordWaypoints(const MapObjectRecord& record);
		//  組み立て方を決める値（params）の真偽値を読む。
		//! @param [in] record 読む記録
		//! @param [in] key    値のキー
		//! @retval true  値がtrue
		//! @retval false 値がfalse、無い、または真偽値でない
		bool ReadRecordFlag(const MapObjectRecord& record, const char* key);
		//  種類kindの物がちょうど1つなら、それを返す。
		//! @param [in] records 記録の一覧
		//! @param [in] kind    探す種類
		//! @return 見つけた記録。無いか2つ以上ならnullptr
		const MapObjectRecord* FindSingleRecord(const std::vector<MapObjectRecord>& records, std::string_view kind);
	} // namespace Map
} // namespace Game
