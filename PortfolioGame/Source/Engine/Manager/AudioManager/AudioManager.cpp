#include "AudioManager.h"
#include "../../Utility/ResourcePath/ResourcePath.h"

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <limits>
#include <system_error>
#include <vector>

#include <xaudio2.h>

#include "../../Resource/Sound/SoundResource.h"
#include "../../Utility/CommonTypes.h"
#include "../../Utility/Debug/Debug.h"

#pragma comment(lib, "xaudio2.lib")

namespace Engine {
	namespace Manager {
		bool AudioManager::Init()
		{
			Uninit();
			HRESULT result = XAudio2Create(&m_xaudio, 0, XAUDIO2_DEFAULT_PROCESSOR);
			if (FAILED(result) || !m_xaudio) {
				m_lastError = "XAudio2を初期化できません。音なしで続けます。";
				LogError(m_lastError);
				m_xaudio = nullptr;
				return false;
			}
			result = m_xaudio->CreateMasteringVoice(&m_masteringVoice);
			if (FAILED(result) || !m_masteringVoice) {
				// 音声デバイスが無い環境では、ここで失敗する。
				m_lastError = "音声の出力先を作れません。音なしで続けます。";
				LogError(m_lastError);
				m_masteringVoice = nullptr;
				m_xaudio->Release();
				m_xaudio = nullptr;
				return false;
			}
			XAUDIO2_VOICE_DETAILS details{};
			m_masteringVoice->GetVoiceDetails(&details);
			m_outputChannels = details.InputChannels;
			// 消音中に初期化した場合も、出力の音量を0にして二重に守る。
			ApplyMasterVolume();
			return true;
		}

		void AudioManager::Uninit() noexcept
		{
			StopAllVoices();
			if (m_masteringVoice) {
				m_masteringVoice->DestroyVoice();
				m_masteringVoice = nullptr;
			}
			m_outputChannels = 0;
			if (m_xaudio) {
				m_xaudio->Release();
				m_xaudio = nullptr;
			}
			// ボイスを全て破棄した後なら、波形を解放してよい。
			m_sounds.clear();
		}

		void AudioManager::Update()
		{
			// 予約した波形を全て鳴らし終えたボイスだけを破棄する。
			for (auto voice = m_activeVoices.begin(); voice != m_activeVoices.end();) {
				XAUDIO2_VOICE_STATE state{};
				voice->Voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
				if (state.BuffersQueued == 0) {
					voice->Voice->DestroyVoice();
					voice = m_activeVoices.erase(voice);
				}
				else {
					++voice;
				}
			}
		}

		std::shared_ptr<Resource::SoundResource> AudioManager::Load(const std::filesystem::path& filePath)
		{
			const std::wstring key = CreateKey(filePath);
			const auto found = m_sounds.find(key);
			if (found != m_sounds.end()) {
				return found->second;
			}
			auto sound = std::make_shared<Resource::SoundResource>();
			if (!sound->Load(filePath)) {
				m_lastError = sound->GetLastError();
				LogError(m_lastError);
				return nullptr;
			}
			m_sounds.emplace(key, sound);
			return sound;
		}

		bool AudioManager::Play(const std::shared_ptr<Resource::SoundResource>& sound, float volume, SoundCategory category)
		{
			return StartVoice(sound, volume, false, category, std::numeric_limits<float>::quiet_NaN()) != 0;
		}

		bool AudioManager::PlayPanned(const std::shared_ptr<Resource::SoundResource>& sound, float volume, float pan,
			SoundCategory category)
		{
			// 壊れた値は真ん中として扱う（NaNのままだと、振り分けずに鳴ってしまい、大きさが変わる）。
			const float clampedPan = std::isfinite(pan) ? std::clamp(pan, -1.0f, 1.0f) : 0.0f;
			return StartVoice(sound, volume, false, category, clampedPan) != 0;
		}

		std::uint64_t AudioManager::PlayLoop(const std::shared_ptr<Resource::SoundResource>& sound, float volume,
			SoundCategory category)
		{
			return StartVoice(sound, volume, true, category, std::numeric_limits<float>::quiet_NaN());
		}

		void AudioManager::Stop(std::uint64_t id) noexcept
		{
			if (id == 0) {
				return;
			}
			for (auto voice = m_activeVoices.begin(); voice != m_activeVoices.end(); ++voice) {
				if (voice->Id == id) {
					voice->Voice->Stop(0);
					// DestroyVoiceは鳴らし終わるまで待つので、この後に波形（Sound）を手放してよい。
					voice->Voice->DestroyVoice();
					m_activeVoices.erase(voice);
					return;
				}
			}
		}

