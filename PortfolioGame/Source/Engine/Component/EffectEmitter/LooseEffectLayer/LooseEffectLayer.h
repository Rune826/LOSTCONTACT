#pragma once

#include "../../Component.h"

namespace Engine {
	namespace Component {
		// 持ち主の居ない粒子（EffectManager::SpawnBurst・SpawnStreakで出した火花や弾の筋）を、半透明の段で描くだけの物。
		// Sceneが1つ置く。名前と種類を付けないので、保存もヒエラルキーへの表示もしない。
		class LooseEffectLayer final : public Component {
		public:
			void Draw() override;
			RenderPass GetRenderPass() const noexcept override { return RenderPass::Transparent; }
			const char* GetTypeName() const noexcept override { return "LooseEffectLayer"; }
		};
	} // namespace Component
} // namespace Engine
