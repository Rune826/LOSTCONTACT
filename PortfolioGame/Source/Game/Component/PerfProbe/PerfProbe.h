#pragma once

#include <string>
#include <vector>

#include "../../../Engine/Component/Component.h"

namespace Game {
	namespace Component {
		class EnemyVision;
		class PlayerController;

		// 性能の計測（`--perf`。Debug・Releaseのどちらでも動く）。企画書のステージで、決まった操作をしながら
		// 1フレームの処理ごとの時間（Engine::FrameProfiler）と、衝突・レイ・描画の回数を集計し、
		// 実行フォルダの perf_result.txt へ書いてゲームを閉じる。計測の間は消音で、手で触った入力は読まない。
		// 段階: 慣らし2秒 → 止まって10秒 → 円を描いて歩いて10秒。すべてのLateUpdateの後に動くよう、最後に作るGameObjectへ付ける。
		class PerfProbe final : public Engine::Component::Component {
		public:
			// 起動引数に --perf があるか。
			static bool IsRequested() noexcept;

			// playerControlは主人公の操作、enemyVisionsは全ての鬼の視界。Sceneが所有し、このComponentより長く生存させる。
			PerfProbe(PlayerController* playerControl, std::vector<EnemyVision*> enemyVisions) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

		private:
			enum class Phase {
				Warmup,
				Idle,
				Walk,
				Done,
			};

			// 記録した段階の集計を、結果の行へ足す。
			void AppendSummary(const char* title);
			void Finish();

			PlayerController* m_playerControl = nullptr;	// 所有権は持たない。
			std::vector<EnemyVision*> m_enemyVisions;		// 所有権は持たない。
			Phase m_phase = Phase::Warmup;
			float m_phaseTime = 0.0f;
			std::vector<std::string> m_lines;
		};
	} // namespace Component
} // namespace Game
