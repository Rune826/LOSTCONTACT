#include "PrefabKind.h"

namespace Game {
	namespace Prefab {
		namespace {
			struct KindLabel {
				const char* Kind;
				const char* Label;
			};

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
				{ Kind::Enemy, "鬼" },
				{ Kind::StageFlow, "進行" },
			};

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

		const char* GetKindDisplayLabel(std::string_view kind) noexcept
		{
			const KindLabel* entry = FindKind(kind);
			return entry ? entry->Label : "その他";
		}

		bool IsKnownKind(std::string_view kind) noexcept
		{
			return FindKind(kind) != nullptr;
		}
	} // namespace Prefab
} // namespace Game
