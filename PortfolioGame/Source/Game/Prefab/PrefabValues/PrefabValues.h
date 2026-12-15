//! @file PrefabValues.h
//! @brief 種類ごとに共通の調整値（`Assets/Prefabs/Prefabs.json`）を読み書きするPrefabValues

#pragma once

#include <string>

#include "../../../Engine/Reflection/JsonPropertyVisitor/JsonPropertyVisitor.h"
#include "../../../Engine/Utility/NonCopyable.h"

namespace Game {
	namespace Prefab {
		//! 種類ごとに共通の調整値（`Assets/Prefabs/Prefabs.json`）。全マップで同じ値を使う。
		//! @detail 種類 → { Componentの型名 → { キー → 値 } }。JSONに無いキーは、コードの初期値のまま。
		//!
		//! ファイルの形:
		//! @code{.unparsed}
		//! { "version": 1, "kinds": { "Player": { "PlayerController": { ... } }, ... } }
		//! @endcode
		class PrefabValues final : public Engine::NonCopyable {
		public:
			//! PrefabValuesのインスタンスを取得する静的メソッド。
			//! @return ただ1つのPrefabValues
			static PrefabValues& Instance()
			{
				static PrefabValues instance;
				return instance;
			}

			//  まだ読んでいなければファイルから読む。
			void EnsureLoaded();
			//  ファイルを読み、読めた時だけ今の値と差し替える。
			//! @retval true  読めて、差し替えた（ファイルが無い時は空へ差し替える）
			//! @retval false 読めない・知らない版なので、今の値のまま
			bool Reload();
			//  ファイルを読むだけ（今の値は変えない）。
			//! @param [out] kindValues 読んだ調整値（"kinds" の中身）。ファイルが無い時は空
			//! @retval true  読めた・ファイルが無い
			//! @retval false 読めない・知らない版
			bool ReadFile(Engine::Reflection::Json& kindValues);
			//  読んだ値へ差し替え、未保存の印を消す。
			//! @param [in,out] kindValues 差し替える調整値。中身はムーブして取る
			void Replace(Engine::Reflection::Json&& kindValues);

			//  保存してよいかを調べる。
			//! @param [out] reason 保存してはいけない時の理由。保存してよい時は書き換えない
			//! @retval true  保存してよい
			//! @retval false 一度も正しく読めていない（壊れている・知らない版の）ので保存しない
			bool CanSave(std::string& reason) const;
			//  ファイルへ書く（→ AssetFile::WriteText）。
			//! @retval true  書けた
			//! @retval false CanSaveがfalse・書けなかった所がある
			bool Save();

			//! 調整値を返す（書き換えてよい）。
			//! @return 種類ごとの調整値（種類 → Componentの型名 → キー → 値）
			Engine::Reflection::Json& GetKindValues() noexcept { return m_kindValues; }
			//! 調整値を返す。
			//! @return 種類ごとの調整値（種類 → Componentの型名 → キー → 値）
			const Engine::Reflection::Json& GetKindValues() const noexcept { return m_kindValues; }

			//! 保存していない変更があるかを返す。
			//! @retval true  保存していない変更がある
			//! @retval false 無い
			bool IsDirty() const noexcept { return m_isDirty; }
			//! 保存していない変更がある印を付ける。
			void MarkDirty() noexcept { m_isDirty = true; }

			//  調整値を、ファイルへ書く時と同じ文字列にする。
			//! @param [in] kindValues 調整値。オブジェクトでなければ空として書く
			//! @return ファイルの中身の文字列
			static std::string DumpKindValues(const Engine::Reflection::Json& kindValues);

		private:
			//! Instance()からのみ生成できるよう、コンストラクタを非公開にする。
			PrefabValues() = default;

			//! 種類ごとの調整値（"kinds" の中身）。
			Engine::Reflection::Json m_kindValues = Engine::Reflection::Json::object();
			bool m_isLoaded = false;			//!< 一度でもファイルを読みに行ったか
			bool m_hasValidContents = false;	//!< 一度でも正しく読めたか（ファイルが無い時も、空として正しい）
			bool m_isDirty = false;				//!< 保存していない変更があるか
		};
	} // namespace Prefab
} // namespace Game
