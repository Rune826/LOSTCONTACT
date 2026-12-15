//! @file HidingSpot.h
//! @brief 隠れ場所（ロッカー）の位置と向きを持つHidingSpotコンポーネント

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
		//! 隠れ場所（ロッカー）の位置と向きを持つ。
		//! @detail Playerはこの正面に立ってEを押すと隠れ、出る時もこの正面に出る。
		//! 見た目と当たり判定は同じGameObjectのModelRenderer・BoxColliderが持ち、このComponentは場所の情報だけを持つ。
		//! 正面はTransformの回転で+Zを回した向き。
		class HidingSpot final : public Engine::Component::Component {
		public:
			//  Playerが立つ正面の位置までの距離と、使える距離を受け取って作る。
			//! @param [in] frontDistance 隠れ場所の中心から、Playerが立つ正面の位置までの水平距離。0以下か有限でなければ0
			//! @param [in] useDistance   その正面の位置からEで入れる距離。0以下か有限でなければ0
			HidingSpot(float frontDistance, float useDistance) noexcept;

			void Init() override;
			void Uninit() override;

			//  Playerが立つ正面の位置を返す。
			//! @return 正面の位置（足元の高さ）。入る前に立つ所で、出た時に立つ所。Transformが無ければ原点
			Engine::Vector3 GetFrontPosition() const noexcept;
			//  正面の向きを返す。
			//! @return 水平の単位ベクトル。Transformが無い・水平の成分がほぼ無い時は+Z
			Engine::Vector3 GetFrontDirection() const noexcept;
			//  positionがこの隠れ場所を使える距離にあるかを返す。
			//! @param [in] position 調べる位置
			//! @retval true  使える距離にある
			//! @retval false 遠い・このComponentが止まっている・Transformが無い
			bool IsWithinUseDistance(const Engine::Vector3& position) const noexcept;
			//  positionから正面の位置までの水平距離を返す。
			//! @param [in] position 調べる位置
			//! @return 水平距離（高さの差は見ない）
			float GetDistanceToFront(const Engine::Vector3& position) const noexcept;
			//! 正面の位置からEで入れる距離を返す。
			//! @return 使える距離
			float GetUseDistance() const noexcept { return m_useDistance; }

			//! 型名「HidingSpot」を返す。
			//! @return "HidingSpot"
			const char* GetTypeName() const noexcept override { return "HidingSpot"; }
			//  Playerが立つ位置と使える距離を、隠れ場所の調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			Engine::Component::Transform* m_transform = nullptr;	//!< 隠れ場所の位置と向き。同じGameObjectが所有する。
			float m_frontDistance = 0.0f;							//!< 中心から、Playerが立つ正面の位置までの水平距離
			float m_useDistance = 0.0f;								//!< 正面の位置からEで入れる距離
		};
	} // namespace Component
} // namespace Game
