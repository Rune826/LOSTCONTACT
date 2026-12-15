//! @file PlayerFootsteps.h
//! @brief Playerの足音を鳴らし、Enemyが聞く物音を出すPlayerFootstepsコンポーネント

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

		//! Playerの足音。動いている間は、Enemyが聞く物音を出し、見た目の足が床に着いた時に足音を鳴らす。
		//! @detail 物音は毎フレームNoiseManagerへ出す（走り250・歩き100、しゃがみは出さない）。
		//! 足音はスピーカーから鳴らす（走りは歩きの2倍の音量。音は歩きと走りで別の物）。
		//! 歩き・走りとも何本かの音を持ち、鳴らすたびに前と違う1本を選ぶ（同じ音の繰り返しに聞こえないようにする）。
		//! しゃがみ歩きは、歩きの音を小さく鳴らす（物音は出さないので、Enemyには届かない）。匍匐・カバーの横移動は鳴らさない。
		//!
		//! 足が床に着いた時は、見た目（CharacterFigure）が、そのフレームに画面へ出す姿勢から見つける。
		//! その結果をLateUpdateで読むので、見た目の後に追加する（先に追加すると、1フレーム遅れて鳴る）。
		//! 見た目が無い時は、一定の間隔で鳴らす（動き出した瞬間に1歩目）。
		//!
		//! Enemyが聞くかどうかは物音の半径だけで決まり、音量や消音とは関係しない。
		//! 同じGameObjectのPlayerControllerがその前のUpdateで決めた姿勢を読むため、PlayerControllerの後に追加する。
		class PlayerFootsteps final : public Engine::Component::Component {
		public:
			//  同じGameObjectのPlayerControllerと、歩きと走りの音を受け取って作る。
			//! @param [in] controller     同じGameObjectのPlayerController。無いと、Initでこのコンポーネントを止める
			//! @param [in] walkSoundPaths 歩きの足音のファイル（何本か。1本でもよい）。しゃがみ歩きにも使う
			//! @param [in] runSoundPaths  走りの足音のファイル（何本か。1本でもよい）
			PlayerFootsteps(PlayerController* controller, std::vector<std::filesystem::path> walkSoundPaths,
				std::vector<std::filesystem::path> runSoundPaths) noexcept;

			void Init() override;
			void Update(float deltaTime) override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			//  足が床に着いた時を教える見た目を設定する。
			//! @param [in] figure 同じGameObjectの見た目。渡さなければ、一定の間隔で鳴らす
			void SetFigure(const CharacterFigure* figure) noexcept;
			//  物音の届く半径を設定する。
			//! @param [in] walking 歩きの物音の半径。走りと合わせ、どちらかが負か有限でなければ何も変えない
			//! @param [in] running 走りの物音の半径
			void SetNoiseRadii(float walking, float running) noexcept;
			//  見た目が無い時に足音を鳴らす間隔を設定する。
			//! @param [in] walking 歩きの間隔（秒）。走りと合わせ、どちらかが0以下か有限でなければ何も変えない
			//! @param [in] running 走りの間隔（秒）
			void SetStepIntervals(float walking, float running) noexcept;
			//  足音の音量を設定する。
			//! @param [in] walking 歩きの音量（0～1）。走りと合わせ、どちらかが負か有限でなければ何も変えない
			//! @param [in] running 走りの音量（0～1）
			void SetStepVolumes(float walking, float running) noexcept;
			//  しゃがみ歩きの足音の音量と、見た目が無い時に鳴らす間隔を設定する。
			//! @param [in] volume   音量（0～1）。負か有限でなければ、どちらも変えない
			//! @param [in] interval 見た目が無い時に鳴らす間隔（秒）。0以下か有限でなければ、どちらも変えない
			void SetCrouchStep(float volume, float interval) noexcept;

			//! 直前のUpdateで出した物音の半径を返す。
			//! @return 物音の半径。出していなければ0
			float GetCurrentNoiseRadius() const noexcept { return m_currentNoiseRadius; }
			//! 足音を鳴らそうとした回数を返す。
			//! @detail 自己検証が、足が床に着いた数と合うかを確かめるのに使う。
			//! @return 鳴らそうとした回数（消音中も数える）
			std::uint64_t GetStepCount() const noexcept { return m_stepCount; }
			//! 直前に鳴らした足音の音量を返す。
			//! @detail 自己検証が、しゃがみ歩きは小さく鳴らすかを確かめるのに使う。
			//! @return 直前に鳴らした足音の音量
			float GetLastStepVolume() const noexcept { return m_lastStepVolume; }

			//  物音の届く範囲を、エディタのギズモとして床の上に描く。
			void OnDrawGizmos() override;
			//! 型名「PlayerFootsteps」を返す。
			//! @return "PlayerFootsteps"
			const char* GetTypeName() const noexcept override { return "PlayerFootsteps"; }
			//  足音の届く半径・間隔・音量を、Playerの調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			//! 足音を鳴らす歩き方。
			enum class Gait {
				Walk,	//!< 歩き
				Run,	//!< 走り
				Crouch,	//!< しゃがみ歩き。歩きの音を小さく鳴らし、物音は出さない。
			};

			//  見た目の足の運びに合わせて鳴らすかを返す。
			//! @retval true  見た目があり、足の骨を追えている
			//! @retval false 見た目が無い・見た目が止まっている・足を追えていない（一定の間隔で鳴らす）
			bool FollowsFigure() const noexcept;
			//  1歩ぶんの足音を鳴らす（歩き方で、音と音量が違う）。
			//! @param [in] gait 歩き方
			void PlayStep(Gait gait);

			PlayerController* m_controller = nullptr;				//!< Playerの操作。同じGameObjectが所有する。
			const CharacterFigure* m_figure = nullptr;				//!< 見た目。同じGameObjectが所有する。
			Engine::Component::Transform* m_transform = nullptr;	//!< Playerの位置。同じGameObjectが所有する。
			std::vector<std::filesystem::path> m_walkSoundPaths;	//!< 歩きの足音のファイル
			std::vector<std::filesystem::path> m_runSoundPaths;		//!< 走りの足音のファイル
			Utility::SoundVariations m_walkSounds;					//!< 読み込んだ歩きの足音
			Utility::SoundVariations m_runSounds;					//!< 読み込んだ走りの足音

			//--------------------------------------------------------------
			//! @name 調整値
			//! @detail 正本はPrefabs.json、無いキーはここの初期値。
			//--------------------------------------------------------------
			//!@{

			float m_walkNoiseRadius = 100.0f;	//!< 歩きの物音の半径
			float m_runNoiseRadius = 250.0f;	//!< 走りの物音の半径
			float m_walkStepInterval = 0.5f;	//!< 見た目が無い時に、歩きの足音を鳴らす間隔（秒）
			float m_runStepInterval = 0.3f;		//!< 見た目が無い時に、走りの足音を鳴らす間隔（秒）
			float m_walkStepVolume = 0.5f;		//!< 歩きの足音の音量（0～1）
			float m_runStepVolume = 1.0f;		//!< 走りの足音の音量（0～1）
			float m_crouchStepVolume = 0.15f;	//!< しゃがみ歩きの足音の音量（0～1）
			float m_crouchStepInterval = 0.6f;	//!< 見た目が無い時に、しゃがみ歩きの足音を鳴らす間隔（秒）

			//!@}

			float m_lastStepVolume = 0.0f;		//!< 直前に鳴らした足音の音量
			float m_stepTimer = 0.0f;			//!< 見た目が無い時の、前の足音からの秒数
			bool m_wasStepping = false;			//!< 前のUpdateで、足音を出す動き方をしていたか
			//! このフレームのUpdateで、足音を出す動き方をしていたか（LateUpdateで、足が着いた時に読む）。
			bool m_isStepping = false;
			//! このフレームのUpdateでの歩き方（LateUpdateで、足が着いた時に読む）。
			Gait m_gait = Gait::Walk;
			//! 前のLateUpdateまでに数えた、足が床に着いた回数。
			std::uint32_t m_lastFootContactCount = 0;
			float m_currentNoiseRadius = 0.0f;	//!< 直前のUpdateで出した物音の半径。出していなければ0
			std::uint64_t m_stepCount = 0;		//!< 足音を鳴らそうとした回数
		};
	} // namespace Component
} // namespace Game
