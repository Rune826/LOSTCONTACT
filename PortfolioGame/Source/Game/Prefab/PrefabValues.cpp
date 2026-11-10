#include "PrefabValues.h"

#include "../Utility/AssetFile.h"
#include "../../Engine/Utility/Debug.h"

namespace Game {
	namespace Prefab {
		namespace {
			using Engine::Editor::Json;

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
				m_isLoaded = true;
				Load();
			}
		}

		bool PrefabValues::Reload()
		{
			m_isLoaded = true;
			return Load();
		}

		bool PrefabValues::Load()
		{
			m_kindValues = Json::object();
			m_isDirty = false;

			std::string text;
			if (!Utility::AssetFile::ReadText(FilePath, text)) {
				Engine::LogInfo(std::string(FilePath) + " がありません。調整値はコードの初期値を使います。");
				return true;
			}
			const Json root = Json::parse(text, nullptr, false);
			if (root.is_discarded() || !root.is_object() || !root.contains("kinds") || !root["kinds"].is_object()) {
				Engine::LogError(std::string(FilePath) + " を読めません。調整値はコードの初期値を使います。");
				return false;
			}
			m_kindValues = root["kinds"];
			return true;
		}

		bool PrefabValues::Save()
		{
			std::string locations;
			std::string error;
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
