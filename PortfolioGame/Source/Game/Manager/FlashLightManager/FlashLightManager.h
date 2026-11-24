#pragma once

#include <vector>

#include "../../../Engine/Renderer/Renderer.h"
#include "../../../Engine/Utility/CommonTypes.h"
#include "../../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Manager {
		// 一瞬だけ光る明かり（銃口の閃光など）の置き場所。点光源で、影は落とさない。
		// 出した明かりは決めた秒数で明るさを素早く落として消える。描く前に、場所ごとの明かり（LocalLight）より先に
		// Rendererへ渡す（明かりの上限で切られない）。反射のプローブを撮る時は渡さない（一瞬の光を写し込まない）。
		class FlashLightManager : public Engine::NonCopyable {
		public:
			static FlashLightManager& Instance()
			{
				static FlashLightManager instance;
				return instance;
			}

			// 明かりを出す。色はsRGB（0〜1）、明るさはリニアの倍率、届く距離はワールドの単位。
			void Add(const Engine::Vector3& position, const Engine::Vector3& color, float intensity, float range, float seconds);
			// 時間を進め、切れた明かりを消す（GameScene::Updateの始め）。
			void Update(float deltaTime);
			// Sceneの開始・終了時に、残っている明かりを消す。
			void Clear() noexcept { m_flashes.clear(); }
			// 今の明かりを、Rendererへ渡す形で足す（明るさは、残り時間で落とした値）。
			void AppendLightData(std::vector<Engine::LocalLightData>& outLights) const;
			std::size_t GetCount() const noexcept { return m_flashes.size(); }

		private:
			FlashLightManager() = default;

			struct Flash {
				Engine::Vector3 Position = Engine::Vector3::Zero;
				Engine::Vector3 LinearColor = Engine::Vector3::Zero;	// リニアの色 × 明るさ
				float Range = 0.0f;
				float Seconds = 0.0f;
				float Age = 0.0f;
			};
			std::vector<Flash> m_flashes;
		};
	} // namespace Manager
} // namespace Game
