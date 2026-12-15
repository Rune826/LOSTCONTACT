//! @file AudioManager.cpp
//! @brief AudioManagerの実装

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
		//----------------------------------------------------------------------------
		//! XAudio2と音声の出力先を作る。
		//! @detail COMの初期化後に呼ぶ。作り直す時のため、先にUninitで前の物を解放する。
		//! 失敗したらfalseを返し、以後の再生は何もしない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 鳴っている音を止めて、XAudio2と読み込んだ音をすべて解放する。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 鳴り終わった音のボイスを破棄する。
		//! @detail 1フレームに1回呼ぶ。繰り返す音は、止めるまでここでは片付けない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! WAVを読み込む。同じファイルは一度だけ読み、以後は同じResourceを返す。
		//! @detail 失敗したらエラーを出してnullptrを返す。失敗した物は一覧に残さない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 音を1回鳴らす。
		//! @detail 消音中・初期化失敗・未読み込みの時はfalseを返すが、要求の回数は数える。
		//----------------------------------------------------------------------------
		bool AudioManager::Play(const std::shared_ptr<Resource::SoundResource>& sound, float volume, SoundCategory category)
		{
			return StartVoice(sound, volume, false, category, std::numeric_limits<float>::quiet_NaN()) != 0;
		}

		//----------------------------------------------------------------------------
		//! Playと同じく1回鳴らし、左右のスピーカーへ振り分ける。
		//! @detail 左右の大きさの2乗の和が一定になるよう振り分ける（真ん中は左右とも約0.71倍）。
		//! モノラルの音を、2チャンネル以上の出力へ鳴らす時だけ振り分ける（ステレオの音・モノラルの出力は、Playと同じに鳴る）。
		//----------------------------------------------------------------------------
		bool AudioManager::PlayPanned(const std::shared_ptr<Resource::SoundResource>& sound, float volume, float pan,
			SoundCategory category)
		{
			// 壊れた値は真ん中として扱う（NaNのままだと、振り分けずに鳴ってしまい、大きさが変わる）。
			const float clampedPan = std::isfinite(pan) ? std::clamp(pan, -1.0f, 1.0f) : 0.0f;
			return StartVoice(sound, volume, false, category, clampedPan) != 0;
		}

		//----------------------------------------------------------------------------
		//! 音を止めるまで繰り返し鳴らす。
		//! @detail 返した番号をStopへ渡すまで鳴り続ける。
		//----------------------------------------------------------------------------
		std::uint64_t AudioManager::PlayLoop(const std::shared_ptr<Resource::SoundResource>& sound, float volume,
			SoundCategory category)
		{
			return StartVoice(sound, volume, true, category, std::numeric_limits<float>::quiet_NaN());
		}

		//----------------------------------------------------------------------------
		//! PlayLoop（またはPlay）で鳴らした音を止める。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! ボイスを作って鳴らし始め、番号を返す。
		//! @detail 呼ばれるたびに要求の回数を数え、鳴らし始めた時だけ鳴らした回数を数える。
		//! 大きさは0～1に収め（有限でなければ1）、種類の音量を掛けてボイスへ渡す。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! モノラルの音のボイスを、出力の左（0番）と右（1番）へ振り分ける。
		//! @detail モノラルでない音・2チャンネル未満の出力では何もしない。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 消音にするかを設定する。
		//! @detail 消音にしたら、鳴っている音を止め、出力の音量も0にする。
		//----------------------------------------------------------------------------
		void AudioManager::SetMuted(bool muted)
		{
			m_isMuted = muted;
			if (m_isMuted) {
				StopAllVoices();
			}
			ApplyMasterVolume();
		}

		//----------------------------------------------------------------------------
		//! 遊ぶ人が設定画面で決める音量（0～1）を設定する。
		//! @detail 0～1に収め、有限でない値は1にする。
		//! 鳴っている音（繰り返す音も）にも、どの音量もすぐ効く。消音の指定は、この値より優先する。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 出力（マスター）の音量を、消音と全体の音量から決め直す。
		//----------------------------------------------------------------------------
		void AudioManager::ApplyMasterVolume() noexcept
		{
			if (m_masteringVoice) {
				m_masteringVoice->SetVolume(m_isMuted ? 0.0f : m_masterVolume);
			}
		}

		//----------------------------------------------------------------------------
		//! 鳴っているボイスの大きさを、指定された大きさと種類の音量から決め直す。
		//----------------------------------------------------------------------------
		void AudioManager::ApplyCategoryVolumes() noexcept
		{
			for (ActiveVoice& voice : m_activeVoices) {
				if (voice.Voice) {
					voice.Voice->SetVolume(voice.Volume * CategoryVolume(voice.Category));
				}
			}
		}

		//----------------------------------------------------------------------------
		//! その種類の音量（設定画面で決める値）を返す。
		//----------------------------------------------------------------------------
		float AudioManager::CategoryVolume(SoundCategory category) const noexcept
		{
			return category == SoundCategory::Ambience ? m_ambienceVolume : m_effectsVolume;
		}

		//----------------------------------------------------------------------------
		//! 鳴っている音を全て止めて、ボイスを破棄する。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! ファイルパスから、読み込んだ音の一覧のキーを作る。
		//----------------------------------------------------------------------------
		std::wstring AudioManager::CreateKey(const std::filesystem::path& filePath)
		{
			// 4つのManagerで同じ作り方にする（→ Utility/ResourcePath）。
			return MakeResourceKey(filePath);
		}
	} // namespace Manager
} // namespace Engine
