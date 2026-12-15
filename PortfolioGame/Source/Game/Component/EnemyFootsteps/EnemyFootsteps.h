#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

#include "../../../Engine/Component/Component.h"
#include "../../../Engine/Utility/CommonTypes.h"
#include "../../Utility/SoundVariations/SoundVariations.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class CharacterFigure;
		class EnemyController;
		class PlayerCamera;

		// 警備兵の足音。見た目の足が床に着いた時に、主人公に聞かせる効果音を鳴らす（企画書「サウンド（初版の値）」）。
		// 遠いほど小さく（聞こえる距離で0）、カメラから見た左右へ振り分けて、どちらから来るかが分かるようにする。壁では遮らない。
		// 歩き・走りとも何本かの音を持ち、鳴らすたびに前と違う1本を選ぶ。
		// 主人公が聞くための音で、警備兵どうしが聞く物音（NoiseManager）は出さない。眠っている間は鳴らさない。
		// ミニマップは、ここで決める「聞こえる距離」の内にいる、起きている警備兵だけを点で出す（IsAudibleFrom）。
		// 見た目（CharacterFigure）がそのフレームに数えた、足が床に着いた回数をLateUpdateで読むので、見た目の後に追加する。
		class EnemyFootsteps final : public Engine::Component::Component {
		public:
			// 歩きと走りの音を、それぞれ何本か渡す（1本でもよい）。
			EnemyFootsteps(const EnemyController* controller, const CharacterFigure* figure,
				std::vector<std::filesystem::path> walkSoundPaths, std::vector<std::filesystem::path> runSoundPaths) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 足音を聞く人（主人公の位置）と、左右を決めるカメラ。どちらもGameSceneが持つ別のGameObjectの物。
			void SetListener(const Engine::Component::Transform* listener, const PlayerCamera* camera) noexcept;
			// 聞こえる距離（これより遠いと鳴らさない）。
			void SetAudibleDistance(float distance) noexcept;
			// 足音の大きさ（0～1。聞く人のすぐ隣で鳴った時の大きさ）。
			void SetStepVolumes(float walking, float running) noexcept;

			float GetAudibleDistance() const noexcept { return m_audibleDistance; }
			// 起きていて、position（主人公の位置）から聞こえる距離の内にいるか。高さは見ない。
			bool IsAudibleFrom(const Engine::Vector3& position) const noexcept;
			// 足音を鳴らそうとした回数（聞こえない距離で鳴らさなかった分は数えない。消音中は数える）。自己検証に使う。
			std::uint64_t GetStepCount() const noexcept { return m_stepCount; }
			// 直前に鳴らした足音の大きさ（距離で下げた後）と左右（-1左～1右）。自己検証に使う。
			float GetLastStepVolume() const noexcept { return m_lastStepVolume; }
			float GetLastStepPan() const noexcept { return m_lastStepPan; }

			// 足音の聞こえる距離と大きさを、警備兵の調整値として出す。
			const char* GetTypeName() const noexcept override { return "EnemyFootsteps"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			// 聞く人からの距離と向きで、大きさと左右を決めて1歩ぶん鳴らす。
			void PlayStep();

			const EnemyController* m_controller = nullptr;				// 同じGameObjectが所有する。
			const CharacterFigure* m_figure = nullptr;					// 同じGameObjectが所有する。無ければ鳴らさない。
			const Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			const Engine::Component::Transform* m_listener = nullptr;	// 主人公。GameSceneが警備兵より長く持つ。
			const PlayerCamera* m_camera = nullptr;						// カメラ。GameSceneが警備兵より長く持つ。
			std::vector<std::filesystem::path> m_walkSoundPaths;
			std::vector<std::filesystem::path> m_runSoundPaths;
			Utility::SoundVariations m_walkSounds;
			Utility::SoundVariations m_runSounds;
			float m_audibleDistance = 600.0f;
			float m_walkStepVolume = 0.5f;
			float m_runStepVolume = 0.9f;
			// 前のLateUpdateまでに数えた、足が床に着いた回数。
			std::uint32_t m_lastFootContactCount = 0;
			std::uint64_t m_stepCount = 0;
			float m_lastStepVolume = 0.0f;
			float m_lastStepPan = 0.0f;
		};
	} // namespace Component
} // namespace Game
