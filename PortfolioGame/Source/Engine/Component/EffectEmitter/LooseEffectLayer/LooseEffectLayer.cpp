//! @file LooseEffectLayer.cpp
//! @brief LooseEffectLayerコンポーネントの実装

#include "LooseEffectLayer.h"

#include "../../../Manager/EffectManager/EffectManager.h"

namespace Engine {
	namespace Component {
		//----------------------------------------------------------------------------
		//! 持ち主の居ない粒子を、EffectManagerに描かせる。
		//----------------------------------------------------------------------------
		void LooseEffectLayer::Draw()
		{
			Manager::EffectManager::Instance().DrawLoose();
		}
	} // namespace Component
} // namespace Engine
