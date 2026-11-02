#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <Windows.h>
#include <mmreg.h>

namespace Engine {
	namespace Resource {
		// WAVファイル（RIFF形式のPCM）を読み込み、XAudio2へそのまま渡せる波形とフォーマットを持つ。
		// 再生中は音声データをXAudio2が直接読むため、AudioManagerは再生が終わるまでこのResourceを保持する。
		class SoundResource {
		public:
			SoundResource() = default;

			// 読み込みに失敗したらfalseを返し、理由をGetLastErrorへ残す。前回の内容は破棄される。
			bool Load(const std::filesystem::path& filePath);
			void Unload() noexcept;

			bool IsLoaded() const noexcept { return !m_data.empty() && !m_format.empty(); }
			// WAVのfmtチャンクをそのまま持つ。WAVEFORMATEXとして読める大きさを保証する。
			const WAVEFORMATEX* GetFormat() const noexcept;
			const std::vector<std::uint8_t>& GetData() const noexcept { return m_data; }
			const std::filesystem::path& GetFilePath() const noexcept { return m_filePath; }
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			// 実行フォルダ以外から起動された場合も考え、ModelResourceと同じく"PortfolioGame"直下も探す。
			static std::filesystem::path ResolvePath(const std::filesystem::path& filePath);

			std::vector<std::uint8_t> m_format;	// fmtチャンクの中身（WAVEFORMATEX以上の大きさ）。
			std::vector<std::uint8_t> m_data;	// dataチャンクの中身（PCMの波形）。
			std::filesystem::path m_filePath;
			std::string m_lastError;
		};
	} // namespace Resource
} // namespace Engine
