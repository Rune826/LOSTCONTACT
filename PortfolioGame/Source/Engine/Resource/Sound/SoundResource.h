//! @file SoundResource.h
//! @brief WAVファイルの波形とフォーマットを持つSoundResource

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <Windows.h>
#include <mmreg.h>

namespace Engine {
	namespace Resource {
		//! WAVファイル（RIFF形式のPCM）を読み込み、XAudio2へそのまま渡せる波形とフォーマットを持つ。
		//! @detail 再生中は音声データをXAudio2が直接読むため、AudioManagerは再生が終わるまでこのResourceを保持する。
		class SoundResource {
		public:
			SoundResource() = default;

			//  WAVファイルを読み込む。
			//! @param [in] filePath WAVファイルのパス
			//! @retval true  読み込めた
			//! @retval false 読み込めなかった。理由はGetLastErrorで分かる。前回の内容は破棄される
			bool Load(const std::filesystem::path& filePath);
			//  波形とフォーマットを捨て、パスと失敗の理由も空にする。
			void Unload() noexcept;

			//! 読み込み済みかを返す。
			//! @retval true  波形とフォーマットを持っている
			//! @retval false 読み込んでいない
			bool IsLoaded() const noexcept { return !m_data.empty() && !m_format.empty(); }
			//  フォーマット（WAVのfmtチャンクをそのまま持つ物）を返す。
			//! @return フォーマット。WAVEFORMATEXとして読める大きさを保証する。読み込んでいなければnullptr
			const WAVEFORMATEX* GetFormat() const noexcept;
			//! 波形（dataチャンクの中身）を返す。
			//! @return PCMの波形
			const std::vector<std::uint8_t>& GetData() const noexcept { return m_data; }
			//! 読み込んだファイルのパスを返す。
			//! @return 見つけたファイルのパス。読み込んでいなければ空
			const std::filesystem::path& GetFilePath() const noexcept { return m_filePath; }
			//! 最後に失敗した理由を返す。
			//! @return 失敗の理由。成功した後は空
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			//  ファイルの場所を探す。
			//! @param [in] filePath 探すファイルのパス
			//! @return 見つけたパス。どこにも無ければfilePathのまま
			static std::filesystem::path ResolvePath(const std::filesystem::path& filePath);

			std::vector<std::uint8_t> m_format;	//!< fmtチャンクの中身（WAVEFORMATEX以上の大きさ）。
			std::vector<std::uint8_t> m_data;	//!< dataチャンクの中身（PCMの波形）。
			std::filesystem::path m_filePath;	//!< 読み込んだファイルのパス
			std::string m_lastError;			//!< 最後に失敗した理由
		};
	} // namespace Resource
} // namespace Engine
