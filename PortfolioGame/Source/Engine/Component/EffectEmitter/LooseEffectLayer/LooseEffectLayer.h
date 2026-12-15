//! @file LooseEffectLayer.h
//! @brief 持ち主の居ない粒子を半透明の段で描くLooseEffectLayerコンポーネント

#pragma once

#include "../../Component.h"

namespace Engine {
	namespace Component {
		//! 持ち主の居ない粒子（EffectManager::SpawnBurst・SpawnStreakで出した火花や弾の筋）を、半透明の段で描くだけの物。
		//! @detail Sceneが1つ置く。名前と種類を付けないので、保存もヒエラルキーへの表示もしない。
		class LooseEffectLayer final : public Component {
		public:
			void Draw() override;
			//! 半透明の段で描く。
			//! @return RenderPass::Transparent
			RenderPass GetRenderPass() const noexcept override { return RenderPass::Transparent; }
			//! 型名「LooseEffectLayer」を返す。
			//! @return "LooseEffectLayer"
			const char* GetTypeName() const noexcept override { return "LooseEffectLayer"; }
		};
	} // namespace Component
} // namespace Engine
