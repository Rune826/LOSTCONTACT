//! @file EnemyFootsteps.h
//! @brief Enemyの足音をPlayerに聞かせるEnemyFootstepsコンポーネント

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

		//! Enemyの足音。見た目の足が床に着いた時に、Playerに聞かせる効果音を鳴らす（企画書「サウンド（初版の値）」）。
		//! @detail 遠いほど小さく（聞こえる距離で0）、カメラから見た左右へ振り分けて、どちらから来るかが分かるようにする。
		//! 壁では遮らない。歩き・走りとも何本かの音を持ち、鳴らすたびに前と違う1本を選ぶ。
		//!
		//! Playerが聞くための音で、Enemyどうしが聞く物音（NoiseManager）は出さない。眠っている間は鳴らさない。
		//! ミニマップは、ここで決める「聞こえる距離」の内にいる、起きているEnemyだけを点で出す（IsAudibleFrom）。
		//!
		//! 見た目（CharacterFigure）がそのフレームに数えた、足が床に着いた回数をLateUpdateで読むので、見た目の後に追加する。
		class EnemyFootsteps final : public Engine::Component::Component {
		public:
			//  同じGameObjectのEnemyControllerと見た目、歩きと走りの音を受け取って作る。
			//! @param [in] controller     同じGameObjectのEnemyController。無いと、Initでこのコンポーネントを止める
			//! @param [in] figure         同じGameObjectの見た目。無ければ鳴らさない
			//! @param [in] walkSoundPaths 歩きの足音のファイル（何本でもよい。1本でもよい）
			//! @param [in] runSoundPaths  走りの足音のファイル（何本でもよい。1本でもよい）
			EnemyFootsteps(const EnemyController* controller, const CharacterFigure* figure,
				std::vector<std::filesystem::path> walkSoundPaths, std::vector<std::filesystem::path> runSoundPaths) noexcept;

			void Init() override;
			void LateUpdate(float deltaTime) override;
			void Uninit() override;

			//  足音を聞く人と、左右を決めるカメラを設定する。
			//! @param [in] listener 足音を聞く人（Playerの位置）。GameSceneが持つ別のGameObjectの物
			//! @param [in] camera   左右を決めるカメラ。GameSceneが持つ別のGameObjectの物
			void SetListener(const Engine::Component::Transform* listener, const PlayerCamera* camera) noexcept;
			//  聞こえる距離を設定する。
			//! @param [in] distance 聞こえる距離（これより遠いと鳴らさない）。負か有限でなければ何もしない
			void SetAudibleDistance(float distance) noexcept;
			//  歩きと走りの足音の大きさを設定する。
			//! @param [in] walking 歩きの足音の大きさ（0～1。聞く人のすぐ隣で鳴った時の大きさ）
			//! @param [in] running 走りの足音の大きさ（0～1。聞く人のすぐ隣で鳴った時の大きさ）
			void SetStepVolumes(float walking, float running) noexcept;

			//! 聞こえる距離を返す。
			//! @return 聞こえる距離（これより遠いと鳴らさない）
			float GetAudibleDistance() const noexcept { return m_audibleDistance; }
			//  起きていて、positionから聞こえる距離の内にいるかを返す。
			//! @param [in] position 聞く位置（Playerの位置）。高さは見ない
			//! @retval true  起きていて、聞こえる距離の内にいる
			//! @retval false 眠っている・聞こえる距離の外・聞こえる距離が0以下
			bool IsAudibleFrom(const Engine::Vector3& position) const noexcept;
			//! 足音を鳴らそうとした回数を返す（自己検証に使う）。
			//! @detail 聞こえない距離で鳴らさなかった分は数えない。消音中は数える。
			//! @return 足音を鳴らそうとした回数
			std::uint64_t GetStepCount() const noexcept { return m_stepCount; }
			//! 直前に鳴らした足音の大きさを返す（自己検証に使う）。
			//! @return 直前に鳴らした足音の大きさ（距離で下げた後）
			float GetLastStepVolume() const noexcept { return m_lastStepVolume; }
			//! 直前に鳴らした足音の左右を返す（自己検証に使う）。
			//! @return 直前に鳴らした足音の左右（-1左～1右）
			float GetLastStepPan() const noexcept { return m_lastStepPan; }

			//! 型名「EnemyFootsteps」を返す。
			//! @return "EnemyFootsteps"
			const char* GetTypeName() const noexcept override { return "EnemyFootsteps"; }
			//  足音の聞こえる距離と大きさを、Enemyの調整値としてvisitorへ渡す。
			//! @param [in,out] visitor 値を受け取る相手。値を書き換えて返す事もある
			void Reflect(Engine::Reflection::PropertyVisitor& visitor) override;

		private:
			//  聞く人からの距離と向きで、大きさと左右を決めて1歩ぶん鳴らす。
			void PlayStep();

			const EnemyController* m_controller = nullptr;				//!< Enemyの状態を読む相手。同じGameObjectが所有する。
			const CharacterFigure* m_figure = nullptr;					//!< 見た目。同じGameObjectが所有する。無ければ鳴らさない。
			const Engine::Component::Transform* m_transform = nullptr;	//!< Enemyの位置。同じGameObjectが所有する。
			const Engine::Component::Transform* m_listener = nullptr;	//!< Player。GameSceneがEnemyより長く持つ。
			const PlayerCamera* m_camera = nullptr;						//!< カメラ。GameSceneがEnemyより長く持つ。
			std::vector<std::filesystem::path> m_walkSoundPaths;		//!< 歩きの足音のファイル
			std::vector<std::filesystem::path> m_runSoundPaths;			//!< 走りの足音のファイル
			Utility::SoundVariations m_walkSounds;						//!< 読み込んだ歩きの足音
			Utility::SoundVariations m_runSounds;						//!< 読み込んだ走りの足音

			//--------------------------------------------------------------
			//! @name 調整値
			//! @detail 企画書には数値を載せない。正本はPrefabs.json、無いキーはここの初期値。
			//--------------------------------------------------------------
			//!@{

			float m_audibleDistance = 600.0f;	//!< 聞こえる距離（ミニマップに点を出す距離も）
			float m_walkStepVolume = 0.5f;		//!< 歩きの足音の大きさ（すぐ隣で）
			float m_runStepVolume = 0.9f;		//!< 走りの足音の大きさ（すぐ隣で）

			//!@}

			std::uint32_t m_lastFootContactCount = 0;	//!< 前のLateUpdateまでに数えた、足が床に着いた回数
			std::uint64_t m_stepCount = 0;				//!< 足音を鳴らそうとした回数
			float m_lastStepVolume = 0.0f;				//!< 直前に鳴らした足音の大きさ（距離で下げた後）
			float m_lastStepPan = 0.0f;					//!< 直前に鳴らした足音の左右（-1左～1右）
		};
	} // namespace Component
} // namespace Game
