#pragma once

#include <string>

#include "../../../Engine/Reflection/JsonPropertyVisitor/JsonPropertyVisitor.h"
#include "../../../Engine/Utility/NonCopyable.h"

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

			// まだ読んでいなければファイルから読む。無い時は空（コードの初期値）で続ける。
			// 読めない時も空で続けるが、その間は保存しない（初期値で上書きしないため）。
			void EnsureLoaded();
			// ファイルを読み、読めた時だけ今の値と差し替える。
			bool Reload();
			// ファイルを読むだけ（今の値は変えない）。ファイルが無い時は空でtrue。読めない・知らない版ならfalse。
			bool ReadFile(Engine::Reflection::Json& kindValues);
			// 読んだ値へ差し替え、未保存の印を消す。
			void Replace(Engine::Reflection::Json&& kindValues);

			// 保存してよいか。一度も正しく読めていない（壊れている・知らない版の）ファイルは上書きしない。
			bool CanSave(std::string& reason) const;
			// ファイルへ書く（→ AssetFile::WriteText）。CanSaveがfalseなら書かない。
			bool Save();

			Engine::Reflection::Json& GetKindValues() noexcept { return m_kindValues; }
			const Engine::Reflection::Json& GetKindValues() const noexcept { return m_kindValues; }

			// 保存していない変更があるか。
			bool IsDirty() const noexcept { return m_isDirty; }
			void MarkDirty() noexcept { m_isDirty = true; }

			// 調整値を、ファイルへ書く時と同じ文字列にする。
			static std::string DumpKindValues(const Engine::Reflection::Json& kindValues);

		private:
			PrefabValues() = default;

			Engine::Reflection::Json m_kindValues = Engine::Reflection::Json::object();
			bool m_isLoaded = false;
			bool m_hasValidContents = false;	// 一度でも正しく読めたか（ファイルが無い時も、空として正しい）
			bool m_isDirty = false;
		};
	} // namespace Prefab
} // namespace Game
