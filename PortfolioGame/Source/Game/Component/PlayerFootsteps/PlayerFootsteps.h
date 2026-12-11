#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>

#include "../../../Engine/Component/Component.h"

namespace Engine {
	namespace Component {
		class Transform;
	}
	namespace Resource {
		class SoundResource;
	}
}

namespace Game {
	namespace Component {
		class PlayerController;

		// 主人公の足音。動いている間は、鬼が聞く物音を毎フレームNoiseManagerへ出し（走り250・歩き100、しゃがみは出さない）、
		// 一定の間隔で足音をスピーカーから鳴らす（歩き0.5秒・走り0.3秒ごと、走りは歩きの2倍の音量。音は歩きと走りで別の物）。
		// 動き出した瞬間に1歩目を鳴らす。鬼が聞くかどうかは物音の半径だけで決まり、音量や消音とは関係しない。
		// 同じGameObjectのPlayerControllerがその前のUpdateで決めた姿勢を読むため、PlayerControllerの後に追加する。
		class PlayerFootsteps final : public Engine::Component::Component {
		public:
			PlayerFootsteps(PlayerController* controller, std::filesystem::path walkSoundPath, std::filesystem::path runSoundPath) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void Uninit() override;

			// 物音の届く半径（歩き・走り）。
			void SetNoiseRadii(float walking, float running) noexcept;
			// 足音を鳴らす間隔（秒）と音量（0～1）。
			void SetStepIntervals(float walking, float running) noexcept;
			void SetStepVolumes(float walking, float running) noexcept;

			// 直前のUpdateで出した物音の半径。出していなければ0。
			float GetCurrentNoiseRadius() const noexcept { return m_currentNoiseRadius; }
			// 足音を鳴らそうとした回数（消音中も数える）。自己検証で間隔を確かめるのに使う。
			std::uint64_t GetStepCount() const noexcept { return m_stepCount; }

			// 足音の届く半径・間隔・音量を、主人公の調整値として出す。
			// 物音の届く範囲を、エディタのギズモとして床の上に描く。
			void OnDrawGizmos() override;
			const char* GetTypeName() const noexcept override { return "PlayerFootsteps"; }
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:

			PlayerController* m_controller = nullptr;				// 同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;	// 同じGameObjectが所有する。
			std::filesystem::path m_walkSoundPath;
			std::filesystem::path m_runSoundPath;
			std::shared_ptr<Engine::Resource::SoundResource> m_walkSound;
			std::shared_ptr<Engine::Resource::SoundResource> m_runSound;
			float m_walkNoiseRadius = 100.0f;
			float m_runNoiseRadius = 250.0f;
			float m_walkStepInterval = 0.5f;
			float m_runStepInterval = 0.3f;
			float m_walkStepVolume = 0.5f;
			float m_runStepVolume = 1.0f;
			float m_stepTimer = 0.0f;
			bool m_wasStepping = false;
			float m_currentNoiseRadius = 0.0f;
			std::uint64_t m_stepCount = 0;
		};
	} // namespace Component
} // namespace Game
