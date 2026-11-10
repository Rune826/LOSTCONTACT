#pragma once

#include <string>
#include <vector>

#include "MapObjectRecord.h"
#include "../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Map {
		// マップ1つ（Assets/Maps/*.json）。置いてある物の一覧を持つ。
		// GameMapStoreが持ち続けるので、Sceneを作り直しても、エディタで変えてまだ保存していない内容が残る。
		//
		// ファイルの形: { "version": 1, "readOnly": true（読み取り専用の時だけ）, "objects": [ { "name", "kind", "params", "values" }, ... ] }
		class GameMap final : public Engine::NonCopyable {
		public:
			explicit GameMap(std::string path);

			// まだ読んでいなければファイルから読む。物が1つも無い（読めなかった）時はfalse。
			bool EnsureLoaded();
			// 編集中の内容を捨てて、ファイルから読み直す。
			bool Reload();
			// ファイルへ書く（→ AssetFile::WriteText）。読み取り専用のマップは書かない。
			bool Save();

			const std::string& GetPath() const noexcept { return m_path; }
			std::vector<MapObjectRecord>& GetObjects() noexcept { return m_objects; }
			const std::vector<MapObjectRecord>& GetObjects() const noexcept { return m_objects; }
			// 読み取り専用か（自己検証用の部屋など）。エディタで編集できない。
			bool IsReadOnly() const noexcept { return m_isReadOnly; }

			// 保存していない変更があるか。
			bool IsDirty() const noexcept { return m_isDirty; }
			void MarkDirty() noexcept { m_isDirty = true; }

			const std::string& GetLastError() const noexcept { return m_lastError; }

			// 一覧を、ファイルへ書く時と同じ文字列にする（書いて読み直しても同じになるかの検査に使う）。
			static std::string DumpObjects(const std::vector<MapObjectRecord>& objects, bool isReadOnly = false);
			// DumpObjectsの文字列から一覧を読む。形が違えばfalseを返し、errorへ理由を入れる。
			static bool ParseObjects(const std::string& text, std::vector<MapObjectRecord>& objects, std::string& error,
				bool* isReadOnly = nullptr);

		private:
			bool Load();

			std::string m_path;
			std::vector<MapObjectRecord> m_objects;
			bool m_isLoaded = false;
			bool m_isReadOnly = false;
			bool m_isDirty = false;
			std::string m_lastError;
		};
	} // namespace Map
} // namespace Game
