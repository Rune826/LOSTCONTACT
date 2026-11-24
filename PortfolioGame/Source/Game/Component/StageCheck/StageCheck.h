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

		// 企画書「ステージ（初版の値）」のステージが遊べる形になっているかを、実際のゲームの中で確かめる検査。
		// 起動引数に --stagecheck を付けたDebugビルドだけで動く（消音）。結果は実行フォルダの stagecheck_result.txt と
		// コンソールへ出し、全項目が終わるとゲームを閉じる。
		// 1. 置いてある床の区画を、開始区画から目標地点の区画まで歩いて行けるか（区画の間に壁が無い所をたどる）。
		// 2. 鬼の巡回路と隠れ場所の正面に、壁・柱・箱・隠れ場所が掛かっていないか（体の幅でレイを飛ばす）。
		// 3. 開始直後、止まっている主人公がどの鬼にも気づかれないか。
		// 4. 鬼が実際に巡回路を一周でき、途中で壁に阻まれないか。
		// 5. 今のシーンを書き出すと、読み込んだ保存データと同じになるか（保存するたびに値が揺れない）。
		// 主人公・鬼・隠れ場所は別GameObjectの非所有参照。Sceneはこれを最初に破棄する。
		class StageCheck final : public Engine::Component::Component {
		public:
			struct EnemyRefs {
				std::string Label;
				EnemyController* Controller = nullptr;
				EnemyVision* Vision = nullptr;
				std::vector<Engine::Vector3> Waypoints;
			};

			struct Targets {
				std::vector<Engine::Vector3> FloorCenters;	// 床1枚ずつの位置。XとZを区画の中心として使う。
				float CellSize = 0.0f;						// 区画の幅。隣の区画はこの距離だけ離れている。
				std::string WallKind;						// 区画を隔てる壁の、GameObjectの種類。
				Engine::Vector3 GoalCenter = Engine::Vector3::Zero;	// 目標地点の中心。
				// 今のシーンを書き出した内容が、読み込んだ保存データと同じかを確かめる。違いはdetailへ書く。
				std::function<bool(std::string& detail)> CheckSavedScene;
				Engine::Component::Transform* Player = nullptr;
				PlayerController* PlayerControl = nullptr;
				std::vector<EnemyRefs> Enemies;
				std::vector<const HidingSpot*> HidingSpots;
			};

			// 起動引数に --stagecheck が付いているか。
			static bool IsRequested() noexcept;

			explicit StageCheck(Targets targets) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

		private:
			enum class Step {
				Geometry,		// 巡回路と隠れ場所の正面の空きを、レイで調べる（衝突の境界が揃った最初のフレーム）。
				StartSafety,	// 開始直後に気づかれないかを見る。
				PatrolLap,		// 鬼に巡回路を一周させる。
				Done,
			};

			void CheckReachability();
			void CheckSavedScene();
			void CheckGeometry();
			// 経路のメッシュから見分けた部屋と出入口を確かめ、マス目の図をファイルへ書く。
			void CheckRegions();
			// 経路のメッシュから作った物陰の候補点を確かめ、部屋ごとの数を書く。
			void CheckCoverPoints();
			void UpdateStartSafety(float deltaTime);
			void BeginPatrolLap();
			void UpdatePatrolLap(float deltaTime);
			void Report(bool passed, const std::string& name, const std::string& detail);
			void FinishAll();

			Targets m_targets;
			Step m_step = Step::Geometry;
			float m_stepTime = 0.0f;
			float m_maximumVisibility = 0.0f;
			std::vector<std::uint32_t> m_startArrived;
			std::vector<std::uint32_t> m_startBlocked;
			std::vector<std::string> m_results;
			int m_failedCount = 0;
		};
	} // namespace Component
} // namespace Game