		std::uint64_t AudioManager::StartVoice(const std::shared_ptr<Resource::SoundResource>& sound, float volume, bool loop,
			SoundCategory category, float pan)
		{
			++m_playRequestCount;
			if (m_isMuted || !m_xaudio || !m_masteringVoice || !sound || !sound->IsLoaded()) {
				return 0;
			}

			IXAudio2SourceVoice* voice = nullptr;
			if (FAILED(m_xaudio->CreateSourceVoice(&voice, sound->GetFormat())) || !voice) {
				m_lastError = "音を鳴らすボイスを作れません: " + sound->GetFilePath().string();
				LogError(m_lastError);
				return 0;
			}
			XAUDIO2_BUFFER buffer{};
			buffer.AudioBytes = static_cast<UINT32>(sound->GetData().size());
			buffer.pAudioData = sound->GetData().data();
			buffer.Flags = XAUDIO2_END_OF_STREAM;
			// 繰り返す音は、波形の全体を止めるまで繰り返す（止めない限り、Updateでの片付けにも掛からない）。
			buffer.LoopCount = loop ? XAUDIO2_LOOP_INFINITE : 0;
			if (FAILED(voice->SubmitSourceBuffer(&buffer))) {
				voice->DestroyVoice();
				m_lastError = "音の波形を渡せません: " + sound->GetFilePath().string();
				LogError(m_lastError);
				return 0;
			}
			const float clampedVolume = std::isfinite(volume) ? std::clamp(volume, 0.0f, 1.0f) : 1.0f;
			voice->SetVolume(clampedVolume * CategoryVolume(category));
			if (std::isfinite(pan)) {
				ApplyPan(voice, *sound, pan);
			}
			voice->Start(0);
			const std::uint64_t id = m_nextVoiceId++;
			m_activeVoices.push_back({ voice, id, clampedVolume, category, sound });
			++m_playedCount;
			return id;
		}

		void AudioManager::ApplyPan(IXAudio2SourceVoice* voice, const Resource::SoundResource& sound, float pan) noexcept
		{
			const WAVEFORMATEX* format = sound.GetFormat();
			if (!voice || !format || format->nChannels != 1 || m_outputChannels < 2) {
				return;
			}
			// 左右の大きさの2乗の和を1に保つ（cos・sin）。pan=-1で左だけ、0で左右とも約0.71、1で右だけ。
			// 3チャンネル目から先（中央・後ろなど）へは送らない。行列は「出力のチャンネル × 元のチャンネル（1）」。
			const float angle = (pan + 1.0f) * 0.25f * PI;
			std::vector<float> matrix(m_outputChannels, 0.0f);
			matrix[0] = std::cos(angle);
			matrix[1] = std::sin(angle);
			voice->SetOutputMatrix(nullptr, 1, m_outputChannels, matrix.data());
		}

		void AudioManager::SetMuted(bool muted)
		{
			m_isMuted = muted;
			if (m_isMuted) {
				StopAllVoices();
			}
			ApplyMasterVolume();
		}

		void AudioManager::SetVolumes(float masterVolume, float effectsVolume, float ambienceVolume) noexcept
		{
			const auto clampVolume = [](float volume) {
				return std::isfinite(volume) ? std::clamp(volume, 0.0f, 1.0f) : 1.0f;
			};
			const float master = clampVolume(masterVolume);
			const float effects = clampVolume(effectsVolume);
			const float ambience = clampVolume(ambienceVolume);
			if (effects != m_effectsVolume || ambience != m_ambienceVolume) {
				m_effectsVolume = effects;
				m_ambienceVolume = ambience;
				ApplyCategoryVolumes();
			}
			if (master != m_masterVolume) {
				m_masterVolume = master;
				ApplyMasterVolume();
			}
		}

		void AudioManager::ApplyMasterVolume() noexcept
		{
			if (m_masteringVoice) {
				m_masteringVoice->SetVolume(m_isMuted ? 0.0f : m_masterVolume);
			}
		}

		void AudioManager::ApplyCategoryVolumes() noexcept
		{
			for (ActiveVoice& voice : m_activeVoices) {
				if (voice.Voice) {
					voice.Voice->SetVolume(voice.Volume * CategoryVolume(voice.Category));
				}
			}
		}

		float AudioManager::CategoryVolume(SoundCategory category) const noexcept
		{
			return category == SoundCategory::Ambience ? m_ambienceVolume : m_effectsVolume;
		}

		void AudioManager::StopAllVoices() noexcept
		{
			for (ActiveVoice& voice : m_activeVoices) {
				if (voice.Voice) {
					voice.Voice->Stop(0);
					voice.Voice->DestroyVoice();
				}
			}
			m_activeVoices.clear();
		}

		std::wstring AudioManager::CreateKey(const std::filesystem::path& filePath)
		{
			// 4つのManagerで同じ作り方にする（→ Utility/ResourcePath）。
			return MakeResourceKey(filePath);
		}
	} // namespace Manager
} // namespace Engine
