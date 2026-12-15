//! @file FlashLightManager.h
//! @brief 一瞬だけ光る明かり（銃口の閃光など）を持つFlashLightManager

#pragma once

#include <vector>

#include "../../../Engine/Renderer/Renderer.h"
#include "../../../Engine/Utility/CommonTypes.h"
#include "../../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Manager {
		//! 一瞬だけ光る明かり（銃口の閃光など）の置き場所。点光源で、影は落とさない。
		//! @detail 出した明かりは決めた秒数で明るさを素早く落として消える。
		//! 描く前に、場所ごとの明かり（LocalLight）より先にRendererへ渡す（明かりの上限で切られない）。
		//! 反射のプローブを撮る時は渡さない（一瞬の光を写し込まない）。
		class FlashLightManager : public Engine::NonCopyable {
		public:
			//! FlashLightManagerのインスタンスを取得する静的メソッド。
			//! @return ただ1つのFlashLightManager
			static FlashLightManager& Instance()
			{
				static FlashLightManager instance;
				return instance;
			}

			//  明かりを出す。
			//! @param [in] position  明かりの位置（ワールド）
			//! @param [in] color     色（sRGB。0〜1に収める）
			//! @param [in] intensity 明るさ（リニアの倍率）。0以下か有限でなければ何もしない
			//! @param [in] range     届く距離（ワールドの単位）。0以下か有限でなければ何もしない
			//! @param [in] seconds   消えるまでの秒数。0以下か有限でなければ何もしない
			void Add(const Engine::Vector3& position, const Engine::Vector3& color, float intensity, float range, float seconds);
			//  時間を進め、切れた明かりを消す（GameScene::Updateの始め）。
			//! @param [in] deltaTime 進める秒数。0以下か有限でなければ何もしない
			void Update(float deltaTime);
			//! Sceneの開始・終了時に、残っている明かりを消す。
			void Clear() noexcept { m_flashes.clear(); }
			//  今の明かりを、Rendererへ渡す形で足す（明るさは、残り時間で落とした値）。
			//! @param [in,out] outLights 明かりを後ろへ足す一覧。今ある中身は残す
			void AppendLightData(std::vector<Engine::LocalLightData>& outLights) const;
			//! 今ある明かりの数を返す。
			//! @return 今ある明かりの数
			std::size_t GetCount() const noexcept { return m_flashes.size(); }

		private:
			//! Instance()からのみ生成できるよう、コンストラクタを非公開にする。
			FlashLightManager() = default;

			//! 出した明かり1つ。
			struct Flash {
				Engine::Vector3 Position = Engine::Vector3::Zero;		//!< 位置（ワールド）
				Engine::Vector3 LinearColor = Engine::Vector3::Zero;	//!< リニアの色 × 明るさ
				float Range = 0.0f;										//!< 届く距離（ワールドの単位）
				float Seconds = 0.0f;									//!< 消えるまでの秒数
				float Age = 0.0f;										//!< 出してからの秒数
			};
			std::vector<Flash> m_flashes;	//!< 今ある明かり（出した順）
		};
	} // namespace Manager
} // namespace Game
