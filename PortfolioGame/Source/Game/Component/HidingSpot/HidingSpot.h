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
		// 隠れ場所（ロッカー）の位置と向きを持つ。主人公はこの正面に立ってEを押すと隠れ、出る時もこの正面に出る。
		// 見た目と当たり判定は同じGameObjectのModelRenderer・BoxColliderが持ち、このComponentは場所の情報だけを持つ。
		// 正面はTransformの回転で+Zを回した向き。
		class HidingSpot final : public Engine::Component::Component {
		public:
			// frontDistanceは隠れ場所の中心から、主人公が立つ正面の位置までの水平距離。
			// useDistanceは、その正面の位置からEで入れる距離。
			HidingSpot(float frontDistance, float useDistance) noexcept;

			void Init() override;
			void Uninit() override;

			// 主人公が立つ正面の位置（足元の高さ）。入る前に立つ所で、出た時に立つ所。
			Engine::Vector3 GetFrontPosition() const noexcept;
			// 正面の向き（水平の単位ベクトル）。
			Engine::Vector3 GetFrontDirection() const noexcept;
			// positionがこの隠れ場所を使える距離にあるか。
			bool IsWithinUseDistance(const Engine::Vector3& position) const noexcept;
			// positionから正面の位置までの水平距離。
			float GetDistanceToFront(const Engine::Vector3& position) const noexcept;
			float GetUseDistance() const noexcept { return m_useDistance; }

			// 主人公が立つ位置と使える距離を、隠れ場所の調整値として出す。
			const char* GetTypeName() const noexcept override { return "HidingSpot"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			float m_frontDistance = 0.0f;
			float m_useDistance = 0.0f;
		};
	} // namespace Component
} // namespace Game
