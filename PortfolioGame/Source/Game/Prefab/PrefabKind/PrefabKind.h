//! @file PrefabKind.h
//! @brief 物の種類の名前と、小物の表・種類の表示名を引く関数
//! @detail Kindの中の種類の名前は、マップのJSONの "kind" とGameObject::GetKindで使い、どの組み立て方で作るかを決める。
//! 変えると保存済みのJSONを読めなくなる。

#pragma once

#include <span>
#include <string_view>

namespace Game {
	namespace Prefab {
		namespace Kind {
			inline constexpr const char* Camera = "Camera";						//!< カメラ
			inline constexpr const char* Player = "Player";						//!< Player
			inline constexpr const char* Floor = "Floor";						//!< 床
			inline constexpr const char* Wall = "Wall";							//!< 壁
			inline constexpr const char* Pillar = "Pillar";						//!< 柱
			inline constexpr const char* Goal = "Goal";							//!< 目標地点
			inline constexpr const char* Crate = "Crate";						//!< 箱
			inline constexpr const char* Locker = "Locker";						//!< 隠れ場所
			inline constexpr const char* Light = "Light";						//!< 平行光源
			inline constexpr const char* Lamp = "Lamp";							//!< 照明
			inline constexpr const char* ReflectionProbe = "ReflectionProbe";	//!< 反射のプローブ
			inline constexpr const char* Enemy = "Enemy";						//!< Enemy
			inline constexpr const char* StageFlow = "StageFlow";				//!< 進行
		}

		//! 小物：SFのモジュールキット（`Assets/Stage/SciFiKit`）の部品を1つ置くだけの物の定義。
		//! @detail 種類ごとに「どの部品を、どの大きさで、当たり判定つきで置くか」を表にしてある（PrefabKind.cpp）。
		//! 小物を増やす時は、`Tools/import_stage_kit.py` で部品を取り込み、表に1行足す。組み立てはStagePrefabsのCreatePropが行う。
		struct PropDefinition {
			//! 種類の名前（マップのJSONの "kind"）。変えると保存済みのJSONを読めなくなる。
			const char* Kind;
			const char* Label;	//!< エディタに出す表示名
			const char* Model;	//!< キットの部品の名前（拡張子なし）
			float Scale;		//!< 部品（cm単位）へ掛ける拡大率
			//! 当たり判定を持つか。持つ物は壁や箱と同じく、通り抜けられず、視線と弾を遮り、カバーにも使える。
			bool IsSolid;
		};
		//  小物の表を返す。
		//! @return 小物の表（エディタの「足す > 小物」に、この順で出す）
		std::span<const PropDefinition> GetPropDefinitions() noexcept;
		//  種類の名前から小物を引く。
		//! @param [in] kind 種類の名前
		//! @return 小物の定義。小物でなければnullptr
		const PropDefinition* FindPropDefinition(std::string_view kind) noexcept;
		//! エディタの「足す」で、小物をまとめる見出し。
		inline constexpr const char* PropGroupLabel = "小物";

		//  エディタのヒエラルキーに出す、種類の表示名を返す。
		//! @param [in] kind 種類の名前
		//! @return 種類の表示名。知らない種類は「その他」
		const char* GetKindDisplayLabel(std::string_view kind) noexcept;
		//  組み立て方を知っている種類かを調べる。
		//! @param [in] kind 種類の名前
		//! @retval true  知っている種類（小物を含む）
		//! @retval false 知らない種類
		bool IsKnownKind(std::string_view kind) noexcept;
	} // namespace Prefab
} // namespace Game
