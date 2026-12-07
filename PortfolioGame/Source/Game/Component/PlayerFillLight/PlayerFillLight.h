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
		// 暗い所でも主人公の姿が分かるよう、カメラ側から主人公だけを弱く照らす補助光（フィルライト。企画書「見た目（初版の値）」）。
		// 影を落とさない平行光を、人型のモデルと手に持つ銃にだけ渡す（Engineの SetFillLight）。床・壁・警備兵は照らさないので、
		// 「自分の周りが明るい＝見つかる」とは見えず、暗さ（隠れている雰囲気）は保ったまま、体の形・向き・構えが読める。
		// 光の向きは毎フレーム、カメラの水平の向きから「カメラ側・少し上・少し横」として決める。
		// カメラが押し戻し後の位置を決めた後に動くよう、主人公のGameObjectでPlayerCoverより後ろに追加する（LateUpdate）。
		class PlayerFillLight final : public Engine::Component::Component {
		public:
			// cameraは主人公を映すカメラ（カメラのGameObjectが所有する）。modelとweaponは同じGameObjectの人型と銃（銃は無くてもよい）。
			PlayerFillLight(
				const Engine::Component::CameraController* camera,
				Engine::Component::SkinnedModelRenderer* model,
				Engine::Component::ModelRenderer* weapon) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;
			// エディタが値を変えた時に、ゲームを止めている間も、変えた結果がすぐ見えるよう渡し直す。
			void OnEditorValuesChanged() override;

			// 直前に渡した、面から光への向き（ワールド。長さ1）と、色 × 明るさ。渡していない時は向きがゼロ。
			const Engine::Vector3& GetDirection() const noexcept { return m_direction; }
			const Engine::Vector3& GetRadiance() const noexcept { return m_radiance; }
			// カメラの前方向forward（ワールド）から、面から光への向き（長さ1）を求める。前方向が真上・真下を向いている時はゼロ。
			Engine::Vector3 ComputeDirection(const Engine::Vector3& forward) const noexcept;

			// 補助光の値を、主人公の調整値として出す。
			const char* GetTypeName() const noexcept override { return "PlayerFillLight"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			// 今のカメラの向きと調整値から光を決め、人型と銃へ渡す。切っている時・カメラが無い時は外す。
			void Apply() noexcept;
			// 人型と銃から補助光を外す。
			void Clear() noexcept;

			const Engine::Component::CameraController* m_camera = nullptr;	// カメラのGameObjectが所有する。
			Engine::Component::SkinnedModelRenderer* m_model = nullptr;		// 同じGameObjectが所有する。
			Engine::Component::ModelRenderer* m_weapon = nullptr;				// 同じGameObjectが所有する。

			// 調整値（正本はPrefabs.json、無いキーはここの初期値）。
			bool m_enabled = true;
			// 光の色（リニアの値）。環境光の上から来る色に合わせた、少し青みの白。
			Engine::Color m_color = Engine::Color(0.8f, 0.88f, 1.0f, 1.0f);
			// 光の明るさ（色に掛ける）。平行光源（0.15）と同じくらいの弱さにし、照明の下で白く浮かないようにする。
			float m_intensity = 0.3f;
			// 水平から上へ傾ける角度（度）。真正面から当てると陰影が消えて平たく見えるので、少し上から当てる。
			float m_elevationDegrees = 35.0f;
			// カメラの方向から横へずらす角度（度。正でカメラの右側から当てる）。片側に陰を残し、体の丸みを見せる。
			float m_sideDegrees = 25.0f;

			Engine::Vector3 m_direction = Engine::Vector3::Zero;
			Engine::Vector3 m_radiance = Engine::Vector3::Zero;
		};
	} // namespace Component
} // namespace Game
