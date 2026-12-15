//! @file NoiseManager.h
//! @brief ゲーム内の物音（足音など）を、聞こえるEnemyへ渡すNoiseManager

#pragma once

#include <vector>

#include "../../../Engine/Utility/CommonTypes.h"
#include "../../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Manager {
		//! ゲーム内の物音（足音など）を、聞こえるEnemyへ渡すための受け渡し場所。実際の音は鳴らさない。
		//! @detail 物音は発生位置と届く半径だけを持ち、半径内にいるEnemyが聞こえたことにする（初版は壁で遮らない）。
		//! 1フレームに出た物音は、そのフレームと次のフレームの間だけ聞こえる。
		//! LateUpdateで出した物音も、次フレームのUpdateでEnemyが聞けるようにするため。
		class NoiseManager : public Engine::NonCopyable {
		public:
			//! 1つの物音。
			struct Noise {
				Engine::Vector3 Position = Engine::Vector3::Zero;	//!< 発生位置
				float Radius = 0.0f;								//!< 届く半径（水平）
			};

			//! NoiseManagerのインスタンスを取得する静的メソッド。
			//! @return ただ1つのNoiseManager
			static NoiseManager& Instance() {
				static NoiseManager instance;
				return instance;
			}

			//  フレームの最初に呼ぶ。前のフレームの物音を「1つ前」へ移し、それより古い物音を捨てる。
			void BeginFrame();
			//  Sceneの開始・終了時に、残っている物音をすべて捨てる。
			void Clear() noexcept;

			//  物音を出す。
			//! @param [in] position 発生位置。有限でなければ何もしない
			//! @param [in] radius   届く半径。0以下か有限でなければ何もしない
			void Emit(const Engine::Vector3& position, float radius);

			//  listenerへ届く物音のうち、いちばん近いものの発生位置を返す。
			//! @param [in]  listener    聞く側の位置
			//! @param [out] outPosition いちばん近い物音の発生位置。届く物音がなければ書き換えない
			//! @retval true  届く物音があった
			//! @retval false 届く物音がない
			bool FindNearestAudible(const Engine::Vector3& listener, Engine::Vector3& outPosition) const;

			//! 現在のフレームに出た物音を返す（デバッグ表示用）。
			//! @return このフレームに出た物音
			const std::vector<Noise>& GetCurrentNoises() const noexcept { return m_current; }

		private:
			//! Instance()からのみ生成できるよう、コンストラクタを非公開にする。
			NoiseManager() = default;

			std::vector<Noise> m_current;	//!< このフレームに出た物音。
			std::vector<Noise> m_previous;	//!< 1つ前のフレームに出た物音。
		};
	} // namespace Manager
} // namespace Game
