//! @file EnemyTactics.h
//! @brief 見えていないEnemyが、どこへ・どんな役で向かうかを決める計算EnemyTactics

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
		// 戦闘態勢でPlayerが見えていないEnemyが、どこへ・どんな役で向かうかを決める計算（Enemyの状態は持たない）。
		// 司令塔は作らない。材料は自分の記憶・自分の位置・声で聞いた仲間の宣言だけで、全員が同じ決め方をするので、
		// 譲る側は必ず一方に決まる。同じ入力からは必ず同じ答えを返す（乱数・ポインターの値の並びを使わない）。
		namespace EnemyTactics {
			//! 役。
			//! @detail 数値は声（CalloutManager::Callout::Role）でそのまま送る。
			enum class Role : std::uint8_t {
				Chase = 0,		//!< 推定の中心へまっすぐ向かう
				HoldExit = 1,	//!< Playerより先に着ける出口を押さえ、部屋の方を向いて構えて待つ
				Flank = 2,		//!< 仲間と違う入口・向きから推定の中心へ回り込む
				Search = 3,		//!< 見失った後、推定の範囲の中の探す地点を、仲間と分けて見て回る
				Cover = 4,		//!< 見えているPlayerと、物陰に隠れては身を出して撃ち合う（EnemyCoverが物陰を選ぶ）
				//! 見失った後、確かめる役でない時に、近くの物陰（無ければその場）で最後に知った所へ構えて見張る
				Watch = 5,
			};

			//! 仲間が声で宣言した行き先。
			struct AllyIntent {
				std::uint32_t SpeakerId = 0;							//!< 宣言した仲間の、声で名乗る番号
				Role IntentRole = Role::Chase;							//!< 宣言した役
				Engine::Vector3 Destination = Engine::Vector3::Zero;	//!< 宣言した行き先
				Engine::Vector3 EntryDirection = Engine::Vector3::Zero;	//!< 行き先へ入る時の進む向き（長さ1か0）
				float DecidedTime = 0.0f;								//!< その役を決めた時刻（先に決めた方が優先）
				//! 見失った後に名乗った、最後に知った位置までの道のり。負は名乗っていない。
				float ClaimDistance = -1.0f;
				Engine::Vector3 Subject = Engine::Vector3::Zero;		//!< 宣言した仲間の知っているPlayerの位置
			};

			//! 今の自分の宣言（続けている役。揺れ止めの比べに使う）。
			struct CurrentIntent {
				bool HasValue = false;									//!< 宣言しているか
				Role IntentRole = Role::Chase;							//!< 宣言している役
				Engine::Vector3 Destination = Engine::Vector3::Zero;	//!< 宣言している行き先
				float DecidedTime = 0.0f;								//!< その役を決めた時刻
			};

			//! 役と行き先を決める時の調整値。
			struct Settings {
				bool UseHoldExit = true;				//!< 出口を押さえる役を使うか
				bool UseFlank = true;					//!< 回り込む役を使うか
				float SelfSpeed = 120.0f;				//!< 自分が走る速さ
				float AssumedTargetSpeed = 90.0f;		//!< Playerが動いたと見る速さ
				float ExitMarginSeconds = 0.5f;			//!< 出口へPlayerより何秒先に着ければ押さえに行くか
				float HoldOffset = 45.0f;				//!< 出口の線から、部屋の外側へ下がって待つ距離
				//! 押さえている出口は、推定がこれより古くなるまで押さえ続ける（Playerより先に着けたかは問わない）。
				float HoldMaxAge = 8.0f;
				//! 仲間の入る向きと、これより大きく違う（内積がこれ以下の）向きから回り込む（cos 90°）。
				float FlankMinAngleCos = 0.0f;
				float FlankMaxAge = 6.0f;				//!< 推定がこれより古ければ回り込まない（どこから入っても同じ）
				//! 開けた所で回り込む点を、推定の中心からこれだけ離す（推定の半径の方が大きければそちら）。
				float FlankRadius = 150.0f;
				float ClaimRadius = 80.0f;				//!< 仲間の宣言した行き先とこれより近い所は、仲間の受け持ちとみなす
				float SearchMaxDistance = 4000.0f;		//!< 距離を求める打ち切り
				//! 探す地点を選ぶ範囲（推定の中心からの道のり）。推定の半径の方が大きければそちら。
				float SearchMinRadius = 150.0f;
				//! 回り込む点を比べる時、先に決めた仲間の道筋の帯に掛かる長方形の長さに掛ける倍率。
				//! @detail 道筋の帯は、推定の中心から仲間の側へ、AllyRouteNear〜AllyRouteFarの区間の、幅AllyRouteWidthの帯。
				//! 同じ通路を通って、最後だけ違う向きから入る点を選ばないため。
				float AllyRouteScale = 3.0f;
				float AllyRouteNear = 75.0f;			//!< 仲間の道筋の帯の、推定の中心に近い側の端までの距離
				float AllyRouteFar = 400.0f;			//!< 仲間の道筋の帯の、推定の中心から遠い側の端までの距離
				float AllyRouteWidth = 60.0f;			//!< 仲間の道筋の帯の幅（線分からの距離）
			};

			//! 役と行き先を決める時の材料。
			struct Input {
				std::uint32_t SelfId = 0;								//!< 自分の、声で名乗る番号
				Engine::Vector3 SelfPosition = Engine::Vector3::Zero;	//!< 自分の位置
				Engine::Vector3 TargetCenter = Engine::Vector3::Zero;	//!< 推定の中心
				float TargetRadius = 0.0f;								//!< 推定の半径
				float TargetAge = 0.0f;									//!< 知ってからの秒数
				float Now = 0.0f;										//!< 今の時刻
				CurrentIntent Current;									//!< 今の自分の宣言
				std::vector<AllyIntent> Allies;							//!< 聞いた仲間の宣言
			};

			//! 決めた役と行き先。
			struct Decision {
				Role DecidedRole = Role::Chase;							//!< 決めた役
				Engine::Vector3 Destination = Engine::Vector3::Zero;	//!< 行き先
				Engine::Vector3 FacePoint = Engine::Vector3::Zero;		//!< 着いた後に向く所（出口なら部屋の中）
				Engine::Vector3 EntryDirection = Engine::Vector3::Zero;	//!< 行き先へ入る時の進む向き（長さ1か0）
				int Doorway = -1;										//!< 押さえる・通る出入口の番号（無ければ-1）
			};

			//! 見失った後に探す地点を選ぶ時の材料。
			struct SearchInput {
				std::uint32_t SelfId = 0;								//!< 自分の、声で名乗る番号
				Engine::Vector3 SelfPosition = Engine::Vector3::Zero;	//!< 自分の位置
				Engine::Vector3 TargetCenter = Engine::Vector3::Zero;	//!< 推定の中心
				float TargetRadius = 0.0f;								//!< 推定の半径
				float Now = 0.0f;										//!< 今の時刻
				CurrentIntent Current;									//!< 今の自分の宣言
				std::vector<AllyIntent> Allies;							//!< 聞いた仲間の宣言
				std::vector<Engine::Vector3> Visited;					//!< 自分がもう見た所
			};

			//  見失った後に探す地点を、部屋ごとの探す地点から1つ選ぶ。
			//! @param [in]  input    材料
			//! @param [in]  settings 調整値
			//! @param [in]  mesh     ナビゲーションメッシュ。無ければ選ばない
			//! @param [in]  regions  部屋と出入口。無ければ選ばない
			//! @param [out] outPoint 選んだ地点（選べた時だけ書く）
			//! @retval true  選べた
			//! @retval false 選べる地点が無かった
			bool ChooseSearchPoint(const SearchInput& input, const Settings& settings,
				const Engine::Navigation::NavMesh* mesh, const Engine::Navigation::NavMeshRegions* regions, Engine::Vector3& outPoint);

			//  役と行き先を決める。
			//! @param [in] input    材料
			//! @param [in] settings 調整値
			//! @param [in] mesh     ナビゲーションメッシュ。無い・空の時は、推定の中心へ向かう（Chase）
			//! @param [in] regions  部屋と出入口。無い時は、出口を押さえる役を選ばない
			//! @return 決めた役と行き先
			Decision Decide(const Input& input, const Settings& settings,
				const Engine::Navigation::NavMesh* mesh, const Engine::Navigation::NavMeshRegions* regions);

			//  見失った後に、自分が最後に知った所を確かめる役か（名乗りがいちばん小さいか）を調べる。
			//! @param [in] selfId         自分の、声で名乗る番号
			//! @param [in] selfDistance   自分が名乗った、最後に知った位置までの道のり。負なら名乗っていない
			//! @param [in] selfCenter     自分の知っているPlayerの位置
			//! @param [in] allies         聞いた仲間の宣言（並びは問わない。自分の番号の物は比べない）
			//! @param [in] sameSpotRadius 仲間の知っている位置が、これより近ければ同じ所とみなす
			//! @retval true  自分が確かめる役
			//! @retval false 自分より小さく名乗った仲間がいる（自分が名乗っていない時も）
			bool IsNearestClaimant(std::uint32_t selfId, float selfDistance, const Engine::Vector3& selfCenter,
				const std::vector<AllyIntent>& allies, float sameSpotRadius) noexcept;

			//  役の名前を返す（ギズモ・インスペクター用）。
			//! @param [in] role 役
			//! @return 役の名前（「追う」など）
			const char* GetRoleName(Role role) noexcept;
		}
	} // namespace Component
} // namespace Game
