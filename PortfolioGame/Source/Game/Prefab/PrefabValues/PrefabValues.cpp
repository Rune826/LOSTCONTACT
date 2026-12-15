//! @file PrefabValues.cpp
//! @brief PrefabValuesの実装

#include "PrefabValues.h"

#include <utility>

#include "../../Utility/AssetFile/AssetFile.h"
#include "../../../Engine/Utility/Debug/Debug.h"

namespace Game {
	namespace Prefab {
		namespace {
			using Engine::Reflection::Json;

			constexpr const char* FilePath = "Assets/Prefabs/Prefabs.json";	//!< 調整値のファイル
			constexpr int FileVersion = 1;									//!< 読み書きするファイルの版
		}

		//----------------------------------------------------------------------------
		//! 調整値を、ファイルへ書く時と同じ文字列にする。
		//! @detail 最上位に "version"、続けて "kinds" に調整値を書く。
		//----------------------------------------------------------------------------
		std::string PrefabValues::DumpKindValues(const Json& kindValues)
		{
			Json header = Json::object();
			header["version"] = FileVersion;
			return Utility::AssetFile::DumpJson(header, "kinds", kindValues.is_object() ? kindValues : Json::object());
		}

		//----------------------------------------------------------------------------
		//! まだ読んでいなければファイルから読む。
		//! @detail 無い時は空（コードの初期値）で続ける。
		//! 読めない時も空で続けるが、その間は保存しない（初期値で上書きしないため）。
		//----------------------------------------------------------------------------
		void PrefabValues::EnsureLoaded()
		{
			if (!m_isLoaded) {
				Reload();
			}
		}

		//----------------------------------------------------------------------------
		//! ファイルを読み、読めた時だけ今の値と差し替える。
		//----------------------------------------------------------------------------
		bool PrefabValues::Reload()
		{
			Json kindValues;
			if (!ReadFile(kindValues)) {
				return false;
			}
			Replace(std::move(kindValues));
			return true;
		}

		//----------------------------------------------------------------------------
		//! ファイルを読むだけ（今の値は変えない）。
		//! @detail 読みに行った印（EnsureLoadedが見る）は、読めたかどうかに関わらず付ける。
		//! ファイルが無い・読めない・知らない版の時は、ログに出す。
		//----------------------------------------------------------------------------
		bool PrefabValues::ReadFile(Json& kindValues)
		{
			m_isLoaded = true;
			std::string text;
			if (!Utility::AssetFile::ReadText(FilePath, text)) {
				Engine::LogInfo(std::string(FilePath) + " がありません。調整値はコードの初期値を使います。");
				kindValues = Json::object();
				return true;
			}
			const Json root = Json::parse(text, nullptr, false);
			if (root.is_discarded() || !root.is_object() || !root.contains("kinds") || !root["kinds"].is_object()) {
				Engine::LogError(std::string(FilePath) + " を読めません。調整値はコードの初期値を使い、直すまで保存しません。");
				return false;
			}
			// 知らない版のファイルは、今の形で書き直すと中身を失うかもしれないので読まない。
			const auto version = root.find("version");
			if (version != root.end() && !(version->is_number_integer() && version->get<int>() == FileVersion)) {
				Engine::LogError(std::string(FilePath) + " は知らない版です。調整値はコードの初期値を使い、保存しません。");
				return false;
			}
			kindValues = root["kinds"];
			return true;
		}

		//----------------------------------------------------------------------------
		//! 読んだ値へ差し替え、未保存の印を消す。
		//! @detail 差し替えた後は、正しく読めた物として保存を許す。
		//----------------------------------------------------------------------------
		void PrefabValues::Replace(Json&& kindValues)
		{
			m_kindValues = std::move(kindValues);
			m_hasValidContents = true;
			m_isDirty = false;
		}

		//----------------------------------------------------------------------------
		//! 保存してよいかを調べる。
		//! @detail 一度も正しく読めていない（壊れている・知らない版の）ファイルは上書きしない。
		//----------------------------------------------------------------------------
		bool PrefabValues::CanSave(std::string& reason) const
		{
			if (!m_hasValidContents) {
				reason = std::string(FilePath) + " を読めていないので、初期値で上書きしないよう保存しません。";
				return false;
			}
			return true;
		}

		//----------------------------------------------------------------------------
		//! ファイルへ書く（→ AssetFile::WriteText）。
		//! @detail CanSaveがfalseなら書かない。書けたら未保存の印を消し、書いた先をログに出す。
		//----------------------------------------------------------------------------
		bool PrefabValues::Save()
		{
			std::string error;
			if (!CanSave(error)) {
				Engine::LogError(error);
				return false;
			}
			std::string locations;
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
