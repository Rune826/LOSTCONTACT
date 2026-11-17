#pragma once

#include <span>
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
			inline constexpr const char* ReflectionProbe = "ReflectionProbe";
			inline constexpr const char* Enemy = "Enemy";
			inline constexpr const char* StageFlow = "StageFlow";
		}

		// 小物：SFのモジュールキット（Assets/Stage/SciFiKit）の部品を1つ置くだけの物。
		// 種類ごとに「どの部品を、どの大きさで、当たり判定つきで置くか」を表にしてある（PrefabKind.cpp）。
		// 小物を増やす時は、Tools/import_stage_kit.py で部品を取り込み、表に1行足す。組み立てはStagePrefabsのCreatePropが行う。
		struct PropDefinition {
			const char* Kind;	// 種類の名前（マップのJSONの "kind"）。変えると保存済みのJSONを読めなくなる。
			const char* Label;	// エディタに出す表示名
			const char* Model;	// キットの部品の名前（拡張子なし）
			float Scale;		// 部品（cm単位）へ掛ける拡大率
			bool IsSolid;		// 当たり判定を持つか。持つ物は壁や箱と同じく、通り抜けられず、視線と弾を遮り、カバーにも使える。
		};
		// 小物の表（エディタの「足す > 小物」に、この順で出す）。
		std::span<const PropDefinition> GetPropDefinitions() noexcept;
		// 種類の名前から小物を引く。小物でなければnullptr。
		const PropDefinition* FindPropDefinition(std::string_view kind) noexcept;
		// エディタの「足す」で、小物をまとめる見出し。
		inline constexpr const char* PropGroupLabel = "小物";

		// エディタのヒエラルキーに出す、種類の表示名。知らない種類は「その他」。
		const char* GetKindDisplayLabel(std::string_view kind) noexcept;
		// 組み立て方を知っている種類か。
		bool IsKnownKind(std::string_view kind) noexcept;
	} // namespace Prefab
} // namespace Game
