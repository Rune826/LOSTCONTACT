#pragma once

namespace Game {
	namespace Map {
		// マップのファイル（Assets/Maps/）。マップを足す時は、JSONを1つ足してここに1行足す。
		namespace MapList {
			// 企画書「ステージ（初版の値）」のステージ（施設の1フロア、9×7区画）。
			inline constexpr const char* Stage01 = "Assets/Maps/Stage01.json";
			// 自己検証用の部屋（5×5区画）。自己検証の配置はこの部屋に合わせてあるので、読み取り専用にしてある。
			inline constexpr const char* TestRoom = "Assets/Maps/TestRoom.json";
		}
	} // namespace Map
} // namespace Game
