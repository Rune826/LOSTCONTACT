//! @file UserSettings.h
//! @brief 遊ぶ人が設定画面で決める値（明るさ・マウス・視野角・音量）を持つUserSettings

#pragma once

#include <cstdint>

namespace Game {
	//! 遊ぶ人が設定画面で決める値のうち、描画設定（Engine::GraphicsSettings）に入らない物（明るさ・マウス・視野角・音量）。
	//! @detail 読む側（PlayerCamera・AudioManager・後処理）は、毎フレームここから読むか、GetVersion が変わった時に読み直す。
	struct UserSettingsData {
		//! 明るさ（1で何もしない。大きいほど暗い所を持ち上げる。トーンマップの後に掛けるガンマ）。
		float Brightness = 1.0f;
		//! 初めての起動の明るさの調整を済ませたか（済ませていなければ、タイトルの前に調整画面を出す）。
		bool BrightnessCalibrated = false;
		float MouseSensitivity = 1.0f;			//!< マウス感度の倍率（1で調整値 mouseSensitivity のまま）
		bool InvertMouseY = false;				//!< マウスの上下を逆にするか
		float FieldOfView = 60.0f;				//!< 視野角（縦、度）。構えた時の視野角は、これと同じ割合で狭くする
		float MasterVolume = 1.0f;				//!< 全体の音量（0〜1）
		float AmbienceVolume = 1.0f;			//!< 環境音とBGMの音量（0〜1）
		float EffectsVolume = 1.0f;				//!< 効果音の音量（0〜1）

		//! 全部の値が同じかを比べる。
		//! @retval true  全部の値が同じ
		//! @retval false どれかの値が違う
		bool operator==(const UserSettingsData&) const = default;
	};

	//! 遊ぶ人ごとの設定の窓口（実行フォルダの `Settings/Game.json`）。
	//! @detail 描画設定と同じく、素材（Assets）とは分ける。
	class UserSettings {
	public:
		//--------------------------------------------------------------
		//! @name 値の範囲
		//! @detail 設定画面のスライダーも、この範囲で動かす。
		//--------------------------------------------------------------
		//!@{

		static constexpr float MinimumBrightness = 0.6f;			//!< 明るさの最小
		static constexpr float MaximumBrightness = 1.6f;			//!< 明るさの最大
		static constexpr float MinimumMouseSensitivity = 0.2f;	//!< マウス感度の倍率の最小
		static constexpr float MaximumMouseSensitivity = 3.0f;	//!< マウス感度の倍率の最大
		static constexpr float MinimumFieldOfView = 50.0f;		//!< 視野角の最小（縦、度）
		static constexpr float MaximumFieldOfView = 80.0f;		//!< 視野角の最大（縦、度）

		//!@}

		//  ただ1つのUserSettingsを返す。
		//! @return ただ1つのUserSettings
		static UserSettings& Instance();

		//! 今の値を返す。
		//! @return 今の値
		const UserSettingsData& Get() const noexcept { return m_data; }
		//  値を変える。範囲の外の値は収める。
		//! @param [in] data 新しい値。変わった時だけ GetVersion が増える
		void Set(const UserSettingsData& data);
		//! 値が変わるたびに増える番号を返す。
		//! @return 値の版の番号
		std::uint32_t GetVersion() const noexcept { return m_version; }

		//  設定ファイルを読む。
		//! @retval true  読んだ。知らない項目は読み飛ばし、無い項目は初めの値を使う
		//! @retval false 読めない・無い。値は変えない（起動の時は初めの値のまま）
		bool Load();
		//  今の値を設定ファイルへ書く。
		//! @retval true  書いた
		//! @retval false 書き込めなかった
		bool Save() const;
		//  設定ファイルの場所を返す。
		//! @return 実行フォルダからの設定ファイルの場所
		static const char* GetFilePath() noexcept;

		//! 遊ぶ人の設定を、ファイルへ残すかを設定する。
		//! @detail Game が、ふだんの起動の時だけ true にする（自己検証・ステージの検査・計測の時は、読みも書きもしない）。
		//! 設定画面と明るさの調整画面は、これが true の時だけ保存し、初めての明るさの調整画面も出す。
		//! @param [in] persistent trueでファイルへ残す
		void SetPersistent(bool persistent) noexcept { m_isPersistent = persistent; }
		//! 遊ぶ人の設定を、ファイルへ残すかを返す。
		//! @retval true  ファイルへ残す
		//! @retval false ファイルへ残さない
		bool IsPersistent() const noexcept { return m_isPersistent; }

	private:
		UserSettings() = default;
		//  数でない値は初めの値へ、範囲の外の値は端へ収める。
		//! @param [in] data 収める前の値
		//! @return 収めた値
		static UserSettingsData Sanitize(UserSettingsData data) noexcept;

		UserSettingsData m_data;			//!< 今の値
		std::uint32_t m_version = 1;		//!< 値が変わるたびに増える番号
		bool m_isPersistent = false;		//!< 遊ぶ人の設定を、ファイルへ残すか
	};
} // namespace Game
