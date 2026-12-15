//! @file StageCheck.h
//! @brief ステージが遊べる形になっているかを、実際のゲームの中で確かめるStageCheckコンポーネント

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class EnemyController;
		class EnemyVision;
		class HidingSpot;
		class PlayerController;

		//! 企画書「ステージ（初版の値）」のステージが遊べる形になっているかを、実際のゲームの中で確かめる検査。
		//! @detail 起動引数に `--stagecheck` を付けたDebugビルドだけで動く（消音）。
		//! 結果は実行フォルダの `stagecheck_result.txt` とコンソールへ出し、全項目が終わるとゲームを閉じる。
		//!
		//! （1）置いてある床の区画を、開始区画から目標地点の区画まで歩いて行けるか（区画の間に壁が無い所をたどる）。
		//! （2）Enemyの巡回路と隠れ場所の正面に、壁・柱・箱・隠れ場所が掛かっていないか（体の幅でレイを飛ばす）。
		//! （3）開始直後、止まっているPlayerがどのEnemyにも気づかれないか。
		//! （4）Enemyが実際に巡回路を一周でき、途中で壁に阻まれないか。
		//! （5）今のシーンを書き出すと、読み込んだ保存データと同じになるか（保存するたびに値が揺れない）。
		//! （6）経路のメッシュから部屋と出入口を見分け、目標地点の部屋の出入口を1つと見分けるか。
		//! （7）経路のメッシュから物陰の候補を作り、半分以上の部屋に物陰があるか。
		//!
		//! Player・Enemy・隠れ場所は別GameObjectの非所有参照。Sceneはこれを最初に破棄する。
		class StageCheck final : public Engine::Component::Component {
		public:
			//! 検査する1体のEnemyへの参照。
			struct EnemyRefs {
				std::string Label;								//!< 結果に出す名前（EnemyのGameObjectの名前）
				EnemyController* Controller = nullptr;			//!< Enemyの動き。別GameObjectの非所有参照
				EnemyVision* Vision = nullptr;					//!< Enemyの視界。別GameObjectの非所有参照
				std::vector<Engine::Vector3> Waypoints;		//!< 巡回路の地点
			};

			//! 検査に使う、ステージの中身への参照。
			struct Targets {
				std::vector<Engine::Vector3> FloorCenters;	//!< 床1枚ずつの位置。XとZを区画の中心として使う。
				float CellSize = 0.0f;						//!< 区画の幅。隣の区画はこの距離だけ離れている。
				std::string WallKind;						//!< 区画を隔てる壁の、GameObjectの種類。
				Engine::Vector3 GoalCenter = Engine::Vector3::Zero;	//!< 目標地点の中心。
				//! 今のシーンを書き出した内容が、読み込んだ保存データと同じかを確かめる。違いはdetailへ書く。
				std::function<bool(std::string& detail)> CheckSavedScene;
				Engine::Component::Transform* Player = nullptr;		//!< Playerの位置。別GameObjectの非所有参照
				PlayerController* PlayerControl = nullptr;				//!< Playerの操作。検査の間は止まった入力を与える
				std::vector<EnemyRefs> Enemies;						//!< 検査するEnemy
				std::vector<const HidingSpot*> HidingSpots;			//!< 正面の空きを調べる隠れ場所
			};

			//  起動引数に `--stagecheck` が付いているかを返す。
			//! @retval true  付いている（ステージの検査を置く）
			//! @retval false 付いていない
			static bool IsRequested() noexcept;

			//  検査に使うステージの中身への参照を受け取って作る。
			//! @param [in] targets 検査に使う参照。Init で床・Player・Enemyが揃っているかを確かめる
			explicit StageCheck(Targets targets) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

		private:
			//! 検査の進み具合。
			enum class Step {
				Geometry,		//!< 巡回路と隠れ場所の正面の空きを、レイで調べる（衝突の境界が揃った最初のフレーム）。
				StartSafety,	//!< 開始直後に気づかれないかを見る。
				PatrolLap,		//!< Enemyに巡回路を一周させる。
				Done,			//!< 全項目が終わった。
			};

			//  開始区画から目標地点の区画まで歩いて行けるか、閉じ込められた区画が無いかを調べる。
			void CheckReachability();
			//  今のシーンを書き出すと、読み込んだ保存データと同じになるかを調べる。
			void CheckSavedScene();
			//  Enemyの巡回路と隠れ場所の正面に、物が掛かっていないかをレイで調べる。
			void CheckGeometry();
			//  経路のメッシュから見分けた部屋と出入口を確かめ、マス目の図をファイルへ書く。
			void CheckRegions();
			//  経路のメッシュから作った物陰の候補点を確かめ、部屋ごとの数を書く。
			void CheckCoverPoints();
			//  開始直後の数秒、止まっているPlayerがどのEnemyにも気づかれないかを見る。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdateStartSafety(float deltaTime);
			//  Enemyに巡回だけをさせ始める。
			void BeginPatrolLap();
			//  Enemyが巡回路を一周するのを待ち、結果を出す。
			//! @param [in] deltaTime 前のフレームからの秒数
			void UpdatePatrolLap(float deltaTime);
			//  1項目の結果を記録し、ログへ出す。
			//! @param [in] passed 合格したか
			//! @param [in] name   項目の名前
			//! @param [in] detail 結果の詳しい中身
			void Report(bool passed, const std::string& name, const std::string& detail);
			//  結果をファイルへ書き、ゲームを閉じる。
			void FinishAll();

			Targets m_targets;								//!< 検査に使う参照
			Step m_step = Step::Geometry;					//!< 今の検査の段階
			float m_stepTime = 0.0f;						//!< 今の段階に入ってからの秒数
			float m_maximumVisibility = 0.0f;				//!< 開始直後に見たEnemyの視認係数の最大
			std::vector<std::uint32_t> m_startArrived;		//!< 巡回を始めた時の、Enemyごとの巡回の地点に着いた回数
			std::vector<std::uint32_t> m_startBlocked;		//!< 巡回を始めた時の、Enemyごとの巡回で阻まれた回数
			std::vector<std::string> m_results;				//!< 各項目の結果の行
			int m_failedCount = 0;							//!< 不合格の項目の数
		};
	} // namespace Component
} // namespace Game
