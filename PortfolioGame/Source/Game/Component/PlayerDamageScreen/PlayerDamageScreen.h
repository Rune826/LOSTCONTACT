//! @file PlayerDamageScreen.h
//! @brief Playerの体力を画面の血と赤みで示すPlayerDamageScreenコンポーネント

#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"

namespace Engine {
	namespace Component {
		class CameraController;
		class Transform;
	}
	namespace Resource {
		class SoundResource;
		class TextureResource;
	}
}

namespace Game {
	namespace Component {
		class PlayerHealth;

		//! 体力を、ゲージではなく画面で示す（企画書「体力とリトライ（初版の値）」「画面表示」）。
		//! @detail 体力が減るほど、画面の端が血と赤みで染まって色があせ、鼓動に合わせて脈打つ。
		//! 撃たれた瞬間は赤く光り、撃たれた向きの端が濃くなる。倒れた後は、全体が暗い赤へ沈む。
		//!
		//! 絵そのものはEngineのトーンマップのシェーダーが描き（PostProcessRenderer::SetScreenEffect）、
		//! ここは「今どのくらい出すか」を毎フレーム決めて渡すだけ。血しぶきの画像（透明度つき）があれば重ね、無ければ赤みだけで出す。
		//! 撃たれた時の音もここで鳴らす（音が無ければ鳴らさない）。
		//!
		//! 体力（PlayerHealth）がそのフレームに決めた値を読むので、PlayerHealthの後に追加する。
		class PlayerDamageScreen final : public Engine::Component::Component {
		public:
			//  体力・カメラと、血しぶきの画像・撃たれた時の音の場所を受け取って作る。
			//! @param [in] health       同じGameObjectのPlayerHealth。無いと、Initでこのコンポーネントを止める
			//! @param [in] camera       Playerを映すカメラ（撃たれた向きを画面の向きへ直すのに使う。無ければ向きは出さない）
			//! @param [in] overlayPath  血しぶきの画像。無ければ赤みだけで出す
			//! @param [in] hitSoundPath 撃たれた時の音。無ければ鳴らさない
			PlayerDamageScreen(
				const PlayerHealth* health,
				const Engine::Component::CameraController* camera,
				std::filesystem::path overlayPath,
				std::filesystem::path hitSoundPath) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;
			//  エディタが値を変えた時に、時間を進めずに今の値で画面を作り直す。
			void OnEditorValuesChanged() override;

			//! 直前のLateUpdateで画面へ渡した、縁の血と赤みの広がりを返す（自己検証用）。
			//! @return 縁の血と赤みの広がり（0〜1）
			float GetDamageAmount() const noexcept { return m_damage; }
			//! 直前のLateUpdateで画面へ渡した、撃たれた瞬間の赤い光を返す（自己検証用）。
			//! @return 赤い光（0〜1）
			float GetFlash() const noexcept { return m_flash; }
			//! 直前のLateUpdateで画面へ渡した、暗い赤へ沈める度合いを返す（自己検証用）。
			//! @return 暗い赤へ沈める度合い（0〜1）
			float GetFade() const noexcept { return m_fade; }
			//  体力の割合ratioの時に、縁の血と赤みが向かう広がりを返す。
			//! @param [in] ratio 体力の割合（0〜1）
			//! @return 縁の血と赤みが向かう広がり（0〜1）
			float ComputeDamageTarget(float ratio) const noexcept;
			//! 血しぶきの画像を読めたかを返す。
			//! @retval true  読めた
			//! @retval false 画像が無い・読めなかった
			bool HasOverlay() const noexcept { return m_overlay != nullptr; }
			//! 撃たれた音を鳴らそうとした回数を返す。
			//! @return 鳴らそうとした回数（消音中も数える）
			std::uint32_t GetHitSoundCount() const noexcept { return m_hitSoundCount; }

			//! 型名「PlayerDamageScreen」を返す。
			//! @return "PlayerDamageScreen"
			const char* GetTypeName() const noexcept override { return "PlayerDamageScreen"; }
			//  出し方の値を、Playerの調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			//  画面に出す元にする体力の割合を返す。
			//! @return 体力の割合（0〜1）。確認用の体力を下げていれば、そちらを使う
			float GetShownRatio() const noexcept;
			//  今の値を、画面の効果としてPostProcessRendererへ渡す。
			//! @param [in] pulse この瞬間の鼓動（0〜1）
			void ApplyEffect(float pulse) const noexcept;

