#include "GameMap.h"

#include <set>
#include <utility>

#include "../../Utility/AssetFile/AssetFile.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Map {
		namespace {
			constexpr int FileVersion = 1;
		}

		GameMap::GameMap(std::string path)
			: m_path(std::move(path))
		{
		}

		std::string GameMap::DumpObjects(const std::vector<MapObjectRecord>& objects, bool isReadOnly)
		{
			Json list = Json::array();
			for (const MapObjectRecord& record : objects) {
				Json item = Json::object();
				item["name"] = record.Name;
				item["kind"] = record.Kind;
				if (record.Params.is_object() && !record.Params.empty()) {
					item["params"] = record.Params;
				}
				if (record.Values.is_object() && !record.Values.empty()) {
					item["values"] = record.Values;
				}
				list.push_back(std::move(item));
			}
			Json header = Json::object();
			header["version"] = FileVersion;
			if (isReadOnly) {
				header["readOnly"] = true;
			}
			return Utility::AssetFile::DumpJson(header, "objects", list);
		}

		bool GameMap::ParseObjects(const std::string& text, std::vector<MapObjectRecord>& objects, std::string& error,
			bool* isReadOnly)
		{
			const Json root = Json::parse(text, nullptr, false);
			if (root.is_discarded() || !root.is_object()) {
				error = "JSONとして読めません。";
				return false;
			}
			const auto list = root.find("objects");
			if (list == root.end() || !list->is_array()) {
				error = "objects の配列がありません。";
				return false;
			}
			std::vector<MapObjectRecord> result;
			std::set<std::string> names;
			for (const Json& item : *list) {
				if (!item.is_object() || !item.contains("name") || !item["name"].is_string() ||
					!item.contains("kind") || !item["kind"].is_string()) {
					error = "name と kind の無い物があります。";
					return false;
				}
				MapObjectRecord record;
				record.Name = item["name"].get<std::string>();
				record.Kind = item["kind"].get<std::string>();
				if (record.Name.empty() || record.Kind.empty()) {
					error = "name か kind が空の物があります。";
					return false;
				}
				// 名前は1体を見分ける鍵なので、重なりは読み込みの失敗にする。
				if (!names.insert(record.Name).second) {
					error = "同じ名前の物が2つあります: " + record.Name;
					return false;
				}
				if (item.contains("params") && item["params"].is_object()) {
					record.Params = item["params"];
				}
				if (item.contains("values") && item["values"].is_object()) {
					record.Values = item["values"];
				}
				result.push_back(std::move(record));
			}
			objects = std::move(result);
			if (isReadOnly) {
				const auto readOnly = root.find("readOnly");
				*isReadOnly = readOnly != root.end() && readOnly->is_boolean() && readOnly->get<bool>();
				// 知らない版のファイルは、今の形で書き直すと中身を失うかもしれないので、保存しない。
				const auto version = root.find("version");
				if (version != root.end() && !(version->is_number_integer() && version->get<int>() == FileVersion)) {
					*isReadOnly = true;
				}
			}
			return true;
		}

		bool GameMap::EnsureLoaded()
		{
			if (!m_isLoaded) {
				Reload();
			}
			return !m_objects.empty();
		}

		bool GameMap::Reload()
		{
			Contents contents;
			if (!ReadFile(contents)) {
				return false;
			}
			Replace(std::move(contents));
			return true;
		}

		bool GameMap::ReadFile(Contents& contents)
		{
			m_isLoaded = true;
			std::string text;
			if (!Utility::AssetFile::ReadText(m_path, text)) {
				m_lastError = m_path + " がありません。";
				Engine::LogError(m_lastError);
				return false;
			}
			std::string error;
			if (!ParseObjects(text, contents.Objects, error, &contents.IsReadOnly)) {
				m_lastError = m_path + " を読めません: " + error;
				Engine::LogError(m_lastError);
				return false;
			}
			m_lastError.clear();
			return true;
		}

		void GameMap::Replace(Contents&& contents)
		{
			m_objects = std::move(contents.Objects);
			m_isReadOnly = contents.IsReadOnly;
			m_hasValidContents = true;
			m_isDirty = false;
		}

		bool GameMap::CanSave(std::string& reason) const
		{
			if (m_isReadOnly) {
				reason = m_path + " は読み取り専用なので保存しません。";
				return false;
			}
			if (!m_hasValidContents) {
				reason = m_path + " を読めていないので、空の内容で上書きしないよう保存しません。";
				return false;
			}
			return true;
		}

		bool GameMap::Save()
		{
			if (!CanSave(m_lastError)) {
				Engine::LogError(m_lastError);
				return false;
			}
			std::string locations;
			if (!Utility::AssetFile::WriteText(m_path, DumpObjects(m_objects), locations, m_lastError)) {
				Engine::LogError(m_lastError);
				return false;
			}
			m_isDirty = false;
			m_lastError.clear();
			Engine::LogInfo("マップを保存しました: " + locations);
			return true;
		}
	} // namespace Map
} // namespace Game
