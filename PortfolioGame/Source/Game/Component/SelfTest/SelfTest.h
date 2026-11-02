#pragma once

#include <cstddef>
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
		class PlayerController;
		class StageFlow;

		// 実際のゲームの中で、鬼の気づき・主人公の速さ・追跡からの逃走・捕獲を決まった配置で測り、
		// 企画書の初版値どおりかを確かめる自己検証。起動引数に --selftest を付けたDebugビルドだけで動く。
		// 結果は実行フォルダの selftest_result.txt とコンソールへ出し、全項目が終わるとゲームを閉じる。
		// 主人公・鬼・ステージ進行・低い物陰は別GameObjectの非所有参照。Sceneはこれを最初に破棄する。
		class SelfTest final : public Engine::Component::Component {
		public:
			struct EnemyRefs {
				EnemyController* Controller = nullptr;
				EnemyVision* Vision = nullptr;
				Engine::Component::Transform* Body = nullptr;
			};

			struct Targets {
				Engine::Component::Transform* Player = nullptr;
				PlayerController* PlayerControl = nullptr;
				std::vector<EnemyRefs> Enemies;	// [0]=鬼A（検証中は端へ退かす）、[1]=鬼B（検証に使う）
				StageFlow* Stage = nullptr;
				Engine::Component::Transform* LowCover = nullptr;	// 低い物陰。使わない間は床の下へ退かす
			};

			// 起動引数に --selftest が付いているか。
			static bool IsRequested() noexcept;

			explicit SelfTest(Targets targets) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

		private:
			enum class CaseKind {
				Fill,			// 気づきゲージが満タンになるまでの秒数を測る。
				NoFill,			// 一定時間、気づきゲージが溜まらないことを確かめる。
				Speed,			// 主人公の移動の速さを測る。
				ChaseEscape,	// 追跡されてから走ると、鬼との距離が開くことを確かめる。
				Capture,		// 追跡中に立ち止まると捕まることを確かめる。
			};

			struct Case {
				std::string Name;
				CaseKind Kind = CaseKind::Fill;
				std::function<void()> Setup;
				float Expected = 0.0f;	// Speedの期待値（units/s）。Fillは配置から計算する。
				float Tolerance = 0.0f;
			};

			void BuildCases();
			void StartCase();
			void UpdateCase(float deltaTime);
			void FinishCase(bool passed, const std::string& detail);
			void FinishAll();

			// 配置の補助。yawは+Zを0とした向き（ラジアン）。
			void PlaceEnemy(std::size_t index, const Engine::Vector3& position, float yaw, bool halted);
			void ParkEnemies();
			void PlacePlayer(const Engine::Vector3& position, bool crouching);
			void PlaceLowCover(const Engine::Vector3& position);
			void HideLowCover();
			void ResetAllAwareness();
			float GetEnemyDistance(std::size_t index) const noexcept;
			// 企画書「鬼の視界（初版の値）」「走る・しゃがむ（初版の値）」から、満タンまでの秒数を求める。
			float ExpectedFillSeconds(float distance) const noexcept;

			Targets m_targets;
			std::vector<Case> m_cases;
			std::vector<std::string> m_results;
			std::size_t m_caseIndex = 0;
			bool m_isCaseStarted = false;
			bool m_isFinished = false;
			float m_caseTime = 0.0f;
			int m_phase = 0;
			float m_phaseTime = 0.0f;
			float m_recordedDistance = 0.0f;
			Engine::Vector3 m_startPosition = Engine::Vector3::Zero;
			int m_failedCount = 0;
		};
	} // namespace Component
} // namespace Game
