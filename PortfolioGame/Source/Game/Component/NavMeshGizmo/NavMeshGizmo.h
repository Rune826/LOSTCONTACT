#pragma once

#include "../../../Engine/Component/Component.h"

namespace Game {
	namespace Component {
		// 経路探索のメッシュ（NavigationManagerが持つ）を、エディタのギズモとして床の上に描くだけのComponent。
		// ギズモの選択で「経路探索のメッシュ」を入れた時だけ描く。Sceneが名前と種類を付けずに置く（保存もヒエラルキーへの表示もしない）。
		class NavMeshGizmo final : public Engine::Component::Component {
		public:
			void OnDrawGizmos() override;
			const char* GetTypeName() const noexcept override { return "NavMeshGizmo"; }
		};
	} // namespace Component
} // namespace Game
