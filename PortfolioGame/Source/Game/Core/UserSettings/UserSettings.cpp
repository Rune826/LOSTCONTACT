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
		constexpr const char* SettingsFilePath = "Settings/Game.json";

		// 数でない値（NaN）は初めの値へ、範囲の外は端へ収める。
		float ClampValue(float value, float minimum, float maximum, float fallback) noexcept
		{
			if (!std::isfinite(value)) {
				return fallback;
			}
			return std::clamp(value, minimum, maximum);
		}
	}

	UserSettings& UserSettings::Instance()
	{
		static UserSettings instance;
		return instance;
	}

	const char* UserSettings::GetFilePath() noexcept
	{
		return SettingsFilePath;
	}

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

	void UserSettings::Set(const UserSettingsData& data)
	{
		const UserSettingsData sanitized = Sanitize(data);
		if (sanitized == m_data) {
			return;
		}
		m_data = sanitized;
		++m_version;
	}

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
