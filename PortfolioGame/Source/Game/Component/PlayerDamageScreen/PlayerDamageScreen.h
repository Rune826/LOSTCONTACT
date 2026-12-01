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

		// 体力を、ゲージではなく画面で示す（企画書「体力とリトライ（初版の値）」「画面表示」）。
		// 体力が減るほど、画面の端が血と赤みで染まって色があせ、鼓動に合わせて脈打つ。撃たれた瞬間は赤く光り、撃たれた向きの端が濃くなる。
		// 倒れた後は、全体が暗い赤へ沈む。絵そのものはEngineのトーンマップのシェーダーが描き（Renderer::SetScreenEffect）、
		// ここは「今どのくらい出すか」を毎フレーム決めて渡すだけ。血しぶきの画像（透明度つき）があれば重ね、無ければ赤みだけで出す。
		// 撃たれた時の音もここで鳴らす（音が無ければ鳴らさない）。
		// 体力（PlayerHealth）がそのフレームに決めた値を読むので、PlayerHealthの後に追加する。
		class PlayerDamageScreen final : public Engine::Component::Component {
		public:
			// healthは同じGameObjectのComponent。cameraは主人公を映すカメラ（撃たれた向きを画面の向きへ直すのに使う。無ければ向きは出さない）。
			// overlayPathは血しぶきの画像、hitSoundPathは撃たれた時の音。
			PlayerDamageScreen(
				const PlayerHealth* health,
				const Engine::Component::CameraController* camera,
				std::filesystem::path overlayPath,
				std::filesystem::path hitSoundPath) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;
			// エディタが値を変えた時に、時間を進めずに今の値で画面を作り直す（ゲームを止めている間も、変えた結果がすぐ見える）。
			void OnEditorValuesChanged() override;

			// 直前のLateUpdateで画面へ渡した値（自己検証用）。縁の血と赤みの広がり・赤い光・暗い赤へ沈める度合い（どれも0〜1）。
			float GetDamageAmount() const noexcept { return m_damage; }
			float GetFlash() const noexcept { return m_flash; }
			float GetFade() const noexcept { return m_fade; }
			// 体力の割合ratio（0〜1）の時に、縁の血と赤みが向かう広がり（0〜1）。
			float ComputeDamageTarget(float ratio) const noexcept;
			// 血しぶきの画像を読めたか。
			bool HasOverlay() const noexcept { return m_overlay != nullptr; }
			// 撃たれた音を鳴らそうとした回数（消音中も数える）。
			std::uint32_t GetHitSoundCount() const noexcept { return m_hitSoundCount; }

			// 出し方の値を、主人公の調整値として出す。
			const char* GetTypeName() const noexcept override { return "PlayerDamageScreen"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			// 画面に出す元にする体力の割合（確認用の体力を下げていれば、そちらを使う）。
			float GetShownRatio() const noexcept;
			// 今の値を、画面の効果としてRendererへ渡す。pulseはこの瞬間の鼓動（0〜1）。
			void ApplyEffect(float pulse) const noexcept;

			const PlayerHealth* m_health = nullptr;							// 同じGameObjectが所有する。
			const Engine::Component::CameraController* m_camera = nullptr;	// カメラのGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;			// 同じGameObjectが所有する。
			std::filesystem::path m_overlayPath;
			std::filesystem::path m_hitSoundPath;
			std::shared_ptr<Engine::Resource::TextureResource> m_overlay;
			std::shared_ptr<Engine::Resource::SoundResource> m_hitSound;

			// 調整値（正本はPrefabs.json、無いキーはここの初期値）。
			// 体力の割合がこれを下回った所から、縁に出し始める（少し減っただけでは出さない）。
			float m_startRatio = 0.8f;
			// 縁の広がりが、体力の変化を追う秒数（撃たれた時にじわっと広がり、戻る時にゆっくり引く）。
			float m_smoothSeconds = 0.35f;
			// 撃たれた瞬間の赤い光が消えるまでの秒数と、撃たれた向きの濃さが消えるまでの秒数。
			float m_flashSeconds = 0.45f;
			// 撃たれた瞬間の赤い光の強さ（0〜1）。
			float m_flashStrength = 1.0f;
			float m_directionSeconds = 1.6f;
			// 体力が尽きかけた時に、全体の色を抜く度合い（0〜1）。
			float m_desaturation = 0.25f;
			// 縁の赤みの、ぼかす幅と濃さ（0〜1）。体力が尽きかけた時に、画面全体を赤へ寄せる度合い（0〜1）。
			// 体力は、主に画面全体の赤い色味（m_redTint）で示す。色を掛けるだけなので、明暗の差は残り、視界は遮らない。
			// 塗りつぶす赤（縁の赤み）は縁に留める（m_edgeReach。中央へどこまで寄るか）。血しぶきは、縁にわずかに出すだけ。
			float m_edgeWidth = 0.4f;
			float m_edgeStrength = 0.4f;
			float m_edgeReach = 0.4f;
			float m_redTint = 0.35f;
			// 鼓動の速さ（1秒あたりの回数。体力が尽きかけた時。減り始めはこの半分）。
			float m_pulseSpeed = 1.8f;
			// 鼓動で縁が濃くなる強さ（0〜1）。
			float m_pulseStrength = 1.0f;
			// 血しぶきの画像の濃さ（0〜1）と、体力が尽きた時にどこまで出すか（0〜1。小さいほど、縁の濃い染みだけになる）。
			float m_overlayWeight = 0.2f;
			float m_overlaySpread = 0.25f;
			// 倒れてから、暗い赤へ沈み切るまでの秒数。
			float m_deathSeconds = 2.2f;
			// 撃たれた音の大きさ（0〜1）。
			float m_hitVolume = 0.8f;

			// 確認用の体力の割合（インスペクターで動かす。保存しない）。1なら実際の体力のまま。下げると、その体力の時の画面になる。
			float m_previewRatio = 1.0f;

			float m_damage = 0.0f;
			float m_flash = 0.0f;
			float m_fade = 0.0f;
			float m_directionStrength = 0.0f;
			float m_directionX = 0.0f;
			float m_directionY = 0.0f;
			float m_pulsePhase = 0.0f;
			std::uint32_t m_seenDamageCount = 0;
			std::uint32_t m_hitSoundCount = 0;
		};
	} // namespace Component
} // namespace Game
