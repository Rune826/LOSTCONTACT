//! @file AudioManager.h
//! @brief XAudio2で効果音・環境音を鳴らすAudioManagerと、音の種類SoundCategory

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "../../Utility/NonCopyable.h"

struct IXAudio2;
struct IXAudio2MasteringVoice;
struct IXAudio2SourceVoice;

namespace Engine {
	namespace Resource {
		class SoundResource;
	}

	namespace Manager {
		//! 音の種類。種類ごとに、遊ぶ人が設定画面で決める音量を掛ける。
		enum class SoundCategory {
			Effects,	//!< 効果音（足音・銃声・メニューの音など）
			Ambience,	//!< 環境音とBGM
		};

		//! XAudio2で効果音を鳴らす。音は鳴らしたら放っておけばよく、鳴り終わった音はUpdateで片付ける。
		//! @detail 環境音のように繰り返す音はPlayLoopで鳴らし、返った番号をStopへ渡して止める（止めるまで鳴り続ける）。
		//! 消音中は再生の要求を数えるだけで、音声を一切出さない（自己検証や、音を出せない場所での確認用）。
		//! 音声デバイスが無いなどで初期化できなくても、ゲームは音なしで続けられる。
		class AudioManager : public NonCopyable {
		public:
			//! AudioManagerのただ1つのインスタンスを返す。
			//! @return ただ1つのAudioManager
			static AudioManager& Instance()
			{
				static AudioManager instance;
				return instance;
			}

			//  XAudio2と音声の出力先を作る。
			//! @retval true  初期化した
			//! @retval false 初期化できなかった。以後の再生は何もしない（ゲームは音なしで続けられる）
			bool Init();
			//  鳴っている音を止めて、XAudio2と読み込んだ音をすべて解放する。
			void Uninit() noexcept;
			//  鳴り終わった音のボイスを破棄する。
			void Update();

			//  WAVを読み込む。同じファイルは一度だけ読み、以後は同じResourceを返す。
			//! @param [in] filePath 音のファイルパス。書き方が違っても同じファイルなら同じ物を返す
			//! @return 読み込んだ音。失敗したらnullptr（理由はGetLastError）
			std::shared_ptr<Resource::SoundResource> Load(const std::filesystem::path& filePath);

			//  音を1回鳴らす。
			//! @param [in] sound    鳴らす音
			//! @param [in] volume   大きさ。0～1（1が元の大きさ）。実際の大きさは、これに種類の音量を掛けた物
			//! @param [in] category 音の種類。設定画面で決めた、その種類の音量を掛ける
			//! @retval true  実際に鳴らし始めた
			//! @retval false 消音中・初期化失敗・未読み込みなどで鳴らさなかった（要求の回数は数える）
			bool Play(const std::shared_ptr<Resource::SoundResource>& sound, float volume = 1.0f,
				SoundCategory category = SoundCategory::Effects);
			//  Playと同じく1回鳴らし、左右のスピーカーへ振り分ける。
			//! @param [in] sound    鳴らす音
			//! @param [in] volume   大きさ。0～1（1が元の大きさ）
			//! @param [in] pan      左右の振り分け。-1（左だけ）～0（真ん中）～1（右だけ）。有限でなければ真ん中
			//! @param [in] category 音の種類
			//! @retval true  実際に鳴らし始めた
			//! @retval false 鳴らさなかった（要求の回数は数える）
			bool PlayPanned(const std::shared_ptr<Resource::SoundResource>& sound, float volume, float pan,
				SoundCategory category = SoundCategory::Effects);
			//  音を止めるまで繰り返し鳴らす。
			//! @param [in] sound    鳴らす音
			//! @param [in] volume   大きさ。0～1（1が元の大きさ）
			//! @param [in] category 音の種類
			//! @return 止めるための番号（1以上）。鳴らせなかったら0（Playと同じく要求の回数は数える）
			std::uint64_t PlayLoop(const std::shared_ptr<Resource::SoundResource>& sound, float volume = 1.0f,
				SoundCategory category = SoundCategory::Effects);
			//  PlayLoop（またはPlay）で鳴らした音を止める。
			//! @param [in] id 止める音の番号。鳴り終わった・知らない・0の番号なら何もしない
			void Stop(std::uint64_t id) noexcept;

			//  消音にするかを設定する。
			//! @param [in] muted trueにすると鳴っている音を止め、以後は鳴らさない。Initより前に呼んでもよい
			void SetMuted(bool muted);
			//! 消音中かを返す。
			//! @retval true  消音中
			//! @retval false 音を出す
			bool IsMuted() const noexcept { return m_isMuted; }
			//  遊ぶ人が設定画面で決める音量（0～1）を設定する。
			//! @param [in] masterVolume   全体の音量。出力（マスター）へ掛ける
			//! @param [in] effectsVolume  効果音の音量。その種類の音を鳴らす時の大きさへ掛ける
			//! @param [in] ambienceVolume 環境音の音量。その種類の音を鳴らす時の大きさへ掛ける
			void SetVolumes(float masterVolume, float effectsVolume, float ambienceVolume) noexcept;
			//! 全体の音量を返す。
			//! @return 全体の音量（0～1）
			float GetMasterVolume() const noexcept { return m_masterVolume; }
			//! 効果音の音量を返す。
			//! @return 効果音の音量（0～1）
			float GetEffectsVolume() const noexcept { return m_effectsVolume; }
			//! 環境音の音量を返す。
			//! @return 環境音の音量（0～1）
			float GetAmbienceVolume() const noexcept { return m_ambienceVolume; }
			//! 音を出せる（出力先を作れている）かを返す。
			//! @retval true  出力先がある
			//! @retval false 初期化前か、初期化に失敗した
			bool IsAvailable() const noexcept { return m_masteringVoice != nullptr; }

