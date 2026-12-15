//! @file GameMap.cpp
//! @brief GameMapの実装

#include "GameMap.h"

#include <set>
#include <utility>

#include "../../Utility/AssetFile/AssetFile.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Map {
		namespace {
			//! 今のファイルの形の版。これと違う版のファイルは、読み取り専用として扱う。
			constexpr int FileVersion = 1;
		}

		//----------------------------------------------------------------------------
		//! ファイルの場所を受け取って作る。読むのはEnsureLoadedかReloadの時。
		//----------------------------------------------------------------------------
		GameMap::GameMap(std::string path)
			: m_path(std::move(path))
		{
		}

		//----------------------------------------------------------------------------
		//! 一覧を、ファイルへ書く時と同じ文字列にする（書いて読み直しても同じになるかの検査に使う）。
		//! @detail params と values は、中身がある時だけ書く。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! DumpObjectsの文字列から一覧を読む。
		//! @detail 次の時は形が違うとして、errorへ理由を入れてfalseを返す（objectsは変えない）。
		//! JSONとして読めない・objects の配列が無い・name か kind の無い物や空の物がある・同じ名前の物が2つある。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! まだ読んでいなければファイルから読む。
		//! @detail 読むのは一度だけ（読めなかった時も、もう一度は試さない）。
		//----------------------------------------------------------------------------
		bool GameMap::EnsureLoaded()
		{
			if (!m_isLoaded) {
				Reload();
			}
			return !m_objects.empty();
		}

		//----------------------------------------------------------------------------
		//! ファイルを読み、読めた時だけ今の中身と差し替える。
		//----------------------------------------------------------------------------
		bool GameMap::Reload()
		{
			Contents contents;
			if (!ReadFile(contents)) {
				return false;
			}
			Replace(std::move(contents));
			return true;
		}

		//----------------------------------------------------------------------------
		//! ファイルを読むだけ（今の中身は変えない）。
		//! @detail 読めなかった時は、理由をGetLastErrorへ残し、エラーを出す。読み込みを試した印は、読めなくても付ける。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! 読んだ中身へ差し替え、未保存の印を消す。
		//! @detail 正しく読めた中身を持った印も付ける（これで保存できるようになる）。
		//----------------------------------------------------------------------------
		void GameMap::Replace(Contents&& contents)
		{
			m_objects = std::move(contents.Objects);
			m_isReadOnly = contents.IsReadOnly;
			m_hasValidContents = true;
			m_isDirty = false;
		}

		//----------------------------------------------------------------------------
		//! 保存してよいかを調べる。
		//! @detail 一度も正しく読めていないマップを保存しないのは、空の内容で上書きしないため。
		//----------------------------------------------------------------------------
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

		//----------------------------------------------------------------------------
		//! ファイルへ書く（→ AssetFile::WriteText）。
		//! @detail CanSaveがfalseなら書かない。書けたら未保存の印を消し、書いた場所をログへ出す。
		//----------------------------------------------------------------------------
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
