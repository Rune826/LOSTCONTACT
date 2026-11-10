#include "SceneDocument.h"

#include <Windows.h>

#include <array>
#include <fstream>
#include <set>
#include <sstream>
#include <system_error>

#include "../../Engine/Utility/Debug.h"

namespace Game {
	namespace Scene {
		namespace {
			constexpr const char* ObjectsFilePath = "Assets/Scenes/Stage.json";
			constexpr const char* KindValuesFilePath = "Assets/Scenes/Prefabs.json";
			constexpr int FileVersion = 1;
			// この幅に収まる配列・オブジェクトは1行で書く。置いてある物1体が1行になり、差分で読みやすい。
			constexpr std::size_t InlineWidth = 200;

			std::string ToUtf8(const std::filesystem::path& path)
			{
				const std::u8string text = path.generic_u8string();
				return std::string(text.begin(), text.end());
			}

			// 相対パスを、実行フォルダと、リポジトリ直下から起動した時の PortfolioGame/ の両方から探す（他のリソースと同じ）。
			std::filesystem::path ResolveExistingPath(const std::filesystem::path& path)
			{
				std::error_code error;
				if (std::filesystem::exists(path, error)) {
					return path;
				}
				const std::filesystem::path projectPath = std::filesystem::current_path(error) / "PortfolioGame" / path;
				if (std::filesystem::exists(projectPath, error)) {
					return projectPath;
				}
				return {};
			}

#ifdef _DEBUG
			// 実行ファイルから親フォルダをたどり、PortfolioGame.vcxproj のあるソース側のプロジェクトフォルダを探す。
			// ビルド後のコピーで実行フォルダのAssetsは上書きされるので、保存はソース側にも書く。見つからなければ空。
			std::filesystem::path FindSourceProjectDirectory()
			{
				std::array<wchar_t, 1024> buffer{};
				const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
				if (length == 0 || length >= buffer.size()) {
					return {};
				}
				std::error_code error;
				std::filesystem::path directory = std::filesystem::path(buffer.data()).parent_path();
				for (int depth = 0; depth < 6 && !directory.empty(); ++depth) {
					const std::filesystem::path candidate = directory / "PortfolioGame";
					if (std::filesystem::exists(candidate / "PortfolioGame.vcxproj", error)) {
						return candidate;
					}
					if (std::filesystem::exists(directory / "PortfolioGame.vcxproj", error)) {
						return directory;
					}
					const std::filesystem::path parent = directory.parent_path();
					if (parent == directory) {
						break;
					}
					directory = parent;
				}
				return {};
			}
#endif

			bool ReadTextFile(const std::filesystem::path& path, std::string& text)
			{
				std::ifstream file(path, std::ios::binary);
				if (!file) {
					return false;
				}
				std::ostringstream stream;
				stream << file.rdbuf();
				text = stream.str();
				// 先頭のBOMは読み飛ばす。
				if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
					static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
					text.erase(0, 3);
				}
				return true;
			}

			bool WriteTextFile(const std::filesystem::path& path, const std::string& text)
			{
				std::error_code error;
				if (path.has_parent_path()) {
					std::filesystem::create_directories(path.parent_path(), error);
				}
				// 途中で失敗しても元のファイルを壊さないよう、別名へ書いてから置き換える。
				std::filesystem::path temporary = path;
				temporary += ".tmp";
				{
					std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
					if (!file) {
						return false;
					}
					file.write(text.data(), static_cast<std::streamsize>(text.size()));
					if (!file) {
						return false;
					}
				}
				std::filesystem::rename(temporary, path, error);
				if (error) {
					std::filesystem::remove(temporary, error);
					return false;
				}
				return true;
			}

			// 1行で書いた形。キーと値、要素の間に空白を入れる。
			std::string DumpInline(const Json& value)
			{
				if (value.is_object()) {
					if (value.empty()) {
						return "{}";
					}
					std::string text = "{ ";
					bool isFirst = true;
					for (auto item = value.begin(); item != value.end(); ++item) {
						if (!isFirst) {
							text += ", ";
						}
						isFirst = false;
						text += Json(item.key()).dump() + ": " + DumpInline(item.value());
					}
					return text + " }";
				}
				if (value.is_array()) {
					std::string text = "[";
					bool isFirst = true;
					for (const Json& element : value) {
						if (!isFirst) {
							text += ", ";
						}
						isFirst = false;
						text += DumpInline(element);
					}
					return text + "]";
				}
				return value.dump();
			}

			// 幅に収まる物は1行、収まらない物は子を1つずつ改行して書く。
			std::string DumpPretty(const Json& value, int depth)
			{
				const std::string inlineText = DumpInline(value);
				if (!value.is_structured() || value.empty() ||
					inlineText.size() + static_cast<std::size_t>(depth) <= InlineWidth) {
					return inlineText;
				}
				const std::string indent(static_cast<std::size_t>(depth) + 1, '\t');
				const std::string closingIndent(static_cast<std::size_t>(depth), '\t');
				std::string text = value.is_object() ? "{\n" : "[\n";
				bool isFirst = true;
				if (value.is_object()) {
					for (auto item = value.begin(); item != value.end(); ++item) {
						if (!isFirst) {
							text += ",\n";
						}
						isFirst = false;
						text += indent + Json(item.key()).dump() + ": " + DumpPretty(item.value(), depth + 1);
					}
				}
				else {
					for (const Json& element : value) {
						if (!isFirst) {
							text += ",\n";
						}
						isFirst = false;
						text += indent + DumpPretty(element, depth + 1);
					}
				}
				return text + "\n" + closingIndent + (value.is_object() ? "}" : "]");
			}

