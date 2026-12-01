#pragma once

#include <cstdint>
#include <vector>

#include "../../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Navigation {
		class NavMesh;
		class NavMeshRegions;
	}
}

namespace Game {
	namespace Component {
		// 戦闘態勢で主人公が見えていない警備兵が、どこへ・どんな役で向かうかを決める計算（警備兵の状態は持たない）。
		// 司令塔は作らない。材料は自分の記憶・自分の位置・声で聞いた仲間の宣言だけで、全員が同じ決め方をするので、
		// 譲る側は必ず一方に決まる。同じ入力からは必ず同じ答えを返す（乱数・ポインターの値の並びを使わない）。
		namespace EnemyTactics {
			// 役。数値は声（CalloutManager::Callout::Role）でそのまま送る。
			enum class Role : std::uint8_t {
				Chase = 0,		// 推定の中心へまっすぐ向かう
				HoldExit = 1,	// 主人公より先に着ける出口を押さえ、部屋の方を向いて構えて待つ
				Flank = 2,		// 仲間と違う入口・向きから推定の中心へ回り込む
				Search = 3,		// 見失った後、推定の範囲の中の探す地点を、仲間と分けて見て回る
				Cover = 4,		// 見えている主人公と、物陰に隠れては身を出して撃ち合う（EnemyCoverが物陰を選ぶ）
			};

			// 仲間が声で宣言した行き先。
			struct AllyIntent {
				std::uint32_t SpeakerId = 0;
				Role IntentRole = Role::Chase;
				Engine::Vector3 Destination = Engine::Vector3::Zero;
				Engine::Vector3 EntryDirection = Engine::Vector3::Zero;	// 行き先へ入る時の進む向き（長さ1か0）
				float DecidedTime = 0.0f;
			};

			// 今の自分の宣言（続けている役。揺れ止めの比べに使う）。
			struct CurrentIntent {
				bool HasValue = false;
				Role IntentRole = Role::Chase;
				Engine::Vector3 Destination = Engine::Vector3::Zero;
				float DecidedTime = 0.0f;
			};

			struct Settings {
				bool UseHoldExit = true;
				bool UseFlank = true;
				float SelfSpeed = 120.0f;				// 自分が走る速さ
				float AssumedTargetSpeed = 90.0f;		// 主人公が動いたと見る速さ
				float ExitMarginSeconds = 0.5f;			// 出口へ主人公より何秒先に着ければ押さえに行くか
				float HoldOffset = 45.0f;				// 出口の線から、部屋の外側へ下がって待つ距離
				float HoldMaxAge = 8.0f;				// 押さえている出口は、推定がこれより古くなるまで押さえ続ける（主人公より先に着けたかは問わない）
				float FlankMinAngleCos = 0.0f;			// 仲間の入る向きと、これより大きく違う（内積がこれ以下の）向きから回り込む（cos 90°）
				float FlankMaxAge = 6.0f;				// 推定がこれより古ければ回り込まない（どこから入っても同じ）
				float FlankRadius = 150.0f;				// 開けた所で回り込む点を、推定の中心からこれだけ離す（推定の半径の方が大きければそちら）
				float ClaimRadius = 80.0f;				// 仲間の宣言した行き先とこれより近い所は、仲間の受け持ちとみなす
				float SearchMaxDistance = 4000.0f;		// 距離を求める打ち切り
				float SearchMinRadius = 150.0f;			// 探す地点を選ぶ範囲（推定の中心からの道のり）。推定の半径の方が大きければそちら
				// 回り込む点を比べる時、先に決めた仲間が推定の中心へ入ってくる道筋（中心から仲間の側へ、Near〜Farの区間の
				// 幅Widthの帯）に掛かる長方形の長さに掛ける倍率。同じ通路を通って、最後だけ違う向きから入る点を選ばないため。
				float AllyRouteScale = 3.0f;
				float AllyRouteNear = 75.0f;
				float AllyRouteFar = 400.0f;
				float AllyRouteWidth = 60.0f;
			};

			struct Input {
				std::uint32_t SelfId = 0;
				Engine::Vector3 SelfPosition = Engine::Vector3::Zero;
				Engine::Vector3 TargetCenter = Engine::Vector3::Zero;	// 推定の中心
				float TargetRadius = 0.0f;								// 推定の半径
				float TargetAge = 0.0f;									// 知ってからの秒数
				float Now = 0.0f;
				CurrentIntent Current;
				std::vector<AllyIntent> Allies;
			};

			struct Decision {
				Role DecidedRole = Role::Chase;
				Engine::Vector3 Destination = Engine::Vector3::Zero;
				Engine::Vector3 FacePoint = Engine::Vector3::Zero;		// 着いた後に向く所（出口なら部屋の中）
				Engine::Vector3 EntryDirection = Engine::Vector3::Zero;
				int Doorway = -1;										// 押さえる・通る出入口の番号（無ければ-1）
			};

			// 見失った後に探す地点を選ぶ時の材料。Visitedは自分がもう見た所。
			struct SearchInput {
				std::uint32_t SelfId = 0;
				Engine::Vector3 SelfPosition = Engine::Vector3::Zero;
				Engine::Vector3 TargetCenter = Engine::Vector3::Zero;
				float TargetRadius = 0.0f;
				float Now = 0.0f;
				CurrentIntent Current;
				std::vector<AllyIntent> Allies;
				std::vector<Engine::Vector3> Visited;
			};

			// 部屋ごとの探す地点のうち、推定の中心から決めた道のり以内で、自分がまだ見ておらず、先に決めた仲間が探すと
			// 宣言していない物から、自分から近く中心にも近い物（道のり＋中心からの道のり が最小。同じなら並びの先）を選ぶ。
			// 無ければfalse。
			bool ChooseSearchPoint(const SearchInput& input, const Settings& settings,
				const Engine::Navigation::NavMesh* mesh, const Engine::Navigation::NavMeshRegions* regions, Engine::Vector3& outPoint);

			// 役と行き先を決める。メッシュ・部屋が無い時は、推定の中心へ向かう（Chase）。
			Decision Decide(const Input& input, const Settings& settings,
				const Engine::Navigation::NavMesh* mesh, const Engine::Navigation::NavMeshRegions* regions);

			// 役の名前（ギズモ・インスペクター用）。
			const char* GetRoleName(Role role) noexcept;
		}
	} // namespace Component
} // namespace Game
