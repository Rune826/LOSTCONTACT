#include "PrefabValues.h"

#include <utility>

#include "../../Utility/AssetFile/AssetFile.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Prefab {
		namespace {
			using Engine::Reflection::Json;

			constexpr const char* FilePath = "Assets/Prefabs/Prefabs.json";
			constexpr int FileVersion = 1;
		}

		std::string PrefabValues::DumpKindValues(const Json& kindValues)
		{
			Json header = Json::object();
			header["version"] = FileVersion;
			return Utility::AssetFile::DumpJson(header, "kinds", kindValues.is_object() ? kindValues : Json::object());
		}

		void PrefabValues::EnsureLoaded()
		{
			if (!m_isLoaded) {
				Reload();
			}
		}

		bool PrefabValues::Reload()
		{
			Json kindValues;
			if (!ReadFile(kindValues)) {
				return false;
			}
			Replace(std::move(kindValues));
			return true;
		}

		bool PrefabValues::ReadFile(Json& kindValues)
		{
			m_isLoaded = true;
			std::string text;
			if (!Utility::AssetFile::ReadText(FilePath, text)) {
				Engine::LogInfo(std::string(FilePath) + " がありません。調整値はコードの初期値を使います。");
				kindValues = Json::object();
				return true;
			}
			const Json root = Json::parse(text, nullptr, false);
			if (root.is_discarded() || !root.is_object() || !root.contains("kinds") || !root["kinds"].is_object()) {
				Engine::LogError(std::string(FilePath) + " を読めません。調整値はコードの初期値を使い、直すまで保存しません。");
				return false;
			}
			// 知らない版のファイルは、今の形で書き直すと中身を失うかもしれないので読まない。
			const auto version = root.find("version");
			if (version != root.end() && !(version->is_number_integer() && version->get<int>() == FileVersion)) {
				Engine::LogError(std::string(FilePath) + " は知らない版です。調整値はコードの初期値を使い、保存しません。");
				return false;
			}
			kindValues = root["kinds"];
			return true;
		}

		void PrefabValues::Replace(Json&& kindValues)
		{
			m_kindValues = std::move(kindValues);
			m_hasValidContents = true;
			m_isDirty = false;
		}

		bool PrefabValues::CanSave(std::string& reason) const
		{
			if (!m_hasValidContents) {
				reason = std::string(FilePath) + " を読めていないので、初期値で上書きしないよう保存しません。";
				return false;
			}
			return true;
		}

		bool PrefabValues::Save()
		{
			std::string error;
			if (!CanSave(error)) {
				Engine::LogError(error);
				return false;
			}
			std::string locations;
			if (!Utility::AssetFile::WriteText(FilePath, DumpKindValues(m_kindValues), locations, error)) {
				Engine::LogError(error);
				return false;
			}
			m_isDirty = false;
			Engine::LogInfo("調整値を保存しました: " + locations);
			return true;
		}
	} // namespace Prefab
} // namespace Game
