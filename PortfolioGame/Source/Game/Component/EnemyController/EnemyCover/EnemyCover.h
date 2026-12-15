//! @file EnemyCover.h
//! @brief 見えているPlayerと撃ち合うEnemyが、どの物陰へ移るかを決める計算EnemyCover

#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "../../../../Engine/Navigation/NavMeshCoverPoints/NavMeshCoverPoints.h"
#include "../../../../Engine/Utility/CommonTypes.h"
#include "../EnemyTactics/EnemyTactics.h"

namespace Engine {
	namespace Navigation {
		class NavMesh;
	}
}

namespace Game {
	namespace Component {
		// 見えているPlayerと撃ち合うEnemyが、どの物陰へ移るかを決める計算（Enemyの状態は持たない）。
		// 物陰の候補点（NavMeshCoverPoints）を、光線を使わない条件（道のり・距離・守る向き・仲間の受け持ちと射線）で絞り、
		// 点数の良い順に、決めた数だけ光線で「隠れられるか・身を出せば撃てるか」を確かめる。
		// 光線の確かめは関数で受け取る（ゲームでは当たり判定、自己検証では決まった形の計算）。同じ入力からは同じ答えを返す。
		namespace EnemyCover {
			//! fromからtoへ視線（弾）が通るかを返す関数。
			using LineCheck = std::function<bool(const Engine::Vector3& from, const Engine::Vector3& to)>;

			//! 物陰を選ぶ時の調整値。
			struct Settings {
				float MaxTravel = 350.0f;			//!< 自分から物陰までの道のりの上限
				float MinRange = 120.0f;			//!< Playerとの距離がこれより近い物陰は使わない（近過ぎる）
				float MaxRange = 420.0f;			//!< Playerとの距離がこれより遠い物陰は使わない（撃てない）
				float PreferredRange = 280.0f;		//!< 好む距離
				//! 守る向きの逆と、Playerへの向きの内積がこれ以上（障害物がPlayerとの間にある）の物陰だけを使う。
				float FacingCos = 0.3f;
				float ClaimRadius = 80.0f;			//!< 仲間の宣言した物陰とこれより近い所は、仲間の受け持ちとみなす
				float AllyLineClearance = 50.0f;	//!< 仲間の射線・自分の射線と、仲間の体がこれより近ければ使わない
				//! Playerから見て仲間の物陰とこれより近い向き（内積が大きい。30度）は、散らすために減点する。
				float SpreadAngleCos = 0.866f;
				float SpreadPenalty = 120.0f;		//!< 散らすための減点（点数は小さいほど良いので、点数に足す）
				int MaxRayChecks = 8;				//!< 光線で確かめる候補の数の上限
				float SearchMaxDistance = 4000.0f;	//!< 距離を求める打ち切り（今のChooseは使わず、MaxTravelで打ち切る）

				//--------------------------------------------------------------
				//! @name 高さ（足元から）
				//! @detail 隠れた姿勢の頭・胴（低い物陰はしゃがみ、高い物陰は立ち）、身を出した目、Playerの目と胴。
				//--------------------------------------------------------------
				//!@{

				float LowHideHead = 50.0f;		//!< 低い物陰でしゃがんだ頭
				float LowHideChest = 28.0f;		//!< 低い物陰でしゃがんだ胴
				float HighHideHead = 80.0f;		//!< 高い物陰で立った頭
				float HighHideChest = 45.0f;	//!< 高い物陰で立った胴
				float ExposeEye = 80.0f;		//!< 身を出した目
				float TargetEye = 80.0f;		//!< Playerの目
				float TargetChest = 45.0f;		//!< Playerの胴

				//!@}
			};

			//! 物陰を選ぶ時の材料。
			struct Input {
				std::uint32_t SelfId = 0;									//!< 自分の、声で名乗る番号
				Engine::Vector3 SelfPosition = Engine::Vector3::Zero;		//!< 自分の位置
				Engine::Vector3 TargetPosition = Engine::Vector3::Zero;		//!< Playerの足元（見えていれば今の位置）
				float Now = 0.0f;											//!< 今の時刻
				EnemyTactics::CurrentIntent Current;						//!< 今の自分の物陰（揺れ止め。後から来た仲間に譲らない）
				std::vector<EnemyTactics::AllyIntent> Allies;				//!< 聞いた仲間の宣言
				std::vector<Engine::Vector3> AllyPositions;					//!< 見えている・知っている仲間の今の位置
				std::vector<int> Excluded;									//!< 選ばない候補点の番号（役に立たなくなった今の物陰など）
			};

			//! 選んだ物陰。
			struct Choice {
				bool Found = false;										//!< 選べたか
				int Point = -1;											//!< 候補点の番号
				Engine::Vector3 Position = Engine::Vector3::Zero;		//!< 隠れる所
				Engine::Vector3 ExposePosition = Engine::Vector3::Zero;	//!< 身を出す所（低い物陰は同じ所で立つ）
				//! 物陰の種類（低い・高い）。
				Engine::Navigation::NavMeshCoverPoints::Kind CoverKind = Engine::Navigation::NavMeshCoverPoints::Kind::Low;
				float Score = 0.0f;										//!< 点数（小さいほど良い）
				int RayChecks = 0;										//!< 光線で確かめた候補の数（調査用）
			};

			//  物陰を選ぶ。
			//! @param [in] input       材料
			//! @param [in] settings    調整値
			//! @param [in] mesh        ナビゲーションメッシュ。無い・空なら選ばない
			//! @param [in] cover       物陰の候補点。無い・空なら選ばない
			//! @param [in] isLineClear 視線（弾）が通るかを返す関数。空なら選ばない
			//! @return 選んだ物陰。選べなければFoundがfalse
			Choice Choose(const Input& input, const Settings& settings, const Engine::Navigation::NavMesh* mesh,
				const Engine::Navigation::NavMeshCoverPoints* cover, const LineCheck& isLineClear);

			//  今の物陰が、Playerの今の位置に対してまだ役に立つかを調べる。
			//! @param [in] choice         今の物陰
			//! @param [in] targetPosition Playerの今の足元
			//! @param [in] settings       調整値
			//! @param [in] cover          物陰の候補点
			//! @param [in] isLineClear    視線（弾）が通るかを返す関数
			//! @retval true  隠れられて、身を出せば撃てて、距離が範囲の内側
			//! @retval false もう役に立たない（物陰が無い・番号が範囲外の時も）
			bool IsStillGood(const Choice& choice, const Engine::Vector3& targetPosition, const Settings& settings,
				const Engine::Navigation::NavMeshCoverPoints* cover, const LineCheck& isLineClear);
		}
	} // namespace Component
} // namespace Game
