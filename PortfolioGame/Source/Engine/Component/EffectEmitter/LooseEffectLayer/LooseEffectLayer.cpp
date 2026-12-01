#include "LooseEffectLayer.h"

#include "../../../Manager/EffectManager/EffectManager.h"

namespace Engine {
	namespace Component {
		void LooseEffectLayer::Draw()
		{
			Manager::EffectManager::Instance().DrawLoose();
		}
	} // namespace Component
} // namespace Engine
