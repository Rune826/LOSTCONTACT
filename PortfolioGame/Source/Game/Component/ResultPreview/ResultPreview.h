//! @file ResultPreview.h
//! @brief 結果の画面を確かめるために決着を起こすResultPreviewコンポーネント

#pragma once

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class PlayerHealth;

		//! 結果の画面の確認用（`--resultpreview=down|clear`。Debugビルドだけ置く）。
		//! @detail ゲームのSceneが始まって少し後に、決着を起こす（down：体力を0にして倒れさせる／clear：Playerを目標地点へ動かす）。
		//! 倒れた時の見出し・メニューの出方と、クリア画面への切り替えを、歩いて行かずに目で確かめるための物。
		//! 起こすのは起動してから1回だけ（RETRYでSceneを作り直した後は、普通に遊べる）。
		class ResultPreview final : public Engine::Component::Component {
		public:
			//! 決着の起こし方。
			enum class Mode {
				Down,	//!< 倒れる
				Clear,	//!< 目標地点に触れる
			};

			//  起動引数に `--resultpreview=` があり、まだ決着を起こしていないかを返す。
			//! @retval true  値がdown・clearのどちらかで、起動してからまだ決着を起こしていない
			//! @retval false 起動引数が無い・値がdown・clear以外・もう決着を起こした
			static bool IsRequested() noexcept;
			//  起動引数で頼まれた起こし方を返す。IsRequested() がtrueの時だけ使う。
			//! @return 頼まれた起こし方。読めなければMode::Down
			static Mode GetRequestedMode() noexcept;

			//  起こし方と、Playerの体力・位置・目標地点を受け取って作る。
			//! @param [in] mode         決着の起こし方
			//! @param [in] health       Playerの体力（所有しない）。downの時に使う
			//! @param [in] player       PlayerのTransform（所有しない）。clearの時に動かす
			//! @param [in] goalPosition 目標地点の中心。clearの時に、Playerをこの真上へ置く
			ResultPreview(Mode mode, PlayerHealth* health, Engine::Component::Transform* player,
				const Engine::Vector3& goalPosition) noexcept;

			void Update(float deltaTime) override;

		private:
			Mode m_mode;							//!< 決着の起こし方
			PlayerHealth* m_health;					//!< Playerの体力（所有しない）
			Engine::Component::Transform* m_player;	//!< PlayerのTransform（所有しない）
			Engine::Vector3 m_goalPosition;			//!< 目標地点の中心
			float m_elapsedSeconds = 0.0f;			//!< 始まってからの秒数
			bool m_isTriggered = false;				//!< このComponentで決着を起こしたか
		};
	} // namespace Component
} // namespace Game