			// 最上位（versionと本体）は必ず改行して書く。
			std::string DumpFile(const char* bodyKey, const Json& body)
			{
				std::string text = "{\n\t\"version\": " + std::to_string(FileVersion) + ",\n\t" + Json(bodyKey).dump() + ": ";
				if (body.is_structured() && !body.empty()) {
					text += body.is_object() ? "{\n" : "[\n";
					bool isFirst = true;
					if (body.is_object()) {
						for (auto item = body.begin(); item != body.end(); ++item) {
							text += isFirst ? "" : ",\n";
							isFirst = false;
							text += "\t\t" + Json(item.key()).dump() + ": " + DumpPretty(item.value(), 2);
						}
					}
					else {
						for (const Json& element : body) {
							text += isFirst ? "" : ",\n";
							isFirst = false;
							text += "\t\t" + DumpPretty(element, 2);
						}
					}
					text += std::string("\n\t") + (body.is_object() ? "}" : "]");
				}
				else {
					text += DumpInline(body);
				}
				return text + "\n}\n";
			}
		}

		std::string StageDocument::DumpObjects(const std::vector<SceneObjectRecord>& objects)
		{
			Json list = Json::array();
			for (const SceneObjectRecord& record : objects) {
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
			return DumpFile("objects", list);
		}

		std::string StageDocument::DumpKindValues(const Json& kindValues)
		{
			return DumpFile("kinds", kindValues.is_object() ? kindValues : Json::object());
		}

		bool StageDocument::ParseObjects(const std::string& text, std::vector<SceneObjectRecord>& objects, std::string& error)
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
			std::vector<SceneObjectRecord> result;
			std::set<std::string> names;
			for (const Json& item : *list) {
				if (!item.is_object() || !item.contains("name") || !item["name"].is_string() ||
					!item.contains("kind") || !item["kind"].is_string()) {
					error = "name と kind の無い物があります。";
					return false;
				}
				SceneObjectRecord record;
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
			return true;
		}

		bool StageDocument::EnsureLoaded()
		{
			if (!m_isLoaded) {
				m_isLoaded = true;
				Load();
			}
			return !m_objects.empty();
		}

		bool StageDocument::Reload()
		{
			m_isLoaded = true;
			return Load();
		}

		bool StageDocument::Load()
		{
			m_objects.clear();
			m_kindValues = Json::object();
			m_isDirty = false;
			m_lastError.clear();

			// 調整値。無い・読めない時は、コードの初期値のまま続ける。
			std::string text;
			const std::filesystem::path kindPath = ResolveExistingPath(KindValuesFilePath);
			if (!kindPath.empty() && ReadTextFile(kindPath, text)) {
				const Json root = Json::parse(text, nullptr, false);
				if (!root.is_discarded() && root.is_object() && root.contains("kinds") && root["kinds"].is_object()) {
					m_kindValues = root["kinds"];
				}
				else {
					Engine::LogError(std::string(KindValuesFilePath) + " を読めません。調整値はコードの初期値を使います。");
				}
			}
			else {
				Engine::LogInfo(std::string(KindValuesFilePath) + " がありません。調整値はコードの初期値を使います。");
			}

			// 置いてある物の一覧。
			const std::filesystem::path objectsPath = ResolveExistingPath(ObjectsFilePath);
			if (objectsPath.empty() || !ReadTextFile(objectsPath, text)) {
				m_lastError = std::string(ObjectsFilePath) + " がありません。";
				Engine::LogError(m_lastError);
				return false;
			}
			std::string error;
			if (!ParseObjects(text, m_objects, error)) {
				m_lastError = std::string(ObjectsFilePath) + " を読めません: " + error;
				Engine::LogError(m_lastError);
				m_objects.clear();
				return false;
			}
			return true;
		}

		bool StageDocument::Save()
		{
			m_lastError.clear();
			const std::string objectsText = DumpObjects(m_objects);
			const std::string kindText = DumpKindValues(m_kindValues);

			// 書く先のAssetsフォルダ。実行フォルダ側（今読んでいる所）と、Debugではソース側。
			std::vector<std::filesystem::path> roots;
			const std::filesystem::path existing = ResolveExistingPath(ObjectsFilePath);
			if (!existing.empty()) {
				// existing は <root>/Assets/Scenes/Stage.json。
				roots.push_back(existing.parent_path().parent_path().parent_path());
			}
			else {
				roots.push_back(std::filesystem::path());
			}
#ifdef _DEBUG
			const std::filesystem::path sourceProject = FindSourceProjectDirectory();
			if (!sourceProject.empty()) {
				std::error_code error;
				const bool isSame = !roots.front().empty()
					? std::filesystem::equivalent(sourceProject, roots.front(), error)
					: std::filesystem::equivalent(sourceProject, std::filesystem::current_path(error), error);
				if (!isSame) {
					roots.push_back(sourceProject);
				}
			}
#endif
			bool succeeded = true;
			std::string locations;
			for (const std::filesystem::path& root : roots) {
				const std::filesystem::path objectsPath = root / ObjectsFilePath;
				const std::filesystem::path kindPath = root / KindValuesFilePath;
				if (!WriteTextFile(objectsPath, objectsText) || !WriteTextFile(kindPath, kindText)) {
					succeeded = false;
					m_lastError = "保存できませんでした: " + ToUtf8(objectsPath.parent_path());
					Engine::LogError(m_lastError);
					continue;
				}
				if (!locations.empty()) {
					locations += " / ";
				}
				locations += ToUtf8(std::filesystem::absolute(objectsPath.parent_path()));
			}
			if (succeeded) {
				m_isDirty = false;
				m_lastSavedLocation = locations;
				Engine::LogInfo("シーンを保存しました: " + locations);
			}
			return succeeded;
		}
	} // namespace Scene
} // namespace Game
