//! @file PlayerFillLight.h
//! @brief カメラ側からPlayerだけを弱く照らす補助光のPlayerFillLightコンポーネント

#pragma once

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class CameraController;
		class ModelRenderer;
		class SkinnedModelRenderer;
	}
}

namespace Game {
	namespace Component {
		//! 暗い所でもPlayerの姿が分かるよう、カメラ側からPlayerだけを弱く照らす補助光（フィルライト。企画書「見た目（初版の値）」）。
		//! @detail 影を落とさない平行光を、人型のモデルと手に持つ銃にだけ渡す（EngineのSetFillLight）。
		//! 床・壁・Enemyは照らさないので、「自分の周りが明るい＝見つかる」とは見えず、
		//! 暗さ（隠れている雰囲気）は保ったまま、体の形・向き・構えが読める。
		//!
		//! 光の向きは毎フレーム、カメラの水平の向きから「カメラ側・少し上・少し横」として決める。
		//! カメラが押し戻し後の位置を決めた後に動くよう、PlayerのGameObjectでPlayerCoverより後ろに追加する（LateUpdate）。
		class PlayerFillLight final : public Engine::Component::Component {
		public:
			//  Playerを映すカメラと、照らす人型・銃を受け取って作る。
			//! @param [in] camera Playerを映すカメラ（カメラのGameObjectが所有する）
			//! @param [in] model  照らす人型（同じGameObjectが所有する）。無いと、Initでこのコンポーネントを止める
			//! @param [in] weapon 手に持つ銃（同じGameObjectが所有する）。無くてもよい
			PlayerFillLight(
				const Engine::Component::CameraController* camera,
				Engine::Component::SkinnedModelRenderer* model,
				Engine::Component::ModelRenderer* weapon) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;
			//  エディタが値を変えた時に、ゲームを止めている間も、変えた結果がすぐ見えるよう渡し直す。
			void OnEditorValuesChanged() override;

			//! 直前に渡した、面から光への向きを返す。
			//! @return 面から光への向き（ワールド。長さ1）。渡していない時はゼロ
			const Engine::Vector3& GetDirection() const noexcept { return m_direction; }
			//! 直前に渡した、光の色 × 明るさを返す。
			//! @return 色 × 明るさ。渡していない時はゼロ
			const Engine::Vector3& GetRadiance() const noexcept { return m_radiance; }
			//  カメラの前方向forwardから、面から光への向きを求める。
			//! @param [in] forward カメラの前方向（ワールド）
			//! @return 面から光への向き（長さ1）。前方向が真上・真下を向いている時はゼロ
			Engine::Vector3 ComputeDirection(const Engine::Vector3& forward) const noexcept;

			//! 型名「PlayerFillLight」を返す。
			//! @return "PlayerFillLight"
			const char* GetTypeName() const noexcept override { return "PlayerFillLight"; }
			//  補助光の値を、Playerの調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			//  今のカメラの向きと調整値から光を決め、人型と銃へ渡す。
			void Apply() noexcept;
			//  人型と銃から補助光を外す。
			void Clear() noexcept;

			const Engine::Component::CameraController* m_camera = nullptr;	//!< Playerを映すカメラ。カメラのGameObjectが所有する。
			Engine::Component::SkinnedModelRenderer* m_model = nullptr;		//!< 照らす人型。同じGameObjectが所有する。
			Engine::Component::ModelRenderer* m_weapon = nullptr;				//!< 照らす銃。同じGameObjectが所有する。無くてもよい

			//--------------------------------------------------------------
			//! @name 調整値
			//! @detail 正本はPrefabs.json、無いキーはここの初期値。
			//--------------------------------------------------------------
			//!@{

			bool m_enabled = true;	//!< 補助光を使うか
			//! 光の色（リニアの値）。環境光の上から来る色に合わせた、少し青みの白。
			Engine::Color m_color = Engine::Color(0.8f, 0.88f, 1.0f, 1.0f);
			//! 光の明るさ（色に掛ける）。
			//! @detail 平行光源（0.15）と同じくらいの弱さにし、照明の下で白く浮かないようにする。
			float m_intensity = 0.3f;
			//! 水平から上へ傾ける角度（度）。
			//! @detail 真正面から当てると陰影が消えて平たく見えるので、少し上から当てる。
			float m_elevationDegrees = 35.0f;
			//! カメラの方向から横へずらす角度（度。正でカメラの右側から当てる）。
			//! @detail 片側に陰を残し、体の丸みを見せる。
			float m_sideDegrees = 25.0f;

			//!@}

			Engine::Vector3 m_direction = Engine::Vector3::Zero;	//!< 直前に渡した、面から光への向き。渡していない時はゼロ
			Engine::Vector3 m_radiance = Engine::Vector3::Zero;	//!< 直前に渡した、色 × 明るさ。渡していない時はゼロ
		};
	} // namespace Component
} // namespace Game
