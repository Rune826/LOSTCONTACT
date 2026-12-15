//! @file StageAmbience.h
//! @brief ステージの環境音を繰り返し鳴らすStageAmbienceコンポーネント

#pragma once

#include <cstdint>
#include <filesystem>

#include "../../../Engine/Component/Component.h"

namespace Game {
	namespace Component {
		//! ステージの環境音（空調や機械の低い音）を、置いている間ずっと繰り返し鳴らすだけのComponent。
		//! @detail Initで鳴らし始め、Uninit（Sceneを抜けた時）で止める。一時停止中も止めない。音が読めなければ鳴らさない。
		//! Sceneが名前と種類を付けずに置く（保存もヒエラルキーへの表示もしない）。
		class StageAmbience final : public Engine::Component::Component {
		public:
			//  鳴らす音のファイルと大きさを受け取って作る。
			//! @param [in] soundPath 鳴らす環境音のファイル
			//! @param [in] volume    大きさ（0～1。1が元の大きさ）。これに効果音の音量が掛かる
			StageAmbience(std::filesystem::path soundPath, float volume) noexcept;

			void Init() override;
			void Uninit() override;
			//! 型名「StageAmbience」を返す。
			//! @return "StageAmbience"
			const char* GetTypeName() const noexcept override { return "StageAmbience"; }

		private:
			std::filesystem::path m_soundPath;	//!< 鳴らす環境音のファイル
			float m_volume = 1.0f;				//!< 大きさ（0～1。1が元の大きさ）
			std::uint64_t m_voiceId = 0;	//!< AudioManagerが返した、止めるための番号（鳴らせていなければ0）
		};
	} // namespace Component
} // namespace Game
