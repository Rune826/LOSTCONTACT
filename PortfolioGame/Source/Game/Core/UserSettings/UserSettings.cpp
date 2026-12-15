//! @file UserSettings.cpp
//! @brief UserSettingsの実装

#include "UserSettings.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace {
		//! 設定ファイルの場所（実行フォルダから）。
		constexpr const char* SettingsFilePath = "Settings/Game.json";

		//----------------------------------------------------------------------------
		//! 数でない値（NaN）は初めの値へ、範囲の外は端へ収める。
		//! @param [in] value    収める値
		//! @param [in] minimum  範囲の最小
		//! @param [in] maximum  範囲の最大
		//! @param [in] fallback 数でない時に使う初めの値
		//! @return 収めた値
		//----------------------------------------------------------------------------
		float ClampValue(float value, float minimum, float maximum, float fallback) noexcept
		{
			if (!std::isfinite(value)) {
				return fallback;
			}
			return std::clamp(value, minimum, maximum);
		}
	}

	//----------------------------------------------------------------------------
	//! ただ1つのUserSettingsを返す。
	//----------------------------------------------------------------------------
	UserSettings& UserSettings::Instance()
	{
		static UserSettings instance;
		return instance;
	}

	//----------------------------------------------------------------------------
	//! 設定ファイルの場所を返す。
	//----------------------------------------------------------------------------
	const char* UserSettings::GetFilePath() noexcept
	{
		return SettingsFilePath;
	}

	//----------------------------------------------------------------------------
	//! 数でない値は初めの値へ、範囲の外の値は端へ収める。
	//! @detail 音量は0〜1、ほかは「値の範囲」の定数の範囲へ収める。
	//----------------------------------------------------------------------------
	UserSettingsData UserSettings::Sanitize(UserSettingsData data) noexcept
	{
		const UserSettingsData defaults;
		data.Brightness = ClampValue(data.Brightness, MinimumBrightness, MaximumBrightness, defaults.Brightness);
		data.MouseSensitivity = ClampValue(data.MouseSensitivity, MinimumMouseSensitivity, MaximumMouseSensitivity,
			defaults.MouseSensitivity);
		data.FieldOfView = ClampValue(data.FieldOfView, MinimumFieldOfView, MaximumFieldOfView, defaults.FieldOfView);
		data.MasterVolume = ClampValue(data.MasterVolume, 0.0f, 1.0f, defaults.MasterVolume);
		data.AmbienceVolume = ClampValue(data.AmbienceVolume, 0.0f, 1.0f, defaults.AmbienceVolume);
		data.EffectsVolume = ClampValue(data.EffectsVolume, 0.0f, 1.0f, defaults.EffectsVolume);
		return data;
	}

	//----------------------------------------------------------------------------
	//! 値を変える。範囲の外の値は収める。
	//! @detail 収めた値が今の値と同じなら何もしない。変わった時だけ GetVersion が増える。
	//----------------------------------------------------------------------------
	void UserSettings::Set(const UserSettingsData& data)
	{
		const UserSettingsData sanitized = Sanitize(data);
		if (sanitized == m_data) {
			return;
		}
		m_data = sanitized;
		++m_version;
	}

	//----------------------------------------------------------------------------
	//! 設定ファイルを読む。
	//! @detail 先頭のBOMは読み飛ばす。JSONの形が正しくなければ、エラーを出して今の値のままにする。
	//! 知らない項目と型の違う値は読み飛ばし、無い項目は初めの値を使う。読んだ値は Set で範囲へ収める。
	//----------------------------------------------------------------------------
	bool UserSettings::Load()
	{
		std::ifstream file(SettingsFilePath, std::ios::binary);
		if (!file) {
			return false;
		}
		std::stringstream buffer;
		buffer << file.rdbuf();
		std::string text = buffer.str();
		// 先頭のBOMは読み飛ばす。
		if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
			static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
			text.erase(0, 3);
		}
		const nlohmann::json root = nlohmann::json::parse(text, nullptr, false);
		if (!root.is_object()) {
			Engine::LogError(std::string(SettingsFilePath) + " を読めませんでした（JSONの形が正しくありません）。設定は初めの値のままにします。");
			return false;
		}
		// 型の違う値（手で書き換えて文字列にした、など）は読み飛ばす。型を確かめずに読むと、例外で起動できなくなる。
		UserSettingsData data;
		const auto readFloat = [&](const char* key, float& target) {
			const auto found = root.find(key);
			if (found != root.end() && found->is_number()) {
				target = found->get<float>();
			}
		};
		const auto readBool = [&](const char* key, bool& target) {
			const auto found = root.find(key);
			if (found != root.end() && found->is_boolean()) {
				target = found->get<bool>();
			}
		};
		readFloat("brightness", data.Brightness);
		readBool("brightnessCalibrated", data.BrightnessCalibrated);
		readFloat("mouseSensitivity", data.MouseSensitivity);
		readBool("invertMouseY", data.InvertMouseY);
		readFloat("fieldOfView", data.FieldOfView);
		readFloat("masterVolume", data.MasterVolume);
		readFloat("ambienceVolume", data.AmbienceVolume);
		readFloat("effectsVolume", data.EffectsVolume);
		Set(data);
		return true;
	}

	//----------------------------------------------------------------------------
	//! 今の値を設定ファイルへ書く。
	//! @detail フォルダーが無ければ作る。書き込めなければエラーを出す。
	//----------------------------------------------------------------------------
	bool UserSettings::Save() const
	{
		nlohmann::ordered_json root;
		root["version"] = 1;
		root["brightness"] = m_data.Brightness;
		root["brightnessCalibrated"] = m_data.BrightnessCalibrated;
		root["mouseSensitivity"] = m_data.MouseSensitivity;
		root["invertMouseY"] = m_data.InvertMouseY;
		root["fieldOfView"] = m_data.FieldOfView;
		root["masterVolume"] = m_data.MasterVolume;
		root["ambienceVolume"] = m_data.AmbienceVolume;
		root["effectsVolume"] = m_data.EffectsVolume;

		std::error_code error;
		std::filesystem::create_directories(std::filesystem::path(SettingsFilePath).parent_path(), error);
		std::ofstream file(SettingsFilePath, std::ios::binary | std::ios::trunc);
		if (!file) {
			Engine::LogError(std::string(SettingsFilePath) + " へ書き込めませんでした。");
			return false;
		}
		file << root.dump(1, '\t') << "\n";
		return static_cast<bool>(file);
	}
} // namespace Game
