#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

#include "../../../Engine/Component/Component.h"
#include "../../Utility/SoundVariations/SoundVariations.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
}

namespace Game {
	namespace Component {
		class PlayerController;
		class CharacterFigure;

		// 主人公の足音。動いている間は、鬼が聞く物音を毎フレームNoiseManagerへ出し（走り250・歩き100、しゃがみは出さない）、
		// 見た目の足が床に着いた時に、足音をスピーカーから鳴らす（走りは歩きの2倍の音量。音は歩きと走りで別の物）。
		// 歩き・走りとも何本かの音を持ち、鳴らすたびに前と違う1本を選ぶ（同じ音の繰り返しに聞こえないようにする）。
		// しゃがみ歩きは、歩きの音を小さく鳴らす（物音は出さないので、鬼には届かない）。匍匐・カバーの横移動は鳴らさない。
		// 足が床に着いた時は、見た目（CharacterFigure）が、そのフレームに画面へ出す姿勢から見つける。その結果をLateUpdateで読むので、
		// 見た目の後に追加する（先に追加すると、1フレーム遅れて鳴る）。見た目が無い時は、一定の間隔で鳴らす（動き出した瞬間に1歩目）。
		// 鬼が聞くかどうかは物音の半径だけで決まり、音量や消音とは関係しない。
		// 同じGameObjectのPlayerControllerがその前のUpdateで決めた姿勢を読むため、PlayerControllerの後に追加する。
		class PlayerFootsteps final : public Engine::Component::Component {
		public:
			// 歩きと走りの音を、それぞれ何本か渡す（1本でもよい）。
			PlayerFootsteps(PlayerController* controller, std::vector<std::filesystem::path> walkSoundPaths,
				std::vector<std::filesystem::path> runSoundPaths) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			// 足が床に着いた時を教える見た目（同じGameObjectのComponent）。渡さなければ、一定の間隔で鳴らす。
			void SetFigure(const CharacterFigure* figure) noexcept;
			// 物音の届く半径（歩き・走り）。
			void SetNoiseRadii(float walking, float running) noexcept;
			// 足音の音量（0～1）と、見た目が無い時に鳴らす間隔（秒）。
			void SetStepIntervals(float walking, float running) noexcept;
			void SetStepVolumes(float walking, float running) noexcept;
			// しゃがみ歩きの足音の音量（0～1）と、見た目が無い時に鳴らす間隔（秒）。
			void SetCrouchStep(float volume, float interval) noexcept;

			// 直前のUpdateで出した物音の半径。出していなければ0。
			float GetCurrentNoiseRadius() const noexcept { return m_currentNoiseRadius; }
			// 足音を鳴らそうとした回数（消音中も数える）。自己検証が、足が床に着いた数と合うかを確かめるのに使う。
			std::uint64_t GetStepCount() const noexcept { return m_stepCount; }
			// 直前に鳴らした足音の音量。自己検証が、しゃがみ歩きは小さく鳴らすかを確かめるのに使う。
			float GetLastStepVolume() const noexcept { return m_lastStepVolume; }

			// 足音の届く半径・間隔・音量を、主人公の調整値として出す。
			// 物音の届く範囲を、エディタのギズモとして床の上に描く。
			void OnDrawGizmos() override;
			const char* GetTypeName() const noexcept override { return "PlayerFootsteps"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			// 足音を鳴らす歩き方。
			enum class Gait {
				Walk,
				Run,
				Crouch,	// しゃがみ歩き。歩きの音を小さく鳴らし、物音は出さない。
			};

			// 見た目の足の運びに合わせて鳴らすか（見た目があり、足の骨を追えているか）。
			bool FollowsFigure() const noexcept;
			// 1歩ぶんの足音を鳴らす（歩き方で、音と音量が違う）。
			void PlayStep(Gait gait);

			PlayerController* m_controller = nullptr;				// 同じGameObjectが所有する。
			const CharacterFigure* m_figure = nullptr;				// 同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			std::vector<std::filesystem::path> m_walkSoundPaths;
			std::vector<std::filesystem::path> m_runSoundPaths;
			Utility::SoundVariations m_walkSounds;
			Utility::SoundVariations m_runSounds;
			float m_walkNoiseRadius = 100.0f;
			float m_runNoiseRadius = 250.0f;
			float m_walkStepInterval = 0.5f;
			float m_runStepInterval = 0.3f;
			float m_walkStepVolume = 0.5f;
			float m_runStepVolume = 1.0f;
			float m_crouchStepVolume = 0.15f;
			float m_crouchStepInterval = 0.6f;
			float m_lastStepVolume = 0.0f;
			float m_stepTimer = 0.0f;
			bool m_wasStepping = false;
			// このフレームのUpdateで、足音を出す動き方をしていたか・どの歩き方だったか（LateUpdateで、足が着いた時に読む）。
			bool m_isStepping = false;
			Gait m_gait = Gait::Walk;
			// 前のLateUpdateまでに数えた、足が床に着いた回数。
			std::uint32_t m_lastFootContactCount = 0;
			float m_currentNoiseRadius = 0.0f;
			std::uint64_t m_stepCount = 0;
		};
	} // namespace Component
} // namespace Game
