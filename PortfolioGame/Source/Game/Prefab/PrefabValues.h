#pragma once

#include <string>

#include "../../Engine/Editor/JsonPropertyVisitor.h"
#include "../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Prefab {
		// 種類ごとに共通の調整値（Assets/Prefabs/Prefabs.json）。全マップで同じ値を使う。
		// 種類 → { Componentの型名 → { キー → 値 } }。JSONに無いキーは、コードの初期値のまま。
		//
		// ファイルの形: { "version": 1, "kinds": { "Player": { "PlayerController": { ... } }, ... } }
		class PrefabValues final : public Engine::NonCopyable {
		public:
			static PrefabValues& Instance()
			{
				static PrefabValues instance;
				return instance;
			}

			// まだ読んでいなければファイルから読む。無い・読めない時は空のまま続ける（コードの初期値を使う）。
			void EnsureLoaded();
			// 編集中の内容を捨てて、ファイルから読み直す。ファイルが無い時もtrue（空になる）。読めない時はfalse。
			bool Reload();
			// ファイルへ書く（→ AssetFile::WriteText）。
			bool Save();

			Engine::Editor::Json& GetKindValues() noexcept { return m_kindValues; }
			const Engine::Editor::Json& GetKindValues() const noexcept { return m_kindValues; }

			// 保存していない変更があるか。
			bool IsDirty() const noexcept { return m_isDirty; }
			void MarkDirty() noexcept { m_isDirty = true; }

			// 調整値を、ファイルへ書く時と同じ文字列にする。
			static std::string DumpKindValues(const Engine::Editor::Json& kindValues);

		private:
			PrefabValues() = default;

			bool Load();

			Engine::Editor::Json m_kindValues = Engine::Editor::Json::object();
			bool m_isLoaded = false;
			bool m_isDirty = false;
		};
	} // namespace Prefab
} // namespace Game
