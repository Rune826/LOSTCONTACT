#include "SoundResource.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <system_error>

namespace Engine {
	namespace Resource {
		namespace {
			std::uint32_t ReadUInt32(const std::vector<std::uint8_t>& bytes, std::size_t offset) noexcept
			{
				return static_cast<std::uint32_t>(bytes[offset]) |
					(static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
					(static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
					(static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
			}

			bool HasTag(const std::vector<std::uint8_t>& bytes, std::size_t offset, const char* tag) noexcept
			{
				return std::memcmp(bytes.data() + offset, tag, 4) == 0;
			}
		}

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

		void SoundResource::Unload() noexcept
		{
			m_format.clear();
			m_data.clear();
			m_filePath.clear();
			m_lastError.clear();
		}

		const WAVEFORMATEX* SoundResource::GetFormat() const noexcept
		{
			return m_format.size() >= sizeof(WAVEFORMATEX)
				? reinterpret_cast<const WAVEFORMATEX*>(m_format.data())
				: nullptr;
		}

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
