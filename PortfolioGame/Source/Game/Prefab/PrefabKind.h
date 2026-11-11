#pragma once

#include <string_view>

namespace Game {
	namespace Prefab {
		// 種類の名前。マップのJSONの "kind" と GameObject::GetKind で使い、どの組み立て方で作るかを決める。
		// 変えると保存済みのJSONを読めなくなる。
		namespace Kind {
			inline constexpr const char* Camera = "Camera";
			inline constexpr const char* Player = "Player";
			inline constexpr const char* Floor = "Floor";
			inline constexpr const char* Wall = "Wall";
			inline constexpr const char* Pillar = "Pillar";
			inline constexpr const char* Goal = "Goal";
			inline constexpr const char* Crate = "Crate";
			inline constexpr const char* Locker = "Locker";
			inline constexpr const char* Light = "Light";
			inline constexpr const char* Lamp = "Lamp";
			inline constexpr const char* Enemy = "Enemy";
			inline constexpr const char* StageFlow = "StageFlow";
		}

		// エディタのヒエラルキーに出す、種類の表示名。知らない種類は「その他」。
		const char* GetKindDisplayLabel(std::string_view kind) noexcept;
		// 組み立て方を知っている種類か。
		bool IsKnownKind(std::string_view kind) noexcept;
	} // namespace Prefab
} // namespace Game
