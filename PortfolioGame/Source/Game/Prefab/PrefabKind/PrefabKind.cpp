//! @file PrefabKind.cpp
//! @brief 種類の表示名と小物の表の実装

#include "PrefabKind.h"

namespace Game {
	namespace Prefab {
		namespace {
			//! 種類の名前と、エディタに出す表示名の組。
			struct KindLabel {
				const char* Kind;	//!< 種類の名前
				const char* Label;	//!< エディタに出す表示名
			};

			//! 小物以外の種類の表示名の表。
			constexpr KindLabel KindLabels[] = {
				{ Kind::Camera, "カメラ" },
				{ Kind::Player, "主人公" },
				{ Kind::Floor, "床" },
				{ Kind::Wall, "壁" },
				{ Kind::Pillar, "柱" },
				{ Kind::Goal, "目標地点" },
				{ Kind::Crate, "箱" },
				{ Kind::Locker, "隠れ場所" },
				{ Kind::Light, "平行光源" },
				{ Kind::Lamp, "照明" },
				{ Kind::ReflectionProbe, "反射のプローブ" },
				{ Kind::Enemy, "鬼" },
				{ Kind::StageFlow, "進行" },
			};

			//! 立って使う物・置いてある物の拡大率。箱（一辺100cmを60にしている）と同じ0.6。
			constexpr float FurnitureScale = 0.6f;
			//! 床や壁に埋まっている設備（通気口）の拡大率。壁や床の板と同じ0.375。
			constexpr float FixtureScale = 0.375f;
			//! 小物の表（エディタの「足す > 小物」に、この順で出す）。
			constexpr PropDefinition PropDefinitions[] = {
				// 当たり判定を持つ物（物陰になる）
				{ "PropBarrel", "樽", "Prop_Barrel_Large", FurnitureScale, true },
				{ "PropComputer", "端末", "Prop_Computer", FurnitureScale, true },
				{ "PropChest", "収納箱", "Prop_Chest", FurnitureScale, true },
				{ "PropCrateLarge", "大きい箱", "Prop_Crate4", FurnitureScale, true },
				{ "PropPipeHolder", "配管の台", "Prop_PipeHolder", FurnitureScale, true },
				{ "PropItemHolder", "台座", "Prop_ItemHolder", FurnitureScale, true },
				{ "PropFan", "換気扇", "Prop_Fan_Small", FurnitureScale, true },
				// 当たり判定を持たない物（飾り）
				{ "PropCable", "ケーブル", "Prop_Cable_1", FurnitureScale, false },
				{ "PropCableLong", "ケーブル（長い）", "Prop_Cable_3", FurnitureScale, false },
				{ "PropVent", "通気口", "Prop_Vent_Wide", FixtureScale, false },
				{ "PropVentBig", "通気口（大）", "Prop_Vent_Big", FixtureScale, false },
				{ "PropVentSmall", "通気口（小）", "Prop_Vent_Small", FixtureScale, false },
				{ "PropAccessPoint", "壁の端末", "Prop_AccessPoint", FurnitureScale, false },
			};

			//----------------------------------------------------------------------------
			//! 種類の名前から、小物以外の種類の表示名を引く。
			//! @param [in] kind 種類の名前
			//! @return 表の行。小物以外の種類に無ければnullptr
			//----------------------------------------------------------------------------
			const KindLabel* FindKind(std::string_view kind) noexcept
			{
				for (const KindLabel& entry : KindLabels) {
					if (kind == entry.Kind) {
						return &entry;
					}
				}
				return nullptr;
			}
		}

		//----------------------------------------------------------------------------
		//! 小物の表を返す。
		//----------------------------------------------------------------------------
		std::span<const PropDefinition> GetPropDefinitions() noexcept
		{
			return PropDefinitions;
		}

		//----------------------------------------------------------------------------
		//! 種類の名前から小物を引く。
		//----------------------------------------------------------------------------
		const PropDefinition* FindPropDefinition(std::string_view kind) noexcept
		{
			for (const PropDefinition& definition : PropDefinitions) {
				if (kind == definition.Kind) {
					return &definition;
				}
			}
			return nullptr;
		}

		//----------------------------------------------------------------------------
		//! エディタのヒエラルキーに出す、種類の表示名を返す。
		//! @detail 小物以外の種類の表、小物の表の順に引く。
		//----------------------------------------------------------------------------
		const char* GetKindDisplayLabel(std::string_view kind) noexcept
		{
			if (const KindLabel* entry = FindKind(kind)) {
				return entry->Label;
			}
			const PropDefinition* prop = FindPropDefinition(kind);
			return prop ? prop->Label : "その他";
		}

		//----------------------------------------------------------------------------
		//! 組み立て方を知っている種類かを調べる。
		//----------------------------------------------------------------------------
		bool IsKnownKind(std::string_view kind) noexcept
		{
			return FindKind(kind) != nullptr || FindPropDefinition(kind) != nullptr;
		}
	} // namespace Prefab
} // namespace Game
