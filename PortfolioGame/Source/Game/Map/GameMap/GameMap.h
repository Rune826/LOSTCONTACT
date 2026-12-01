#pragma once

#include <string>
#include <vector>

#include "../MapObjectRecord/MapObjectRecord.h"
#include "../../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Map {
		// マップ1つ（Assets/Maps/*.json）。置いてある物の一覧を持つ。
		// GameMapStoreが持ち続けるので、Sceneを作り直しても、エディタで変えてまだ保存していない内容が残る。
		//
		// ファイルの形: { "version": 1, "readOnly": true（読み取り専用の時だけ）, "objects": [ { "name", "kind", "params", "values" }, ... ] }
		// 知らない version のファイルは、壊さないよう読み取り専用として扱う。
		class GameMap final : public Engine::NonCopyable {
		public:
			// ファイルから読んだ中身。読み直しを、マップと調整値の両方が読めた時だけ反映するために使う。
			struct Contents {
				std::vector<MapObjectRecord> Objects;
				bool IsReadOnly = false;
			};

			explicit GameMap(std::string path);

			// まだ読んでいなければファイルから読む。物が1つも無い（読めなかった）時はfalse。
			bool EnsureLoaded();
			// ファイルを読み、読めた時だけ今の中身と差し替える。読めなければ今の中身のまま。
			bool Reload();
			// ファイルを読むだけ（今の中身は変えない）。読めなければfalseで、理由はGetLastError。
			bool ReadFile(Contents& contents);
			// 読んだ中身へ差し替え、未保存の印を消す。
			void Replace(Contents&& contents);

			// 保存してよいか。読み取り専用のマップと、一度も正しく読めていないマップ（中身が空）は保存しない。
			bool CanSave(std::string& reason) const;
			// ファイルへ書く（→ AssetFile::WriteText）。CanSaveがfalseなら書かない。
			bool Save();

			const std::string& GetPath() const noexcept { return m_path; }
			std::vector<MapObjectRecord>& GetObjects() noexcept { return m_objects; }
			const std::vector<MapObjectRecord>& GetObjects() const noexcept { return m_objects; }
			// 読み取り専用か（自己検証用の部屋や、知らない版のファイル）。エディタで編集できない。
			bool IsReadOnly() const noexcept { return m_isReadOnly; }

			// 保存していない変更があるか。
			bool IsDirty() const noexcept { return m_isDirty; }
			void MarkDirty() noexcept { m_isDirty = true; }

			const std::string& GetLastError() const noexcept { return m_lastError; }

			// 一覧を、ファイルへ書く時と同じ文字列にする（書いて読み直しても同じになるかの検査に使う）。
			static std::string DumpObjects(const std::vector<MapObjectRecord>& objects, bool isReadOnly = false);
			// DumpObjectsの文字列から一覧を読む。形が違えばfalseを返し、errorへ理由を入れる。
			// isReadOnlyには "readOnly" の印か、知らない version だった時にtrueを入れる。
			static bool ParseObjects(const std::string& text, std::vector<MapObjectRecord>& objects, std::string& error,
				bool* isReadOnly = nullptr);

		private:
			std::string m_path;
			std::vector<MapObjectRecord> m_objects;
			bool m_isLoaded = false;		// 読み込みを試したか
			bool m_hasValidContents = false;	// 一度でも正しく読めたか（読めていない空の中身で上書きしないため）
			bool m_isReadOnly = false;
			bool m_isDirty = false;
			std::string m_lastError;
		};
	} // namespace Map
} // namespace Game