			//! 再生の要求回数を返す。消音の確認に使う。
			//! @return 鳴らせなかった物も含めた、再生の要求回数
			std::uint64_t GetPlayRequestCount() const noexcept { return m_playRequestCount; }
			//! 実際に鳴らし始めた回数を返す。消音の確認に使う。
			//! @return 実際に鳴らし始めた回数
			std::uint64_t GetPlayedCount() const noexcept { return m_playedCount; }
			//! 鳴っているボイスの数を返す。
			//! @return 鳴っているボイスの数
			std::size_t GetActiveVoiceCount() const noexcept { return m_activeVoices.size(); }
			//! 直前に失敗した理由を返す。
			//! @return 失敗の理由
			const std::string& GetLastError() const noexcept { return m_lastError; }

		private:
			//! Instance()からのみ作れるよう、コンストラクターを非公開にする。
			AudioManager() = default;

			//! 鳴っている1つの音。
			struct ActiveVoice {
				IXAudio2SourceVoice* Voice = nullptr;	//!< 鳴らしているボイス
				std::uint64_t Id = 0;		//!< 止めるための番号（1から順に振る）
				float Volume = 1.0f;		//!< 鳴らす時に指定された大きさ（種類の音量を掛ける前）
				SoundCategory Category = SoundCategory::Effects;	//!< 音の種類
				//! 鳴らしている波形。
				//! @detail XAudio2は再生中に波形を直接読むため、鳴り終わるまでResourceを持っておく。
				std::shared_ptr<Resource::SoundResource> Sound;
			};

			//  ボイスを作って鳴らし始め、番号を返す。
			//! @param [in] sound    鳴らす音
			//! @param [in] volume   大きさ。0～1
			//! @param [in] loop     trueなら止めるまで繰り返す
			//! @param [in] category 音の種類
			//! @param [in] pan      左右の振り分け。有限の値なら左右へ振り分ける（PlayPanned）。NaNなら振り分けない
			//! @return 止めるための番号。鳴らせなかったら0
			std::uint64_t StartVoice(const std::shared_ptr<Resource::SoundResource>& sound, float volume, bool loop,
				SoundCategory category, float pan);
			//  モノラルの音のボイスを、出力の左（0番）と右（1番）へ振り分ける。
			//! @param [in] voice 振り分けるボイス
			//! @param [in] sound ボイスで鳴らす音。モノラルでなければ何もしない
			//! @param [in] pan   左右の振り分け。-1（左だけ）～0（真ん中）～1（右だけ）
			void ApplyPan(IXAudio2SourceVoice* voice, const Resource::SoundResource& sound, float pan) noexcept;
			//  鳴っている音を全て止めて、ボイスを破棄する。
			void StopAllVoices() noexcept;
			//  鳴っているボイスの大きさを、指定された大きさと種類の音量から決め直す。
			void ApplyCategoryVolumes() noexcept;
			//  その種類の音量（設定画面で決める値）を返す。
			//! @param [in] category 音の種類
			//! @return その種類の音量（0～1）
			float CategoryVolume(SoundCategory category) const noexcept;
			//  出力（マスター）の音量を、消音と全体の音量から決め直す。
			void ApplyMasterVolume() noexcept;
			//  ファイルパスから、読み込んだ音の一覧のキーを作る。
			//! @param [in] filePath 音のファイルパス
			//! @return 一覧のキー
			static std::wstring CreateKey(const std::filesystem::path& filePath);

			IXAudio2* m_xaudio = nullptr;					//!< XAudio2の本体
			IXAudio2MasteringVoice* m_masteringVoice = nullptr;	//!< 出力（マスター）のボイス
			std::uint32_t m_outputChannels = 0;	//!< 出力（マスター）のチャンネル数。左右へ振り分ける時に使う。
			std::vector<ActiveVoice> m_activeVoices;		//!< 鳴っている音
			//! 読み込んだ音の一覧（キーはCreateKeyで作る）
			std::unordered_map<std::wstring, std::shared_ptr<Resource::SoundResource>> m_sounds;
			bool m_isMuted = false;					//!< 消音中か
			float m_masterVolume = 1.0f;			//!< 全体の音量（0～1）
			float m_effectsVolume = 1.0f;			//!< 効果音の音量（0～1）
			float m_ambienceVolume = 1.0f;			//!< 環境音の音量（0～1）
			std::uint64_t m_playRequestCount = 0;	//!< 再生の要求回数
			std::uint64_t m_playedCount = 0;		//!< 実際に鳴らし始めた回数
			std::uint64_t m_nextVoiceId = 1;		//!< 次に鳴らす音へ振る番号
			std::string m_lastError;				//!< 直前に失敗した理由
		};
	} // namespace Manager
} // namespace Engine
