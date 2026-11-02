#pragma once

#include <vector>

#include "../../../Engine/Utility/CommonTypes.h"
#include "../../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Manager {
		// ゲーム内の物音（足音など）を、聞こえる鬼へ渡すための受け渡し場所。実際の音は鳴らさない。
		// 物音は発生位置と届く半径だけを持ち、半径内にいる鬼が聞こえたことにする（初版は壁で遮らない）。
		// 1フレームに出た物音は、そのフレームと次のフレームの間だけ聞こえる。
		// LateUpdateで出した物音も、次フレームのUpdateで鬼が聞けるようにするため。
		class NoiseManager : public Engine::NonCopyable {
		public:
			struct Noise {
				Engine::Vector3 Position = Engine::Vector3::Zero;
				float Radius = 0.0f;
			};

			static NoiseManager& Instance() {
				static NoiseManager instance;
				return instance;
			}

			// フレームの最初に呼ぶ。前のフレームの物音を「1つ前」へ移し、それより古い物音を捨てる。
			void BeginFrame();
			// Sceneの開始・終了時に、残っている物音をすべて捨てる。
			void Clear() noexcept;

			// 物音を出す。半径が0以下なら何もしない。
			void Emit(const Engine::Vector3& position, float radius);

			// listenerへ届く物音のうち、いちばん近いものの発生位置を返す。届く物音がなければfalse。
			// 距離は水平方向で測る。
			bool FindNearestAudible(const Engine::Vector3& listener, Engine::Vector3& outPosition) const;

			// デバッグ表示用。現在のフレームに出た物音。
			const std::vector<Noise>& GetCurrentNoises() const noexcept { return m_current; }

		private:
			NoiseManager() = default;

			std::vector<Noise> m_current;	// このフレームに出た物音。
			std::vector<Noise> m_previous;	// 1つ前のフレームに出た物音。
		};
	} // namespace Manager
} // namespace Game
