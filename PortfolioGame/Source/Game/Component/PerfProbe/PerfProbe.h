//! @file PerfProbe.h
//! @brief 決まった操作をしながら性能を計測して書き出すPerfProbeコンポーネント

#pragma once

#include <string>
#include <vector>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Game {
	namespace Component {
		class EnemyVision;
		class PlayerController;

		//! 性能の計測（`--perf`。Debug・Releaseのどちらでも動く）。
		//! @detail 企画書のステージで、決まった操作をしながら1フレームの処理ごとの時間（Engine::FrameProfiler）と、
		//! 衝突・レイ・描画の回数を集計し、実行フォルダの `perf_result.txt` へ書いてゲームを閉じる。
		//! 計測の間は消音で、手で触った入力は読まない。
		//!
		//! 段階: 慣らし2秒 → 止まって10秒 → 円を描いて歩いて10秒。
		//! すべてのLateUpdateの後に動くよう、最後に作るGameObjectへ付ける。
		class PerfProbe final : public Engine::Component::Component {
		public:
			//  起動引数に `--perf` があるかを返す。
			//! @retval true  `--perf` がある
			//! @retval false 無い
			static bool IsRequested() noexcept;

			//  Playerの操作と、全てのEnemyの視界を受け取って作る。
			//! @param [in] playerControl Playerの操作。Sceneが所有し、このComponentより長く生存させる。無いと、Initで計測を止める
			//! @param [in] enemyVisions  全てのEnemyの視界。Sceneが所有し、このComponentより長く生存させる
			PerfProbe(PlayerController* playerControl, std::vector<EnemyVision*> enemyVisions) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

		private:
			//! 計測の段階（この順に進む）。
			enum class Phase {
				Warmup,		//!< 慣らし（読み込み直後の揺れを集計へ入れない）
				Idle,		//!< 止まって計測する
				Walk,		//!< 円を描いて歩きながら計測する
				Done,		//!< 書き出し終えた
			};

			//  記録した段階の集計を、結果の行へ足す。
			//! @param [in] title 段階の見出し（結果の行に「[見出し]」で出す）
			void AppendSummary(const char* title);
			//  カメラの「見かけの速さ」（1コマで動いた量 ÷ その絵が画面に出ていた長さ）を1つ記録する。
			void RecordApparentCameraSpeed();
			//  起動の内訳と、最後まで操作できたかを足して `perf_result.txt` へ書き、ゲームを閉じる。
			void Finish();

			PlayerController* m_playerControl = nullptr;	//!< Playerの操作。所有権は持たない。
			std::vector<EnemyVision*> m_enemyVisions;		//!< 全てのEnemyの視界。所有権は持たない。
			Phase m_phase = Phase::Warmup;					//!< 今の段階
			float m_phaseTime = 0.0f;						//!< 今の段階に入ってからの秒数（ゲーム時間）
			std::vector<std::string> m_lines;				//!< 結果のファイルへ書く行
			//! カメラの見かけの速さの記録（歩く段階）。
			std::vector<double> m_apparentSpeeds;
			//! 1つ前のコマのカメラの位置（直前の2コマのカメラの位置を覚えておく）。
			Engine::Vector3 m_previousViewPosition = Engine::Vector3::Zero;
			//! 2つ前のコマのカメラの位置。
			Engine::Vector3 m_olderViewPosition = Engine::Vector3::Zero;
			int m_viewPositionCount = 0;					//!< これまでに覚えたカメラの位置の数
			double m_refreshRate = 60.0;					//!< 測った時の、画面のリフレッシュレート（Hz）
		};
	} // namespace Component
} // namespace Game
