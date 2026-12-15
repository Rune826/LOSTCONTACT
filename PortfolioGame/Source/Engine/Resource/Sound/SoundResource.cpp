//! @file SoundResource.cpp
//! @brief SoundResourceの実装

#include "SoundResource.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <system_error>

namespace Engine {
	namespace Resource {
		namespace {
			//----------------------------------------------------------------------------
			//! バイト列のoffsetの位置から、リトルエンディアンの32ビットの値を読む。
			//! @param [in] bytes  読むバイト列（offsetから4バイトあること）
			//! @param [in] offset 読む位置
			//! @return 読んだ値
			//----------------------------------------------------------------------------
			std::uint32_t ReadUInt32(const std::vector<std::uint8_t>& bytes, std::size_t offset) noexcept
			{
				return static_cast<std::uint32_t>(bytes[offset]) |
					(static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
					(static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
					(static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
			}

			//----------------------------------------------------------------------------
			//! バイト列のoffsetの位置に、4文字の印（"RIFF"・"fmt " など）があるかを調べる。
			//! @param [in] bytes  調べるバイト列（offsetから4バイトあること）
			//! @param [in] offset 調べる位置
			//! @param [in] tag    4文字の印
			//! @retval true  印がある
			//! @retval false 印が違う
			//----------------------------------------------------------------------------
			bool HasTag(const std::vector<std::uint8_t>& bytes, std::size_t offset, const char* tag) noexcept
			{
				return std::memcmp(bytes.data() + offset, tag, 4) == 0;
			}
		}

		//----------------------------------------------------------------------------
		//! WAVファイルを読み込む。
		//! @detail RIFF形式で、fmtとdataのチャンクがあるPCMだけを読める。
		//! 読み込みに失敗したらfalseを返し、理由をm_lastErrorへ残す。前回の内容は破棄される。
		//----------------------------------------------------------------------------
		bool SoundResource::Load(const std::filesystem::path& filePath)
		{
			// 途中で失敗しても前回の音を使い続けないよう、最初に破棄する。
			Unload();
			const std::filesystem::path resolvedPath = ResolvePath(filePath);
			std::ifstream file(resolvedPath, std::ios::binary);
			if (!file) {
				m_lastError = "サウンドファイルを開けません: " + filePath.string();
				return false;
			}
			const std::vector<std::uint8_t> bytes(
				(std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

			// RIFFヘッダ（"RIFF" + 大きさ + "WAVE"）の後に、"fmt "と"data"のチャンクが並ぶ。
			if (bytes.size() < 12 || !HasTag(bytes, 0, "RIFF") || !HasTag(bytes, 8, "WAVE")) {
				m_lastError = "WAV（RIFF）形式ではありません: " + filePath.string();
				return false;
			}
			std::vector<std::uint8_t> format;
			std::vector<std::uint8_t> data;
			std::size_t offset = 12;
			while (offset + 8 <= bytes.size()) {
				const std::uint32_t chunkSize = ReadUInt32(bytes, offset + 4);
				const std::size_t chunkBegin = offset + 8;
				if (chunkSize > bytes.size() - chunkBegin) {
					m_lastError = "WAVのチャンクがファイルの外へはみ出しています: " + filePath.string();
					return false;
				}
				if (HasTag(bytes, offset, "fmt ")) {
					format.assign(bytes.begin() + chunkBegin, bytes.begin() + chunkBegin + chunkSize);
				}
				else if (HasTag(bytes, offset, "data")) {
					data.assign(bytes.begin() + chunkBegin, bytes.begin() + chunkBegin + chunkSize);
				}
				// チャンクは2バイト境界にそろえて並ぶ。
				offset = chunkBegin + chunkSize + (chunkSize & 1u);
			}

			if (format.size() < sizeof(PCMWAVEFORMAT) || data.empty()) {
				m_lastError = "WAVにfmtまたはdataチャンクがありません: " + filePath.string();
				return false;
			}
			// WAVEFORMATEXとして読めるよう、cbSizeまでの不足分を0で埋める（PCMはcbSizeが無い場合がある）。
			if (format.size() < sizeof(WAVEFORMATEX)) {
				format.resize(sizeof(WAVEFORMATEX), 0);
			}
			const WAVEFORMATEX* waveFormat = reinterpret_cast<const WAVEFORMATEX*>(format.data());
			if (waveFormat->wFormatTag != WAVE_FORMAT_PCM || waveFormat->nChannels == 0 ||
				waveFormat->nBlockAlign == 0) {
				m_lastError = "PCM以外のWAVは扱えません: " + filePath.string();
				return false;
			}

			m_format = std::move(format);
			m_data = std::move(data);
			m_filePath = resolvedPath;
			return true;
		}

		//----------------------------------------------------------------------------
		//! 波形とフォーマットを捨て、パスと失敗の理由も空にする。
		//----------------------------------------------------------------------------
		void SoundResource::Unload() noexcept
		{
			m_format.clear();
			m_data.clear();
			m_filePath.clear();
			m_lastError.clear();
		}

		//----------------------------------------------------------------------------
		//! フォーマット（WAVのfmtチャンクをそのまま持つ物）を返す。
		//! @detail Loadで、WAVEFORMATEXの大きさに足りない分を0で埋めてある。
		//----------------------------------------------------------------------------
		const WAVEFORMATEX* SoundResource::GetFormat() const noexcept
		{
			return m_format.size() >= sizeof(WAVEFORMATEX)
				? reinterpret_cast<const WAVEFORMATEX*>(m_format.data())
				: nullptr;
		}

		//----------------------------------------------------------------------------
		//! ファイルの場所を探す。
		//! @detail 実行フォルダ以外から起動された場合も考え、ModelResourceと同じく"PortfolioGame"直下も探す。
		//----------------------------------------------------------------------------
		std::filesystem::path SoundResource::ResolvePath(const std::filesystem::path& filePath)
		{
			std::error_code error;
			if (std::filesystem::exists(filePath, error)) {
				return filePath;
			}
			const std::filesystem::path fallback =
				std::filesystem::current_path(error) / "PortfolioGame" / filePath;
			return std::filesystem::exists(fallback, error) ? fallback : filePath;
		}
	} // namespace Resource
} // namespace Engine