			const PlayerHealth* m_health = nullptr;							//!< Playerの体力。同じGameObjectが所有する。
			const Engine::Component::CameraController* m_camera = nullptr;	//!< Playerを映すカメラ。カメラのGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;			//!< Playerの位置。同じGameObjectが所有する。
			std::filesystem::path m_overlayPath;							//!< 血しぶきの画像の場所
			std::filesystem::path m_hitSoundPath;							//!< 撃たれた時の音の場所
			std::shared_ptr<Engine::Resource::TextureResource> m_overlay;	//!< 血しぶきの画像。無ければnullptr
			std::shared_ptr<Engine::Resource::SoundResource> m_hitSound;	//!< 撃たれた時の音。無ければnullptr

			//--------------------------------------------------------------
			//! @name 調整値
			//! @detail 正本はPrefabs.json、無いキーはここの初期値。
			//! 体力は、主に画面全体の赤い色味（m_redTint）で示す。色を掛けるだけなので、明暗の差は残り、視界は遮らない。
			//! 塗りつぶす赤（縁の赤み）は縁に留める（m_edgeReach。中央へどこまで寄るか）。血しぶきは、縁にわずかに出すだけ。
			//--------------------------------------------------------------
			//!@{

			//! 体力の割合がこれを下回った所から、縁に出し始める（少し減っただけでは出さない）。
			float m_startRatio = 0.8f;
			//! 縁の広がりが、体力の変化を追う秒数（撃たれた時にじわっと広がり、戻る時にゆっくり引く）。
			float m_smoothSeconds = 0.35f;
			float m_flashSeconds = 0.45f;		//!< 撃たれた瞬間の赤い光が消えるまでの秒数
			float m_flashStrength = 1.0f;		//!< 撃たれた瞬間の赤い光の強さ（0〜1）
			float m_directionSeconds = 1.6f;	//!< 撃たれた向きの濃さが消えるまでの秒数
			float m_desaturation = 0.25f;		//!< 体力が尽きかけた時に、全体の色を抜く度合い（0〜1）
			float m_edgeWidth = 0.4f;			//!< 縁の赤みをぼかす幅
			float m_edgeStrength = 0.4f;		//!< 縁の赤みの濃さ（0〜1）
			float m_edgeReach = 0.4f;			//!< 縁の赤みが中央へどこまで寄るか（0〜1）
			float m_redTint = 0.35f;			//!< 体力が尽きかけた時に、画面全体を赤へ寄せる度合い（0〜1）
			//! 鼓動の速さ（1秒あたりの回数。体力が尽きかけた時。減り始めはこの半分）。
			float m_pulseSpeed = 1.8f;
			float m_pulseStrength = 1.0f;		//!< 鼓動で縁が濃くなる強さ（0〜1）
			float m_overlayWeight = 0.2f;		//!< 血しぶきの画像の濃さ（0〜1）
			//! 体力が尽きた時に、血しぶきの画像をどこまで出すか（0〜1。小さいほど、縁の濃い染みだけになる）。
			float m_overlaySpread = 0.25f;
			float m_deathSeconds = 2.2f;		//!< 倒れてから、暗い赤へ沈み切るまでの秒数
			float m_hitVolume = 0.8f;			//!< 撃たれた音の大きさ（0〜1）

			//!@}

			//! 確認用の体力の割合（インスペクターで動かす。保存しない）。
			//! @detail 1なら実際の体力のまま。下げると、その体力の時の画面になる。
			float m_previewRatio = 1.0f;

			float m_damage = 0.0f;					//!< 縁の血と赤みの広がり（0〜1。体力の変化を少し遅れて追う）
			float m_flash = 0.0f;					//!< 撃たれた瞬間の赤い光（0〜1）
			float m_fade = 0.0f;					//!< 暗い赤へ沈める度合い（0〜1）
			float m_directionStrength = 0.0f;		//!< 撃たれた向きの端の濃さ（0〜1）
			float m_directionX = 0.0f;				//!< 撃たれた向きの横の成分（右にいれば正）
			float m_directionY = 0.0f;				//!< 撃たれた向きの縦の成分（前にいれば負、後ろなら正）
			float m_pulsePhase = 0.0f;				//!< 鼓動の1拍の中の位置（0〜1）
			std::uint32_t m_seenDamageCount = 0;	//!< もう画面に出した、ダメージを受けた回数
			std::uint32_t m_hitSoundCount = 0;		//!< 撃たれた音を鳴らそうとした回数
		};
	} // namespace Component
} // namespace Game
