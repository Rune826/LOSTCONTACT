//! @file GameMap.h
//! @brief マップ1つ（置いてある物の一覧）を持つGameMap

#pragma once

#include <string>
#include <vector>

#include "../MapObjectRecord/MapObjectRecord.h"
#include "../../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Map {
		//! マップ1つ（`Assets/Maps/*.json`）。置いてある物の一覧を持つ。
		//! @detail GameMapStoreが持ち続けるので、Sceneを作り直しても、エディタで変えてまだ保存していない内容が残る。
		//!
		//! ファイルの形は次のとおり（readOnlyは読み取り専用の時だけ書く）。
		//! @code{.unparsed}
		//! { "version": 1, "readOnly": true, "objects": [ { "name", "kind", "params", "values" }, ... ] }
		//! @endcode
		//! 知らない version のファイルは、壊さないよう読み取り専用として扱う。
		class GameMap final : public Engine::NonCopyable {
		public:
			//! ファイルから読んだ中身。
			//! @detail 読み直しを、マップと調整値の両方が読めた時だけ反映するために使う。
			struct Contents {
				std::vector<MapObjectRecord> Objects;	//!< 置いてある物の一覧
				bool IsReadOnly = false;				//!< 読み取り専用か
			};

			//  ファイルの場所を受け取って作る。読むのはEnsureLoadedかReloadの時。
			//! @param [in] path マップのファイルの場所
			explicit GameMap(std::string path);

			//  まだ読んでいなければファイルから読む。
			//! @retval true  物が1つ以上ある
			//! @retval false 物が1つも無い（読めなかった）
			bool EnsureLoaded();
			//  ファイルを読み、読めた時だけ今の中身と差し替える。
			//! @retval true  読んで差し替えた
			//! @retval false 読めなかった。今の中身のまま
			bool Reload();
			//  ファイルを読むだけ（今の中身は変えない）。
			//! @param [out] contents 読んだ中身
			//! @retval true  読めた
			//! @retval false 読めなかった。理由はGetLastError
			bool ReadFile(Contents& contents);
			//  読んだ中身へ差し替え、未保存の印を消す。
			//! @param [in,out] contents 差し替える中身。中の一覧は移し取る
			void Replace(Contents&& contents);

			//  保存してよいかを調べる。
			//! @param [out] reason 保存してはいけない時の理由
			//! @retval true  保存してよい
			//! @retval false 読み取り専用のマップか、一度も正しく読めていないマップ（中身が空）なので保存しない
			bool CanSave(std::string& reason) const;
			//  ファイルへ書く（→ AssetFile::WriteText）。
			//! @retval true  書いた
			//! @retval false CanSaveがfalseか、書けなかった。理由はGetLastError
			bool Save();

			//! ファイルの場所を返す。
			//! @return ファイルの場所
			const std::string& GetPath() const noexcept { return m_path; }
			//! 置いてある物の一覧を返す（書き換えられる）。
			//! @return 置いてある物の一覧
			std::vector<MapObjectRecord>& GetObjects() noexcept { return m_objects; }
			//! 置いてある物の一覧を返す。
			//! @return 置いてある物の一覧
			const std::vector<MapObjectRecord>& GetObjects() const noexcept { return m_objects; }
			//! 読み取り専用か（自己検証用の部屋や、知らない版のファイル）を返す。
			//! @retval true  読み取り専用。エディタで編集できない
			//! @retval false 編集できる
			bool IsReadOnly() const noexcept { return m_isReadOnly; }

			//! 保存していない変更があるかを返す。
			//! @retval true  保存していない変更がある
			//! @retval false 保存していない変更は無い
			bool IsDirty() const noexcept { return m_isDirty; }
			//! 保存していない変更がある印を付ける。
			void MarkDirty() noexcept { m_isDirty = true; }

			//! 最後に失敗した読み書きの理由を返す。
			//! @return 理由。成功した後は空
			const std::string& GetLastError() const noexcept { return m_lastError; }

			//  一覧を、ファイルへ書く時と同じ文字列にする（書いて読み直しても同じになるかの検査に使う）。
			//! @param [in] objects    置いてある物の一覧
			//! @param [in] isReadOnly trueなら、読み取り専用の印を書く
			//! @return ファイルへ書く文字列
			static std::string DumpObjects(const std::vector<MapObjectRecord>& objects, bool isReadOnly = false);
			//  DumpObjectsの文字列から一覧を読む。
			//! @param [in]  text       読む文字列
			//! @param [out] objects    読んだ一覧。読めなかった時は変えない
			//! @param [out] error      読めなかった理由
			//! @param [out] isReadOnly "readOnly" の印か、知らない version だった時にtrueを入れる。nullptrなら入れない
			//! @retval true  読めた
			//! @retval false 形が違った
			static bool ParseObjects(const std::string& text, std::vector<MapObjectRecord>& objects, std::string& error,
				bool* isReadOnly = nullptr);

		private:
			std::string m_path;							//!< ファイルの場所
			std::vector<MapObjectRecord> m_objects;		//!< 置いてある物の一覧
			bool m_isLoaded = false;					//!< 読み込みを試したか
			bool m_hasValidContents = false;			//!< 一度でも正しく読めたか（読めていない空の中身で上書きしないため）
			bool m_isReadOnly = false;					//!< 読み取り専用か
			bool m_isDirty = false;						//!< 保存していない変更があるか
			std::string m_lastError;					//!< 最後に失敗した読み書きの理由
		};
	} // namespace Map
} // namespace Game
