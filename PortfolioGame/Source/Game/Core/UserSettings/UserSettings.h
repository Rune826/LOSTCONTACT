#pragma once

#include <cstdint>

namespace Game {
	// 遊ぶ人が設定画面で決める値のうち、描画設定（Engine::GraphicsSettings）に入らない物。
	// 明るさ・マウス・視野角・音量。読む側（PlayerCamera・AudioManager・後処理）は、毎フレームここから読むか、
	// GetVersion が変わった時に読み直す。
	struct UserSettingsData {
		float Brightness = 1.0f;				// 明るさ（1で何もしない。大きいほど暗い所を持ち上げる。トーンマップの後に掛けるガンマ）
		bool BrightnessCalibrated = false;		// 初めての起動の明るさの調整を済ませたか（済ませていなければ、タイトルの前に調整画面を出す）
		float MouseSensitivity = 1.0f;			// マウス感度の倍率（1で調整値 mouseSensitivity のまま）
		bool InvertMouseY = false;				// マウスの上下を逆にするか
		float FieldOfView = 60.0f;				// 視野角（縦、度）。構えた時の視野角は、これと同じ割合で狭くする
		float MasterVolume = 1.0f;				// 全体の音量（0〜1）
		float AmbienceVolume = 1.0f;			// 環境音とBGMの音量（0〜1）
		float EffectsVolume = 1.0f;				// 効果音の音量（0〜1）

		bool operator==(const UserSettingsData&) const = default;
	};

	// 遊ぶ人ごとの設定の窓口（実行フォルダの Settings/Game.json）。描画設定と同じく、素材（Assets）とは分ける。
	class UserSettings {
	public:
		// 値の範囲。設定画面のスライダーも、この範囲で動かす。
		static constexpr float MinimumBrightness = 0.6f;
		static constexpr float MaximumBrightness = 1.6f;
		static constexpr float MinimumMouseSensitivity = 0.2f;
		static constexpr float MaximumMouseSensitivity = 3.0f;
		static constexpr float MinimumFieldOfView = 50.0f;
		static constexpr float MaximumFieldOfView = 80.0f;

		static UserSettings& Instance();

		const UserSettingsData& Get() const noexcept { return m_data; }
		// 値を変える。範囲の外の値は収める。変わった時だけ GetVersion が増える。
		void Set(const UserSettingsData& data);
		// 値が変わるたびに増える。
		std::uint32_t GetVersion() const noexcept { return m_version; }

		// 読めない・無い時は初めの値のまま false。知らない項目は読み飛ばし、無い項目は初めの値を使う。
		bool Load();
		bool Save() const;
		static const char* GetFilePath() noexcept;

		// 遊ぶ人の設定を、ファイルへ残すか。Game が、ふだんの起動の時だけ true にする（自己検証・ステージの検査・計測の時は、
		// 読みも書きもしない）。設定画面と明るさの調整画面は、これが true の時だけ保存し、初めての明るさの調整画面も出す。
		void SetPersistent(bool persistent) noexcept { m_isPersistent = persistent; }
		bool IsPersistent() const noexcept { return m_isPersistent; }

	private:
		UserSettings() = default;
		static UserSettingsData Sanitize(UserSettingsData data) noexcept;

		UserSettingsData m_data;
		std::uint32_t m_version = 1;
		bool m_isPersistent = false;
	};
} // namespace Game
